/*
 * Power chip PM8058 of the Palm Pre 3 ("rib"): the bus to it, its interrupts,
 * pins and keyboard matrix. The modem uses the same bus, so every access
 * takes a lock in the shared memory (Dekker's algorithm, as in Linux 3.4).
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#include <linux/delay.h>
#include <linux/input.h>
#include <linux/input/matrix_keypad.h>
#include <linux/input/pmic8xxx-keypad.h>
#include <linux/mfd/pm8xxx/core.h>
#include <linux/mfd/pm8xxx/gpio.h>
#include <linux/mfd/pm8xxx/irq.h>
#include "rib.h"

#define PM8058_SSBI		0xAD900000
#define PM8058_INT_GPIO		27
#define PM8058_GPIO(n)		(NR_GPIO_IRQS + (n))
#define PM8058_IRQ(block, bit)	(PMIC8058_IRQ_BASE + (block) * 8 + (bit))

#define SSBI2_CMD		0x08
#define SSBI2_RD		0x10
#define SSBI2_STATUS		0x14
#define SSBI2_MODE2		0x1C
#define SSBI_READ		BIT(24)
#define SSBI_RD_READY		BIT(2)
#define SSBI_READY		BIT(1)
#define SSBI_BUSY		BIT(0)

/* Modem and processor find the lock by its name in this part of the memory. */
#define SMEM_HEAP_INFO_AT	0xC0	/* behind 4 calls and 32 versions */
#define SMEM_TOC_AT		0xD0
#define SMEM_DAL_AREA		404

struct dal_chunk {
	u32 size;
	char name[12];
	u32 lock, reserved, type, version;
};

struct dekker {
	u8 self, other, next_yield, pad;
};

static struct dekker __iomem *lock;
static void __iomem *ssbi;
static DEFINE_SPINLOCK(ssbi_lock);
static struct pm_irq_chip *irqs;
static u8 revision;

static struct dekker __iomem *find_lock(const char *name)
{
	void __iomem *ram = MSM_SHARED_RAM_BASE;
	void __iomem *entry = ram + SMEM_TOC_AT + SMEM_DAL_AREA * 16;
	u32 at = readl(entry + 4), end = at + readl(entry + 8);

	if (readl(ram + SMEM_HEAP_INFO_AT) != 1 || readl(entry) != 1 ||
	    end > MSM_SHARED_RAM_SIZE || at >= end)
		return NULL;
	for (at = ALIGN(at, 4096); at + sizeof(struct dal_chunk) < end;) {
		struct dal_chunk c;

		memcpy_fromio(&c, ram + at, sizeof(c));
		if (!c.size)
			break;
		if (!strncmp(c.name, name, sizeof(c.name)))
			return ram + at + offsetof(struct dal_chunk, lock);
		if (c.size > end - at)
			break;
		at += c.size;
	}
	return NULL;
}

static void take(void)
{
	writeb(1, &lock->self);
	mb();
	while (readb(&lock->other)) {
		if (!readb(&lock->next_yield))
			writeb(0, &lock->self);
		while (readb(&lock->other))
			cpu_relax();
		writeb(1, &lock->self);
		mb();
	}
	writeb(0, &lock->next_yield);
	mb();
}

static void release(void)
{
	mb();
	writeb(0, &lock->self);
}

static int wait_for(u32 set, u32 clear)
{
	int us;

	for (us = 0; us < 100; us++) {
		u32 state = readl(ssbi + SSBI2_STATUS);

		if ((state & set) == set && !(state & clear))
			return 0;
		udelay(1);
	}
	pr_err("rib: power chip does not answer, state %x\n",
	       readl(ssbi + SSBI2_STATUS));
	return -ETIMEDOUT;
}

