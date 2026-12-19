/* Battery of the Palm Pre 3 on Linux 3.4.
 *
 * The chip A6 measures the battery. The SMB339 turns the USB supply into a
 * voltage for the phone, and a switch in the power chip, set through the
 * modem, lets current from there into the battery, up to 4.2 V. In webOS the
 * program powerd decided about that switch, here rib_charge.h does. Registers,
 * units and the order of commands are those of Palm's a6.c, charger-smb339.c
 * and board-rib-charging.c (GPL). Palm's way of writing a new firmware into
 * the A6 is left out on purpose. Nothing is charged from the charging dock
 * yet, its current would have to be raised step by step.
 */
#include <linux/debugfs.h>
#include <linux/delay.h>
#include <linux/gpio.h>
#include <linux/i2c.h>
#include <linux/init.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/power_supply.h>
#include <linux/seq_file.h>
#include <linux/wakelock.h>
#include <linux/workqueue.h>
#include <mach/board.h>
#include <mach/proc_comm.h>

#include "devices.h"
#include "rib_charge.h"

#define A6_ADDR		0x31
#define SMB339_ADDR	0x2a
#define A6_IRQ		51
#define A6_TCK		61
#define A6_TDIO		62
#define A6_WAKE		165

#define A6_STATUS	0x0100
#define A6_PERCENT	0x0101
#define A6_AVG_CURRENT	0x0103
#define A6_TEMP		0x0105
#define A6_VOLTAGE	0x0107
#define A6_CURRENT	0x0109
#define A6_CHARGE	0x010b
#define A6_AGE		0x010d
#define A6_FULL		0x0110
#define A6_RSENSE	0x0112
#define A6_FLAGS	0x0703
#define A6_PUCK_CHARGE	0x08
#define A6_WIRED_CHARGE	0x10
#define A6_BATTERY	0x20
#define A6_WAKE_PERIOD	0x07c1

static struct i2c_client *a6;
static struct rib_sample last;
static int rsense = 20;			/* milliohms, Palm's default */
static int registered;
static unsigned failures;
static DEFINE_MUTEX(last_lock);		/* the sample */
static DEFINE_MUTEX(chip_lock);		/* the chip and its wake line */

/* The A6 sleeps most of the time. An edge on this line wakes it, and it stays
 * awake as long as the line is high. */
static void a6_wake(void)
{
	unsigned long flags;

	local_irq_save(flags);
	gpio_set_value(A6_WAKE, 1);
	udelay(1);
	gpio_set_value(A6_WAKE, 0);
	udelay(1);
	gpio_set_value(A6_WAKE, 1);
	local_irq_restore(flags);
	msleep(30);
}

static int a6_read(u16 reg)
{
	u8 address[2] = { reg >> 8, reg }, value;
	struct i2c_msg msg[2] = {
		{ .addr = a6->addr, .len = 2, .buf = address },
		{ .addr = a6->addr, .flags = I2C_M_RD, .len = 1, .buf = &value },
	};
	int rc = i2c_transfer(a6->adapter, msg, 2);

	return rc == 2 ? value : rc < 0 ? rc : -EIO;
}

/* Like Palm the low byte first, the chip then keeps the high one. */
static int a6_read16(u16 reg, int *value)
{
	int low = a6_read(reg + 1), high = a6_read(reg);

	if (low < 0 || high < 0)
		return low < 0 ? low : high;
	*value = (s16)(high << 8 | low);
	return 0;
}

