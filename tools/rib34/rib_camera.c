/*
 * Front camera of the Pre 3: an OV7739 that delivers finished 640x480 YUV
 * pictures over one MIPI lane. The image processor of the chip (VFE 3.1) only
 * writes them to memory, so none of Qualcomm's camera software is needed.
 * /dev/rib-camera: opening it starts the camera, every read gives the newest
 * picture (640x480, two bytes per pixel), closing it switches all of it off.
 *
 * Power sequence, sensor settings and register values are those of webOS.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/dma-mapping.h>
#include <linux/fs.h>
#include <linux/gpio.h>
#include <linux/i2c.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/platform_device.h>
#include <linux/regulator/consumer.h>
#include <linux/sched.h>
#include <linux/uaccess.h>
#include <linux/wait.h>
#include <mach/gpiomux.h>
#include <mach/irqs.h>
#include <mach/rpc_pmapp.h>
#include <mach/board.h>
#include "devices.h"
#include "footswitch.h"

struct reg_addr_val_pair_struct {
	u16 reg_addr;
	u8 reg_val;
};
#include "rib_camera_regs.h"

#define PIN_MCLK	15
#define PIN_REAR_DOWN	109
#define PIN_REAR_RESET	92	/* low: in reset */
#define PIN_DOWN	126	/* high: asleep */
#define PIN_RESET	127	/* low: in reset */
#define PIN_SELECT	107	/* low: front camera */

#define LINE		(640 * 2)
#define LINES		480
#define FRAME		(LINE * LINES)
#define BUFFERS		4

/* image processor */
#define V_RESET		0x004
#define V_CGC		0x00c
#define V_MODULES	0x010
#define V_CFG		0x014
#define V_IRQ_CMD	0x018
#define V_MASK0		0x01c
#define V_MASK1		0x020
#define V_CLEAR0	0x024
#define V_CLEAR1	0x028
#define V_STATUS0	0x02c
#define V_STATUS1	0x030
#define V_COMPOSITE	0x034
#define V_BUS_CMD	0x038
#define V_BUS_CFG	0x03c
#define V_XBAR0		0x040
#define V_XBAR1		0x044
#define V_WM_CFG	0x04c
#define V_WM_PING	0x050
#define V_WM_PONG	0x054
#define V_WM_UB		0x058
#define V_WM_SIZE	0x05c
#define V_WM_BUFFER	0x060
#define V_PINGPONG	0x180
#define V_AXI_CMD	0x1d8
#define V_AXI_STATUS	0x1dc
#define V_CAMIF_CMD	0x1e0
#define V_CAMIF		0x1e4
#define V_CAMIF_STATUS	0x204
#define V_UPDATE	0x260
#define V_AXI_CFG	0x600
#define DONE0		(1 << 21)
#define RESET_DONE	(1 << 22)

/* MIPI receiver */
#define C_PHY		0x00
#define C_PROTOCOL	0x04
#define C_STATUS	0x08
#define C_MASK		0x0c
#define C_CALIBRATION	0x18
#define C_D1		0x20
#define C_CONTROL	0x24
#define C_D2		0x2c
#define C_D3		0x30
#define C_D0		0x34
#define C_D0_2		0x38
#define C_CLOCK		0x48

static const char * const clock_names[] = {
	"vfe_pclk", "vfe_clk", "camif_pad_pclk", "csi_pclk", "csi_vfe_clk",
	"csi_clk", "ebi1_vfe_clk", "cam_m_clk",
};
static const unsigned long clock_rates[] = {
	0, 122880000, 0, 0, 0, 153600000, 192000000, 24000000,
};
#define CLOCKS ARRAY_SIZE(clock_names)

static struct {
	struct platform_device *pdev;
	struct mutex lock;
	spinlock_t irq_lock;
	wait_queue_head_t wait;
	void __iomem *vfe, *csi;
	struct clk *clocks[CLOCKS];
	struct regulator *io, *analog, *rail;
	struct i2c_adapter *bus;
	void *mem;
	dma_addr_t dma[BUFFERS];
	int slot[2], ready, reading;
	unsigned free;			/* one bit for each buffer */
	unsigned frames, dropped, errors, csi_errors;
	bool open, reset_done;
} cam;

/* Coloured bars made by the sensor, to test the camera in the dark. */
static bool pattern;
module_param(pattern, bool, 0600);

static void v_w(u32 value, int reg)
{
	writel(value, cam.vfe + reg);
}

static void to_hardware(int b)
{
	cam.dma[b] = dma_map_single(&cam.pdev->dev, cam.mem + b * FRAME, FRAME,
				    DMA_FROM_DEVICE);
}