static int transfer(u16 reg, u8 *data, int count, bool write)
{
	unsigned long flags;
	int rc = 0;

	spin_lock_irqsave(&ssbi_lock, flags);
	take();
	writel((readl(ssbi + SSBI2_MODE2) & 0x0F) | (reg >> 8 & 0x7F) << 4,
	       ssbi + SSBI2_MODE2);
	for (; count > 0 && !rc; count--, data++) {
		rc = wait_for(SSBI_READY, 0);
		if (rc)
			break;
		if (write) {
			writel((reg & 0xFF) << 16 | *data, ssbi + SSBI2_CMD);
			rc = wait_for(0, SSBI_BUSY);
		} else {
			writel(SSBI_READ | (reg & 0xFF) << 16,
			       ssbi + SSBI2_CMD);
			rc = wait_for(SSBI_RD_READY, 0);
			if (!rc)
				*data = readl(ssbi + SSBI2_RD);
		}
	}
	release();
	spin_unlock_irqrestore(&ssbi_lock, flags);
	return rc;
}

static int rib_pm_readb(const struct device *dev, u16 reg, u8 *val)
{
	return transfer(reg, val, 1, false);
}

static int rib_pm_writeb(const struct device *dev, u16 reg, u8 val)
{
	return transfer(reg, &val, 1, true);
}

static int rib_pm_read(const struct device *dev, u16 reg, u8 *buf, int n)
{
	return transfer(reg, buf, n, false);
}

static int rib_pm_write(const struct device *dev, u16 reg, u8 *buf, int n)
{
	return transfer(reg, buf, n, true);
}

static int rib_pm_irq_state(const struct device *dev, int irq)
{
	return pm8xxx_get_irq_stat(irqs, irq);
}

static enum pm8xxx_version rib_pm_version(const struct device *dev)
{
	return PM8XXX_VERSION_8058;
}

static int rib_pm_revision(const struct device *dev)
{
	return revision & 0x0F;
}

static struct pm8xxx_drvdata rib_pm_calls = {
	.pmic_readb		= rib_pm_readb,
	.pmic_writeb		= rib_pm_writeb,
	.pmic_read_buf		= rib_pm_read,
	.pmic_write_buf		= rib_pm_write,
	.pmic_read_irq_stat	= rib_pm_irq_state,
	.pmic_get_version	= rib_pm_version,
	.pmic_get_revision	= rib_pm_revision,
};

/* Same codes as Palm's kernel, so that one system works with both. */
#define RIB_KEY_ALT		246

static const unsigned int rib_keymap[] = {
	KEY(4, 0, KEY_Q), KEY(4, 1, KEY_W), KEY(4, 2, KEY_E), KEY(4, 3, KEY_R),
	KEY(4, 4, KEY_T), KEY(4, 5, KEY_Y), KEY(4, 6, KEY_U),
	KEY(3, 0, KEY_A), KEY(3, 1, KEY_S), KEY(3, 2, KEY_D), KEY(3, 3, KEY_F),
	KEY(3, 4, KEY_G), KEY(3, 5, KEY_H), KEY(3, 6, KEY_J),
	KEY(2, 0, KEY_LEFTSHIFT), KEY(2, 1, KEY_Z), KEY(2, 2, KEY_X),
	KEY(2, 3, KEY_C), KEY(2, 4, KEY_V), KEY(2, 5, KEY_B), KEY(2, 6, KEY_N),
	KEY(1, 0, KEY_RIGHTALT), KEY(1, 1, KEY_0), KEY(1, 2, KEY_SPACE),
	KEY(1, 3, KEY_DOT), KEY(1, 4, RIB_KEY_ALT), KEY(1, 5, KEY_M),
	KEY(1, 6, KEY_COMMA),
	KEY(0, 0, KEY_I), KEY(0, 1, KEY_O), KEY(0, 2, KEY_P), KEY(0, 3, KEY_K),
	KEY(0, 4, KEY_L), KEY(0, 5, KEY_BACKSPACE), KEY(0, 6, KEY_ENTER),
};

static const struct matrix_keymap_data rib_keymap_data = {
	.keymap		= rib_keymap,
	.keymap_size	= ARRAY_SIZE(rib_keymap),
};

static const struct pm8xxx_keypad_platform_data rib_keypad = {
	.input_name		= "rib-keypad",
	.input_phys_device	= "rib-keypad/input0",
	.num_rows		= 5,
	.num_cols		= 7,
	.rows_gpio_start	= PM8058_GPIO(8),
	.cols_gpio_start	= PM8058_GPIO(0),
	.debounce_ms		= 10,
	.scan_delay_ms		= 32,
	.row_hold_ns		= 91500,
	.wakeup			= 1,
	.rep			= 1,
	.keymap_data		= &rib_keymap_data,
};