static int a6_sample(struct rib_sample *s)
{
	int status, flags, temp, age, rc;

	mutex_lock(&chip_lock);
	a6_wake();
	rc = s->percent = a6_read(A6_PERCENT);
	if (rc >= 0)
		rc = status = a6_read(A6_STATUS);
	if (rc >= 0)
		rc = flags = a6_read(A6_FLAGS);
	if (rc >= 0)
		rc = a6_read16(A6_VOLTAGE, &s->uv);
	if (rc >= 0)
		rc = a6_read16(A6_CURRENT, &s->ua);
	if (rc >= 0)
		rc = a6_read16(A6_AVG_CURRENT, &s->avg_ua);
	if (rc >= 0)
		rc = a6_read16(A6_TEMP, &temp);
	if (rc >= 0)
		rc = a6_read16(A6_CHARGE, &s->charge);
	if (rc >= 0)
		rc = a6_read16(A6_FULL, &s->full);
	if (rc >= 0)
		rc = age = a6_read(A6_AGE);
	gpio_set_value(A6_WAKE, 0);
	mutex_unlock(&chip_lock);
	if (rc < 0)
		return rc;
	s->status = status;
	s->flags = flags;
	s->uv = (s->uv >> 5) * 4880;
	s->ua = s->ua * 3125 / 2 / rsense;
	s->avg_ua = s->avg_ua * 3125 / 2 / rsense;
	s->temp = temp >> 8;
	s->charge = s->charge * 6250 / rsense;
	s->full = s->full * 6250 / rsense / 128 * age;	/* 128: as new */
	if (s->percent > 100 || s->uv < 2500000 || s->uv > 4600000)
		return -ERANGE;
	return 0;
}

/* Let current into the battery or not. */
static bool charging = true;
module_param(charging, bool, 0600);
static struct rib_charge rules;
static struct wake_lock awake;
static int switched = -1, charge_error;

enum { FET, IMAX, VMAX, TRICKLE = 4 };

static int palm_charge(unsigned command, unsigned value)
{
	unsigned control = 14, data = command | value << 8;

	return msm_proc_comm(PCOM_CUSTOMER_CMD1, &control, &data);
}

static int smb339_read(u8 reg)
{
	u8 value;
	struct i2c_msg msg[2] = {
		{ .addr = SMB339_ADDR, .len = 1, .buf = &reg },
		{ .addr = SMB339_ADDR, .flags = I2C_M_RD, .len = 1, .buf = &value },
	};
	int rc = i2c_transfer(a6->adapter, msg, 2);

	return rc == 2 ? value : rc < 0 ? rc : -EIO;
}

static int smb339_write(u8 reg, u8 value)
{
	u8 data[2] = { reg, value };
	struct i2c_msg msg = { .addr = SMB339_ADDR, .len = 2, .buf = data };
	int rc = i2c_transfer(a6->adapter, &msg, 1);

	return rc == 1 ? 0 : rc < 0 ? rc : -EIO;
}

/* Palm's settings for a computer: 550 mA from USB at most, 950 mA out. They
 * only last until the cable is pulled. */
static int smb339_usb(void)
{
	static const u8 set[][2] = {
		{ 0x31, 0x80 },		/* allow writing until power off */
		{ 2, 0x5e }, { 3, 0xc4 }, { 4, 0x08 }, { 5, 0x01 },
	};
	int i, in, out, rc = 0;

	for (i = 0; !rc && i < ARRAY_SIZE(set); i++)
		rc = smb339_write(set[i][0], set[i][1]);
	in = smb339_read(1);
	out = smb339_read(0);
	if (rc || in < 0 || out < 0)
		return rc ? rc : in < 0 ? in : out;
	rc = smb339_write(1, in & 0x1f);
	return rc ? rc : smb339_write(0, (out & 0x1f) | 4 << 5);
}

static void charge_switch(int on)
{
	int rc = 0;

	if (on == switched)
		return;
	if (on) {
		rc = smb339_usb();
		if (!rc)
			rc = palm_charge(IMAX, 950);
		if (!rc)
			rc = palm_charge(VMAX, 4200);
		if (!rc)
			rc = palm_charge(FET, 1);
	}
	if (!on || rc) {
		int off = palm_charge(FET, 0);

		off |= palm_charge(TRICKLE, 0);
		if (rc)
			rules.state = RIB_FAULT;
		else
			rc = off;
		on = 0;
	}
	charge_error = rc;
	/* If switching off failed, try again with the next measurement. */
	switched = on || !rc || rules.state == RIB_FAULT ? on : -1;
	/* Nobody would watch the battery in sleep. */
	if (on)
		wake_lock(&awake);
	else
		wake_unlock(&awake);
	pr_info("rib: charging %s, error %d\n", on ? "on" : "off", rc);
}