static irqreturn_t csi_irq(int irq, void *unused)
{
	u32 status = readl(cam.csi + C_STATUS);

	writel(status, cam.csi + C_STATUS);
	if (status)
		cam.csi_errors++;
	return IRQ_HANDLED;
}

static irqreturn_t vfe_irq(int irq, void *unused)
{
	u32 s0 = readl(cam.vfe + V_STATUS0), s1 = readl(cam.vfe + V_STATUS1);

	v_w(s0, V_CLEAR0);
	v_w(s1, V_CLEAR1);
	mb();
	v_w(1, V_IRQ_CMD);
	if (s1 & RESET_DONE) {
		cam.reset_done = true;
		wake_up(&cam.wait);
	}
	if (s1 & 0x3fffff)
		cam.errors++;
	if (s0 & DONE0) {
		/* The bit shows the half being filled now. */
		int half = readl(cam.vfe + V_PINGPONG) & 1 ? 0 : 1, next;

		spin_lock(&cam.irq_lock);
		if (cam.free) {
			next = __ffs(cam.free);
			cam.free &= ~(1 << next);
			if (cam.ready >= 0)
				cam.free |= 1 << cam.ready;
		} else {
			next = cam.ready;
			cam.dropped++;
		}
		if (next >= 0) {
			cam.ready = cam.slot[half];
			cam.slot[half] = next;
			v_w(cam.dma[next], half ? V_WM_PONG : V_WM_PING);
		}
		cam.frames++;
		spin_unlock(&cam.irq_lock);
		wake_up(&cam.wait);
	}
	return IRQ_HANDLED;
}

static int sensor(u16 reg, u8 *value, bool write)
{
	u8 out[3] = { reg >> 8, reg, write ? *value : 0 };
	struct i2c_msg m[2] = {
		{ .addr = 0x3c, .len = write ? 3 : 2, .buf = out },
		{ .addr = 0x3c, .flags = I2C_M_RD, .len = 1, .buf = value },
	};
	int n = write ? 1 : 2, rc = i2c_transfer(cam.bus, m, n);

	return rc == n ? 0 : rc < 0 ? rc : -EIO;
}

static void pins(bool on)
{
	static const u8 pin[] = { PIN_REAR_DOWN, PIN_DOWN, PIN_REAR_RESET,
				  PIN_RESET, PIN_SELECT };
	int i;

	if (!on)
		gpio_tlmm_config(GPIO_CFG(PIN_MCLK, 0, GPIO_CFG_INPUT,
			GPIO_CFG_PULL_DOWN, GPIO_CFG_2MA), GPIO_CFG_ENABLE);
	for (i = 0; i < ARRAY_SIZE(pin); i++)
		gpio_tlmm_config(GPIO_CFG(pin[i], 0,
			on ? GPIO_CFG_OUTPUT : GPIO_CFG_INPUT,
			on ? GPIO_CFG_PULL_UP : GPIO_CFG_PULL_DOWN,
			on ? GPIO_CFG_4MA : GPIO_CFG_2MA), GPIO_CFG_ENABLE);
}

static void power_off(void)
{
	int i;

	gpio_set_value(PIN_DOWN, 1);
	for (i = CLOCKS - 1; i >= 0; i--)
		if (cam.clocks[i]) {
			clk_disable_unprepare(cam.clocks[i]);
			clk_put(cam.clocks[i]);
			cam.clocks[i] = NULL;
		}
	pins(false);
	/* The bus driver stops its clock a moment after the last transfer. */
	msleep(50);
	if (cam.rail)
		regulator_disable(cam.rail);
	if (cam.io)
		regulator_disable(cam.io);
	if (cam.analog)
		regulator_disable(cam.analog);
	regulator_put(cam.rail);
	regulator_put(cam.io);
	regulator_put(cam.analog);
	cam.rail = cam.io = cam.analog = NULL;
	pmapp_smps_mode_vote("CAMD", PMAPP_VREG_S4,
			     PMAPP_SMPS_MODE_VOTE_DONTCARE);
}

static int supply(struct regulator **r, const char *name, int uv)
{
	struct regulator *got = regulator_get(NULL, name);
	int rc;

	if (IS_ERR(got))
		return PTR_ERR(got);
	rc = uv ? regulator_set_voltage(got, uv, uv) : 0;
	if (!rc)
		rc = regulator_enable(got);
	if (rc) {
		pr_err("rib-camera: supply %s: %d\n", name, rc);
		regulator_put(got);
		return rc;
	}
	*r = got;
	return 0;
}