static const struct pm8xxx_gpio_platform_data rib_pm_gpio = {
	.gpio_base		= PM8058_GPIO(0),
	.gpio_cdata		= { .ngpios = 40 },
};

static const struct pm8xxx_irq_platform_data rib_pm_irq = {
	.irq_base		= PMIC8058_IRQ_BASE,
	.irq_cdata		= { .nirqs = 256, .base_addr = 0x1BB },
	.devirq			= NR_MSM_IRQS + PM8058_INT_GPIO,
	.irq_trigger_flag	= IRQF_TRIGGER_LOW,
};

static const struct resource gpio_res[] = {
	{ .start = PM8058_IRQ(24, 0), .end = PM8058_IRQ(24, 39),
	  .flags = IORESOURCE_IRQ },
};

static const struct resource keypad_res[] = {
	DEFINE_RES_IRQ(PM8058_IRQ(9, 2)),
	DEFINE_RES_IRQ(PM8058_IRQ(9, 3)),
};

/* Seconds counter of the chip, read only: its control register and value. */
static int counter_get(char *buf, const struct kernel_param *kp)
{
	u8 ctrl, v[4], again[4];
	int n, i;

	if (!ssbi || transfer(0x1E8, &ctrl, 1, false))
		return -ENODEV;
	for (n = 0; n < 5; n++) {
		for (i = 0; i < 8; i++)
			if (transfer(0x1EE + i % 4, i < 4 ? &v[i] : &again[i - 4],
				     1, false))
				return -EIO;
		if (!memcmp(v, again, 4))
			return sprintf(buf, "%u %u", ctrl, v[0] | v[1] << 8 |
				       v[2] << 16 | (u32)v[3] << 24);
	}
	return -EAGAIN;
}
static const struct kernel_param_ops counter_ops = { .get = counter_get };
module_param_cb(counter, &counter_ops, NULL, 0444);

static int rib_pm_probe(struct platform_device *pdev)
{
	static const unsigned int pin[] = {
		GPIO_CFG(PM8058_INT_GPIO, 1, GPIO_CFG_INPUT, GPIO_CFG_NO_PULL,
			 GPIO_CFG_2MA),
	};
	struct platform_device *child;

	lock = find_lock("PMIC_SSBI");
	if (!lock) {
		dev_err(&pdev->dev, "no lock shared with the modem\n");
		return -ENODEV;
	}
	ssbi = ioremap(PM8058_SSBI, SZ_4K);
	if (!ssbi)
		return -ENOMEM;
	platform_set_drvdata(pdev, &rib_pm_calls);
	if (transfer(0x002, &revision, 1, false) || revision >> 4 != 0xE) {
		dev_err(&pdev->dev, "no PM8058, revision %x\n", revision);
		return -ENODEV;
	}
	dev_info(&pdev->dev, "PM8058 revision %x\n", revision);
	rib_pins(pin, 1);
	irqs = pm8xxx_irq_init(&pdev->dev, &rib_pm_irq);
	if (IS_ERR(irqs))
		return PTR_ERR(irqs);
	child = platform_device_register_resndata(&pdev->dev,
		PM8XXX_GPIO_DEV_NAME, -1, gpio_res, 1, &rib_pm_gpio,
		sizeof(rib_pm_gpio));
	if (IS_ERR(child))
		return PTR_ERR(child);
	return PTR_ERR_OR_ZERO(platform_device_register_resndata(&pdev->dev,
		PM8XXX_KEYPAD_DEV_NAME, -1, keypad_res, 2, &rib_keypad,
		sizeof(rib_keypad)));
}

static struct platform_driver rib_pm_driver = {
	.driver	= { .name = "rib-pm8058", .suppress_bind_attrs = true },
	.probe	= rib_pm_probe,
};

static int __init rib_pm_init(void)
{
	platform_device_register_simple("rib-pm8058", -1, NULL, 0);
	return platform_driver_register(&rib_pm_driver);
}
subsys_initcall(rib_pm_init);