static int rib_get(struct power_supply *p, enum power_supply_property prop,
		   union power_supply_propval *v)
{
	struct rib_sample s;
	int wired, puck;

	mutex_lock(&last_lock);
	s = last;
	mutex_unlock(&last_lock);
	wired = !!(s.flags & A6_WIRED_CHARGE);
	puck = !!(s.flags & A6_PUCK_CHARGE);
	switch (prop) {
	case POWER_SUPPLY_PROP_ONLINE:
		v->intval = p->type == POWER_SUPPLY_TYPE_USB ? wired : puck;
		break;
	case POWER_SUPPLY_PROP_STATUS:
		v->intval = rules.state == RIB_FULL ||
			((wired || puck) && s.percent == 100) ?
			POWER_SUPPLY_STATUS_FULL :
			s.ua < 0 ? POWER_SUPPLY_STATUS_DISCHARGING :
			s.ua > 0 ? POWER_SUPPLY_STATUS_CHARGING :
			POWER_SUPPLY_STATUS_NOT_CHARGING;
		break;
	case POWER_SUPPLY_PROP_PRESENT:
		v->intval = !!(s.flags & A6_BATTERY);
		break;
	case POWER_SUPPLY_PROP_CAPACITY:
		v->intval = s.percent;
		break;
	case POWER_SUPPLY_PROP_VOLTAGE_NOW:
		v->intval = s.uv;
		break;
	case POWER_SUPPLY_PROP_CURRENT_NOW:
		v->intval = s.ua;
		break;
	case POWER_SUPPLY_PROP_CURRENT_AVG:
		v->intval = s.avg_ua;
		break;
	case POWER_SUPPLY_PROP_TEMP:
		v->intval = s.temp * 10;
		break;
	case POWER_SUPPLY_PROP_HEALTH:
		v->intval = rules.state == RIB_FAULT ?
			POWER_SUPPLY_HEALTH_UNSPEC_FAILURE :
			s.temp >= RIB_TEMP_MAX ? POWER_SUPPLY_HEALTH_OVERHEAT :
			s.temp <= RIB_TEMP_MIN ? POWER_SUPPLY_HEALTH_COLD :
			POWER_SUPPLY_HEALTH_GOOD;
		break;
	case POWER_SUPPLY_PROP_TECHNOLOGY:
		v->intval = POWER_SUPPLY_TECHNOLOGY_LION;
		break;
	default:
		return -EINVAL;
	}
	return 0;
}

static enum power_supply_property battery_props[] = {
	POWER_SUPPLY_PROP_STATUS, POWER_SUPPLY_PROP_PRESENT,
	POWER_SUPPLY_PROP_CAPACITY, POWER_SUPPLY_PROP_VOLTAGE_NOW,
	POWER_SUPPLY_PROP_CURRENT_NOW, POWER_SUPPLY_PROP_CURRENT_AVG,
	POWER_SUPPLY_PROP_TEMP, POWER_SUPPLY_PROP_HEALTH,
	POWER_SUPPLY_PROP_TECHNOLOGY,
};
static enum power_supply_property source_props[] = {
	POWER_SUPPLY_PROP_ONLINE,
};

static struct power_supply supplies[] = {
	{
		.name = "usb", .type = POWER_SUPPLY_TYPE_USB,
		.properties = source_props, .num_properties = 1,
		.get_property = rib_get,
	}, {
		/* Palm's charging dock, the Touchstone */
		.name = "wireless", .type = POWER_SUPPLY_TYPE_WIRELESS,
		.properties = source_props, .num_properties = 1,
		.get_property = rib_get,
	}, {
		.name = "battery", .type = POWER_SUPPLY_TYPE_BATTERY,
		.properties = battery_props,
		.num_properties = ARRAY_SIZE(battery_props),
		.get_property = rib_get,
	},
};