static int power_on(void)
{
	int i, rc;

	pmapp_smps_mode_vote("CAMD", PMAPP_VREG_S4, PMAPP_SMPS_MODE_VOTE_PWM);
	rc = supply(&cam.io, "wlan", 1800000);
	if (!rc)
		rc = supply(&cam.analog, "gp2", 2850000);
	if (!rc)
		rc = supply(&cam.rail, "fs_vfe", 0);
	if (rc)
		return rc;
	gpio_set_value(PIN_REAR_RESET, 0);
	gpio_set_value(PIN_REAR_DOWN, 1);
	gpio_set_value(PIN_DOWN, 1);
	gpio_set_value(PIN_RESET, 0);
	gpio_set_value(PIN_SELECT, 0);
	pins(true);
	msleep(8);
	gpio_set_value(PIN_DOWN, 0);
	gpio_set_value(PIN_RESET, 1);
	msleep(1);
	for (i = 0; i < CLOCKS; i++) {
		struct clk *c = clk_get(NULL, clock_names[i]);

		if (IS_ERR(c)) {
			pr_err("rib-camera: no clock %s\n", clock_names[i]);
			return PTR_ERR(c);
		}
		if (clock_rates[i])
			clk_set_rate(c, clock_rates[i]);
		rc = clk_prepare_enable(c);
		if (rc) {
			pr_err("rib-camera: clock %s: %d\n", clock_names[i], rc);
			clk_put(c);
			return rc;
		}
		cam.clocks[i] = c;
	}
	gpio_tlmm_config(GPIO_CFG(PIN_MCLK, 1, GPIO_CFG_OUTPUT,
		GPIO_CFG_PULL_DOWN, GPIO_CFG_4MA), GPIO_CFG_ENABLE);
	msleep(25);
	return 0;
}

static void csi_start(void)
{
	writel(4, cam.csi + C_PHY);
	writel(0x8000000, cam.csi + C_PROTOCOL);
	/* 8 bits, errors corrected, kind of data read from the packets */
	writel(0x200000 | 0x40000 | 0x20000, cam.csi + C_PROTOCOL);
	writel(1 << 22 | 1 << 21 | 1 << 20 | 1 << 7, cam.csi + C_CALIBRATION);
	writel(7 << 24 | 0xf << 16 | 1 << 4 | 1 << 3, cam.csi + C_D0_2);
	writel(0xf << 24 | 1 << 2, cam.csi + C_CLOCK);
	writel(0, cam.csi + C_D0);
	writel(1 << 9 | 1 << 8, cam.csi + C_D1);
	writel(0, cam.csi + C_D2);
	writel(0, cam.csi + C_D3);
	writel(0xe4 << 8 | 4, cam.csi + C_CONTROL);	/* one lane */
	writel(0xfff7f3ff, cam.csi + C_MASK);
	writel(0xfff7f3ff, cam.csi + C_STATUS);
}

static int vfe_reset(void)
{
	cam.reset_done = false;
	v_w(0, V_MASK0);
	v_w(0, V_MASK1);
	v_w(~0, V_CLEAR0);
	v_w(~0, V_CLEAR1);
	mb();
	v_w(1, V_IRQ_CMD);
	v_w(RESET_DONE, V_MASK1);
	mb();
	v_w(0x3ff, V_RESET);
	return wait_event_timeout(cam.wait, cam.reset_done, HZ / 2) ?
		0 : -ETIMEDOUT;
}

static int vfe_start(void)
{
	int rc = vfe_reset();

	if (rc) {
		pr_err("rib-camera: image processor does not answer\n");
		return rc;
	}
	v_w(0xfffff, V_CGC);
	/* Every byte of the sensor goes past the processing into memory. */
	v_w(0x2aaa771, V_BUS_CFG);
	v_w(0x60, V_XBAR0);
	v_w(0, V_XBAR1);
	v_w(cam.dma[cam.slot[0]], V_WM_PING);
	v_w(cam.dma[cam.slot[1]], V_WM_PONG);
	v_w(0x38f, V_WM_UB);
	v_w((LINE / 16 - 1) << 16 | (LINES - 1), V_WM_SIZE);
	v_w((LINE / 8) << 16 | (LINES - 1) << 4 | 2, V_WM_BUFFER);
	v_w(1, V_WM_CFG);
	v_w(0x400, V_CAMIF);
	v_w(0, V_CAMIF + 4);
	v_w(LINES << 16 | LINE, V_CAMIF + 8);
	v_w(LINE - 1, V_CAMIF + 12);
	v_w(LINES - 1, V_CAMIF + 16);
	v_w(~0, V_CAMIF + 20);
	v_w(0, V_CAMIF + 24);
	v_w(0x3fff3fff, V_CAMIF + 28);
	v_w(0x234, V_CFG);
	v_w(0, V_MODULES);
	v_w(1 << 0, V_COMPOSITE);
	mb();
	v_w(0x7fff, V_BUS_CMD);
	v_w(DONE0, V_MASK0);
	v_w(RESET_DONE | 0x3fffff, V_MASK1);
	v_w(0x80000000, V_AXI_CFG);
	mb();
	v_w(1, V_UPDATE);
	v_w(1, V_CAMIF_CMD);
	mb();
	return 0;
}