static void rib_poll(struct work_struct *work);
static DECLARE_DELAYED_WORK(rib_work, rib_poll);

static void rib_poll(struct work_struct *work)
{
	struct rib_sample s;
	int i, changed, rc = a6_sample(&s);
	int source = !rc && charging && (s.flags & A6_BATTERY) &&
		     (s.flags & A6_WIRED_CHARGE);

	charge_switch(rib_charge_step(&rules, rc ? NULL : &s, source,
				      ktime_to_timespec(ktime_get_boottime()).tv_sec + 1));
	if (rc) {
		if (!(failures++ % 60))
			pr_err("rib: battery chip does not answer: %d\n", rc);
	} else {
		mutex_lock(&last_lock);
		changed = s.percent != last.percent || s.flags != last.flags ||
			  s.temp != last.temp || (s.ua < 0) != (last.ua < 0);
		last = s;
		mutex_unlock(&last_lock);
		if (!registered) {
			registered = 1;
			for (i = 0; i < ARRAY_SIZE(supplies); i++)
				if (power_supply_register(&a6->dev, &supplies[i]))
					pr_err("rib: no supply %s\n",
					       supplies[i].name);
			pr_info("rib: battery %d percent, %d mV, %d mA\n",
				s.percent, s.uv / 1000, s.ua / 1000);
		} else if (changed) {
			for (i = 0; i < ARRAY_SIZE(supplies); i++)
				power_supply_changed(&supplies[i]);
		}
	}
	schedule_delayed_work(&rib_work, 5 * HZ);
}

/* Values and the settings of the charger, to look at. The register that
 * clears interrupts (0x30) is left alone. */
static int rib_show(struct seq_file *f, void *unused)
{
	static const u8 regs[] = { 0, 1, 2, 3, 4, 5, 6, 0x31, 0x34, 0x35, 0x36,
				   0x37, 0x3b };
	struct rib_sample s;
	int i, rc = a6_sample(&s);

	seq_printf(f, "error=%d failures=%u rsense=%d\n", rc, failures, rsense);
	if (!rc)
		seq_printf(f, "percent=%d uv=%d ua=%d avg_ua=%d temp=%d "
			   "charge=%d full=%d flags=%02x status=%02x\n",
			   s.percent, s.uv, s.ua, s.avg_ua, s.temp, s.charge,
			   s.full, s.flags, s.status);
	mutex_lock(&chip_lock);
	a6_wake();
	seq_printf(f, "wake_period=%x\n", a6_read(A6_WAKE_PERIOD));
	gpio_set_value(A6_WAKE, 0);
	mutex_unlock(&chip_lock);
	seq_printf(f, "charging=%d state=%d on=%d error=%d\nsmb339",
		   charging, rules.state, switched, charge_error);
	for (i = 0; i < ARRAY_SIZE(regs); i++)
		seq_printf(f, " %02x:%02x", regs[i], smb339_read(regs[i]));
	seq_printf(f, "\n");
	return 0;
}

static int rib_open(struct inode *inode, struct file *file)
{
	return single_open(file, rib_show, NULL);
}

static const struct file_operations rib_fops = {
	.owner = THIS_MODULE, .open = rib_open, .read = seq_read,
	.llseek = seq_lseek, .release = single_release,
};

static int __devinit a6_probe(struct i2c_client *client,
			      const struct i2c_device_id *id)
{
	int rc;

	if (gpio_request_one(A6_TCK, GPIOF_OUT_INIT_LOW, "a6_tck") ||
	    gpio_request_one(A6_TDIO, GPIOF_OUT_INIT_HIGH, "a6_tdio") ||
	    gpio_request_one(A6_WAKE, GPIOF_OUT_INIT_LOW, "a6_wake") ||
	    gpio_request_one(A6_IRQ, GPIOF_IN, "a6_irq")) {
		pr_err("rib: pins of the battery chip are taken\n");
		return -EBUSY;
	}
	a6 = client;
	mutex_lock(&chip_lock);
	a6_wake();
	rc = a6_read(A6_RSENSE);
	gpio_set_value(A6_WAKE, 0);
	mutex_unlock(&chip_lock);
	if (rc > 0 && 1000 / rc)
		rsense = 1000 / rc;
	wake_lock_init(&awake, WAKE_LOCK_SUSPEND, "rib-charge");
	debugfs_create_file("rib_power", 0400, NULL, NULL, &rib_fops);
	schedule_delayed_work(&rib_work, 0);
	return 0;
}

/* The state survives, the next measurement after waking up decides anew. */
static int a6_suspend(struct device *dev)
{
	cancel_delayed_work_sync(&rib_work);
	return 0;
}

static int a6_resume(struct device *dev)
{
	schedule_delayed_work(&rib_work, 0);
	return 0;
}

static SIMPLE_DEV_PM_OPS(a6_pm, a6_suspend, a6_resume);

static void a6_shutdown(struct i2c_client *client)
{
	cancel_delayed_work_sync(&rib_work);
	charge_switch(0);
}

static const struct i2c_device_id a6_ids[] = { { "rib-a6", 0 }, { } };

static struct i2c_driver a6_driver = {
	.driver = { .name = "rib-a6", .owner = THIS_MODULE, .pm = &a6_pm },
	.probe = a6_probe,
	.shutdown = a6_shutdown,
	.id_table = a6_ids,
};

static int __init a6_init(void)
{
	return i2c_add_driver(&a6_driver);
}
module_init(a6_init);

/* First I2C bus. The modem may use it too, hence the remote lock. */
static void rib_i2c_pins(int bus, int hw)
{
	unsigned i, dir = hw ? GPIO_CFG_INPUT : GPIO_CFG_OUTPUT;

	for (i = 70; !bus && i <= 71; i++)
		gpio_tlmm_config(GPIO_CFG(i, !!hw, dir, GPIO_CFG_NO_PULL,
					  GPIO_CFG_16MA), GPIO_CFG_ENABLE);
}

static struct msm_i2c_platform_data rib_i2c = {
	.clk_freq		= 100000,
	.pri_clk		= 70,
	.pri_dat		= 71,
	.rmutex			= 1,
	.rsl_id			= "D:I2C02000021",
	.msm_i2c_config_gpio	= rib_i2c_pins,
};

static struct i2c_board_info rib_i2c_devices[] __initdata = {
	{ I2C_BOARD_INFO("rib-a6", A6_ADDR) },
};

void __init rib_power_init(void)
{
	static const unsigned pins[] __initconst = {
		GPIO_CFG(A6_TCK, 0, GPIO_CFG_OUTPUT, GPIO_CFG_NO_PULL, GPIO_CFG_2MA),
		GPIO_CFG(A6_WAKE, 0, GPIO_CFG_OUTPUT, GPIO_CFG_PULL_DOWN, GPIO_CFG_2MA),
		GPIO_CFG(A6_TDIO, 0, GPIO_CFG_OUTPUT, GPIO_CFG_PULL_UP, GPIO_CFG_2MA),
		GPIO_CFG(A6_IRQ, 0, GPIO_CFG_INPUT, GPIO_CFG_PULL_UP, GPIO_CFG_2MA),
	};
	int i;

	for (i = 0; i < ARRAY_SIZE(pins); i++)
		gpio_tlmm_config(pins[i], GPIO_CFG_ENABLE);
	rib_i2c_pins(0, 1);
	msm_device_i2c.dev.platform_data = &rib_i2c;
	i2c_register_board_info(0, rib_i2c_devices, ARRAY_SIZE(rib_i2c_devices));
	platform_device_register(&msm_device_i2c);
}