static void vfe_stop(void)
{
	int i;

	v_w(0, V_MASK0);
	v_w(2, V_CAMIF_CMD);
	mb();
	v_w(1, V_AXI_CMD);
	for (i = 0; i < 100 && !(readl(cam.vfe + V_AXI_STATUS) & 1); i++)
		msleep(1);
	if (i == 100)
		pr_err("rib-camera: memory bus still busy\n");
	v_w(0, V_AXI_CMD);
	mb();
	if (vfe_reset())
		pr_err("rib-camera: reset after use failed\n");
	v_w(0, V_MASK1);
	v_w(1 << 0, V_BUS_CMD);
}

static int sensor_start(void)
{
	u8 hi = 0, lo = 0, v = 0x82;
	int i, rc;

	rc = sensor(0x300a, &hi, false);
	if (!rc)
		rc = sensor(0x300b, &lo, false);
	if (rc) {
		pr_err("rib-camera: sensor does not answer: %d\n", rc);
		return rc;
	}
	if (hi != 0x77 || (lo != 0x39 && lo != 0x36)) {
		pr_err("rib-camera: unknown sensor %02x%02x\n", hi, lo);
		return -ENODEV;
	}
	rc = sensor(0x3008, &v, true);
	msleep(5);
	csi_start();
	msleep(10);
	for (i = 0; !rc && i < ARRAY_SIZE(ov7739_init_settings_array); i++) {
		v = ov7739_init_settings_array[i].reg_val;
		rc = sensor(ov7739_init_settings_array[i].reg_addr, &v, true);
	}
	v = 0x80;
	if (!rc && pattern)
		rc = sensor(0x503d, &v, true);
	if (rc)
		pr_err("rib-camera: sensor setting %d: %d\n", i, rc);
	return rc;
}

static void stop(void)
{
	int i;

	vfe_stop();
	for (i = 0; i < 4; i++)
		writel(0, cam.csi + C_D0_2 + i * 4);
	writel(0, cam.csi + C_CLOCK);
	msleep(10);
	free_irq(INT_VFE, &cam);
	free_irq(INT_CSI, &cam);
	for (i = 0; i < BUFFERS; i++)
		if (i != cam.reading)
			dma_unmap_single(&cam.pdev->dev, cam.dma[i], FRAME,
					 DMA_FROM_DEVICE);
}

static int rib_camera_open(struct inode *inode, struct file *file)
{
	int i, rc;

	mutex_lock(&cam.lock);
	rc = cam.open ? -EBUSY : 0;
	if (rc)
		goto out;
	rc = power_on();
	if (rc)
		goto off;
	cam.frames = cam.dropped = cam.errors = cam.csi_errors = 0;
	cam.slot[0] = 0;
	cam.slot[1] = 1;
	cam.free = 1 << 2 | 1 << 3;
	cam.ready = cam.reading = -1;
	for (i = 0; i < BUFFERS; i++)
		to_hardware(i);
	rc = request_irq(INT_VFE, vfe_irq, IRQF_TRIGGER_RISING, "vfe", &cam);
	if (rc)
		goto unmap;
	rc = request_irq(INT_CSI, csi_irq, IRQF_TRIGGER_RISING, "csi", &cam);
	if (rc) {
		free_irq(INT_VFE, &cam);
		goto unmap;
	}
	rc = vfe_start();
	if (!rc)
		rc = sensor_start();
	if (rc) {
		stop();
		goto off;
	}
	cam.open = true;
	goto out;
unmap:
	for (i = 0; i < BUFFERS; i++)
		dma_unmap_single(&cam.pdev->dev, cam.dma[i], FRAME,
				 DMA_FROM_DEVICE);
off:
	power_off();
out:
	mutex_unlock(&cam.lock);
	return rc;
}

static ssize_t rib_camera_read(struct file *file, char __user *to, size_t n,
			       loff_t *pos)
{
	unsigned long flags;
	long rc;
	int b;

	if (n < FRAME)
		return -EINVAL;
	if (mutex_lock_interruptible(&cam.lock))
		return -ERESTARTSYS;
	rc = wait_event_interruptible_timeout(cam.wait, cam.ready >= 0, 2 * HZ);
	if (rc <= 0) {
		if (!rc)
			pr_err("rib-camera: no picture, status %08x, camif %08x, "
			       "bus %08x, %u errors, %u of the receiver\n",
			       readl(cam.vfe + V_STATUS0),
			       readl(cam.vfe + V_CAMIF_STATUS),
			       readl(cam.vfe + V_PINGPONG), cam.errors,
			       cam.csi_errors);
		rc = rc ? rc : -ETIMEDOUT;
		goto out;
	}
	spin_lock_irqsave(&cam.irq_lock, flags);
	b = cam.reading = cam.ready;
	cam.ready = -1;
	spin_unlock_irqrestore(&cam.irq_lock, flags);
	dma_unmap_single(&cam.pdev->dev, cam.dma[b], FRAME, DMA_FROM_DEVICE);
	rc = copy_to_user(to, cam.mem + b * FRAME, FRAME) ? -EFAULT : FRAME;
	to_hardware(b);
	spin_lock_irqsave(&cam.irq_lock, flags);
	cam.reading = -1;
	cam.free |= 1 << b;
	spin_unlock_irqrestore(&cam.irq_lock, flags);
out:
	mutex_unlock(&cam.lock);
	return rc;
}

static int rib_camera_release(struct inode *inode, struct file *file)
{
	mutex_lock(&cam.lock);
	stop();
	power_off();
	cam.open = false;
	pr_info("rib-camera: %u pictures, %u not fetched, %u errors, "
		"%u of the receiver\n", cam.frames, cam.dropped, cam.errors,
		cam.csi_errors);
	mutex_unlock(&cam.lock);
	return 0;
}

static const struct file_operations rib_camera_fops = {
	.owner		= THIS_MODULE,
	.open		= rib_camera_open,
	.read		= rib_camera_read,
	.release	= rib_camera_release,
	.llseek		= no_llseek,
};

static struct miscdevice rib_camera_dev = {
	.minor	= MISC_DYNAMIC_MINOR,
	.name	= "rib-camera",
	.fops	= &rib_camera_fops,
};

/* The bus has pins of its own. */
static void bus_pins(int bus, int hw)
{
}

static struct msm_i2c_platform_data bus_data = {
	.clk_freq		= 100000,
	.msm_i2c_config_gpio	= bus_pins,
};

static struct platform_device *rib_camera_parts[] __initdata = {
	FS_PCOM(FS_VFE, "fs_vfe", NULL),
	&msm_device_i2c_2,
};

static int __init rib_camera_init(void)
{
	static const u8 pin[] = { PIN_MCLK, PIN_REAR_DOWN, PIN_DOWN,
				  PIN_REAR_RESET, PIN_RESET, PIN_SELECT };
	int i;

	mutex_init(&cam.lock);
	spin_lock_init(&cam.irq_lock);
	init_waitqueue_head(&cam.wait);
	cam.ready = cam.reading = -1;
	msm_device_i2c_2.dev.platform_data = &bus_data;
	platform_add_devices(rib_camera_parts, ARRAY_SIZE(rib_camera_parts));
	for (i = 0; i < ARRAY_SIZE(pin); i++)
		if (gpio_request(pin[i], "camera"))
			pr_err("rib-camera: pin %d is taken\n", pin[i]);
	pins(false);
	cam.pdev = platform_device_register_simple("rib-camera", -1, NULL, 0);
	if (IS_ERR(cam.pdev))
		return PTR_ERR(cam.pdev);
	cam.pdev->dev.coherent_dma_mask = DMA_BIT_MASK(32);
	/* Later there is no such piece of memory any more. */
	cam.mem = alloc_pages_exact(BUFFERS * FRAME, GFP_KERNEL);
	cam.bus = i2c_get_adapter(2);
	cam.vfe = ioremap(0xa6000000, 0x1000);
	cam.csi = ioremap(0xa6100000, 0x400);
	if (!cam.mem || !cam.bus || !cam.vfe || !cam.csi) {
		pr_err("rib-camera: not available (%d %d %d)\n", !!cam.mem,
		       !!cam.bus, !!cam.vfe);
		return -ENODEV;
	}
	return misc_register(&rib_camera_dev);
}
late_initcall(rib_camera_init);
