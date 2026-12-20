/*
 * Both cameras of the Pre 3. The image processor of the chip (VFE 3.1) only
 * writes their pictures to memory, so none of Qualcomm's camera software is
 * needed. Opening a device starts its camera, every read gives the newest
 * picture, closing it switches all of it off. Only one of them can be open.
 *
 * /dev/rib-camera: at the front, an OV7739 that delivers finished pictures
 * (640x480, two bytes per pixel).
 * /dev/rib-camera-rear: at the back, an MT9P013. It only counts
 * light: 1296x972, one byte per pixel behind a red, green or blue filter.
 * Exposure and focus are up to the program, see rib_camera_ioctl.
 * /dev/rib-camera-large: one picture of it with all 2608x1960 pixels, taken
 * with the exposure and focus used last.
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
#include <linux/memblock.h>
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
struct word_setting {
	u16 reg, value;
};
#include "rib_camera_regs.h"

#define PIN_MCLK	15
#define PIN_REAR_DOWN	109
#define PIN_REAR_RESET	92	/* low: in reset */
#define PIN_DOWN	126	/* high: asleep */
#define PIN_RESET	127	/* low: in reset */
#define PIN_SELECT	107	/* low: front camera */

#define REAR_WIDTH	1296
#define REAR_LINES	972
#define LARGE_WIDTH	2608
#define LARGE_LINES	1960
#define BUFFERS		4
#define SPACE		(REAR_WIDTH * REAR_LINES)	/* for each of them */
#define SKIP		3	/* pictures until the exposure is right */

#define REAR_CHIP	0x36
#define LENS_CHIP	0x45

/* For /dev/rib-camera-rear: lines of light for each picture (up to 1050) in the
 * lower half, gain as in register 305e (8 to 511) in the upper one; and the place of the lens from 0 (close) to 30 (far away). */
#define RIB_CAMERA_EXPOSURE	_IOW('r', 1, u32)
#define RIB_CAMERA_FOCUS	_IOW('r', 2, u32)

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
	bool open, reset_done, rear, large;
	unsigned line, lines, frame;	/* bytes, number, bytes */
	int lens_far, lens_close;
	unsigned light, gain, step;	/* used last */
} cam = { .light = 634, .gain = 32, .step = 30 };

/* The large picture needs one piece of memory, which only exists at the start. */
static phys_addr_t rib_camera_memory;

void __init rib_camera_reserve(void)
{
	BUILD_BUG_ON(BUFFERS * SPACE > LARGE_WIDTH * LARGE_LINES);
	rib_camera_memory = memblock_alloc(LARGE_WIDTH * LARGE_LINES, PAGE_SIZE);
}

/* Coloured bars made by the sensor, to test the camera in the dark. */
static bool pattern;
module_param(pattern, bool, 0600);

static int buffers(void)
{
	return cam.large ? 1 : BUFFERS;
}

static void v_w(u32 value, int reg)
{
	writel(value, cam.vfe + reg);
}

static void to_hardware(int b)
{
	cam.dma[b] = dma_map_single(&cam.pdev->dev, cam.mem + b * SPACE, cam.frame,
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
	if (s0 & DONE0 && cam.large) {
		/* Stop in the pause before the next one, it has the same place. */
		if (++cam.frames == SKIP) {
			v_w(2, V_CAMIF_CMD);
			cam.ready = 0;
			wake_up(&cam.wait);
		}
	} else if (s0 & DONE0) {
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

static int word(u16 reg, u16 *value, bool write)
{
	u8 b[4] = { reg >> 8, reg, *value >> 8, *value };
	struct i2c_msg m[2] = {
		{ .addr = REAR_CHIP, .len = write ? 4 : 2, .buf = b },
		{ .addr = REAR_CHIP, .flags = I2C_M_RD, .len = 2, .buf = b + 2 },
	};
	int n = write ? 1 : 2, rc = i2c_transfer(cam.bus, m, n);

	if (rc != n)
		return rc < 0 ? rc : -EIO;
	*value = b[2] << 8 | b[3];
	return 0;
}

static int words(const struct word_setting *s, int n)
{
	int i, rc = 0;

	for (i = 0; !rc && i < n; i++) {
		u16 value = s[i].value;

		rc = word(s[i].reg, &value, true);
		if (rc)
			pr_err("rib-camera: setting %04x: %d\n", s[i].reg, rc);
	}
	return rc;
}

static int lens(u8 reg, int value)
{
	u8 b[2] = { reg, value };
	struct i2c_msg m = { .addr = LENS_CHIP, .len = 2, .buf = b };
	int rc = i2c_transfer(cam.bus, &m, 1);

	return rc == 1 ? 0 : rc < 0 ? rc : -EIO;
}

static int lens_read(u8 reg)
{
	u8 b[2];
	struct i2c_msg m[2] = {
		{ .addr = LENS_CHIP, .len = 1, .buf = &reg },
		{ .addr = LENS_CHIP, .flags = I2C_M_RD, .len = 2, .buf = b },
	};
	int rc = i2c_transfer(cam.bus, m, 2);

	return rc == 2 ? b[0] << 8 | b[1] : rc < 0 ? rc : -EIO;
}

/* step: 0 (close) to 30 (far away), ms: how long the way may take */
static int focus(unsigned step, int ms)
{
	int at, rc;

	if (step > 30 || cam.lens_far <= cam.lens_close)
		return -EINVAL;
	at = min(cam.lens_close +
		 (cam.lens_far - cam.lens_close) * (int)step / 30, 1023);
	rc = lens(0x01, 0x34 | 0x10);
	if (!rc)
		rc = lens(0x05, at >> 8);
	if (!rc)
		rc = lens(0x06, at & 0xff);
	if (!rc)
		rc = lens(0x0b, ms);
	if (!rc)
		rc = lens(0x07, 0x44 | 0x01);
	if (!rc)
		cam.step = step;
	return rc;
}

static int exposure(unsigned lines, unsigned gain)
{
	const struct word_setting s[] = {
		{ 0x0104, 0x0100 },	/* both with the same picture */
		{ 0x305e, 0x1000 | gain },
		/* Small pictures add up two pixels each, so the large one needs
		 * twice the time. Its lines last 38.9 instead of 31.5 us. */
		{ 0x3012, cam.large ? max(lines * 1622 / 1000, 1u) : lines },
		{ 0x0104, 0 },
	};

	if (!lines || lines > 1050 || gain < 8 || gain > 0x1ff)
		return -EINVAL;
	cam.light = lines;
	cam.gain = gain;
	return words(s, ARRAY_SIZE(s));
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

	if (cam.rear)
		gpio_set_value(PIN_REAR_RESET, 0);
	gpio_set_value(PIN_REAR_DOWN, 1);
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
	gpio_set_value(PIN_SELECT, cam.rear);
	pins(true);
	msleep(8);
	if (cam.rear) {
		gpio_set_value(PIN_REAR_DOWN, 0);
		gpio_set_value(PIN_REAR_RESET, 1);
	} else {
		gpio_set_value(PIN_DOWN, 0);
		gpio_set_value(PIN_RESET, 1);
	}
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
	if (cam.rear) {
		msleep(5);
		gpio_set_value(PIN_REAR_RESET, 0);
		msleep(2);
		gpio_set_value(PIN_REAR_RESET, 1);
	}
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
	/* How long the lane settles depends on its speed. */
	writel((cam.rear ? 26 : 7) << 24 | 0xf << 16 | 1 << 4 | 1 << 3,
	       cam.csi + C_D0_2);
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
	v_w((cam.line / 16 - 1) << 16 | (cam.lines - 1), V_WM_SIZE);
	v_w((cam.line / 8) << 16 | (cam.lines - 1) << 4 | 2, V_WM_BUFFER);
	v_w(1, V_WM_CFG);
	v_w(0x400, V_CAMIF);
	v_w(0, V_CAMIF + 4);
	v_w(cam.lines << 16 | cam.line, V_CAMIF + 8);
	v_w(cam.line - 1, V_CAMIF + 12);
	v_w(cam.lines - 1, V_CAMIF + 16);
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

/*
 * Palm's settings, but with 8 instead of 10 bits. The receiver takes these only
 * over one lane, with two it never sees a picture. One is fast enough if the
 * lines of the large picture last longer (4600 instead of 3854).
 */
static int rear_start(void)
{
	static const struct word_setting first[] = {
		{ 0x301a, 0x0018 }, { 0x3064, 0x0805 }, { 0x31ae, 0x0201 },
		{ 0x0112, 0x0808 }, { 0x0104, 0x0100 }, { 0x309e, 0x5d00 },
		{ 0x3094, 0x5056 }, { 0x31e0, 0x0081 }, { 0x3088, 0x6fff },
		{ 0x3086, 0x2468 }, { 0x316c, 0xa4f0 }, { 0x0104, 0 },
	}, clocks[] = {
		{ 0x0300, 5 }, { 0x0302, 1 }, { 0x0304, 3 }, { 0x0306, 0x44 },
		{ 0x0308, 8 }, { 0x030a, 1 },
	}, size[] = {
		{ 0x0104, 0x0100 }, { 0x3004, 8 }, { 0x3008, 2597 },
		{ 0x3002, 8 }, { 0x3006, 1949 }, { 0x3040, 0x14c3 },
		{ 0x0404, 0x10 }, { 0x034c, REAR_WIDTH }, { 0x034e, REAR_LINES },
		{ 0x300c, 3430 }, { 0x300a, 1055 }, { 0x3012, 800 },
		{ 0x3014, 1794 }, { 0x3010, 0x15c }, { 0x0104, 0 },
	}, large_clocks[] = {
		{ 0x0300, 5 }, { 0x0302, 1 }, { 0x0304, 3 }, { 0x0306, 0x4a },
		{ 0x0308, 8 }, { 0x030a, 1 },
	}, large_size[] = {
		{ 0x0104, 0x0100 }, { 0x3004, 0 }, { 0x3008, 2607 },
		{ 0x3002, 0 }, { 0x3006, 1959 }, { 0x3040, 0x0041 },
		{ 0x0404, 0x10 }, { 0x034c, LARGE_WIDTH }, { 0x034e, LARGE_LINES },
		{ 0x300c, 4600 }, { 0x300a, 2046 }, { 0x3012, 800 },
		{ 0x3014, 882 }, { 0x3010, 0x9c }, { 0x0104, 0 },
	}, bars[] = {
		{ 0x3044, 0x0144 }, { 0x30ca, 5 }, { 0x30d4, 0x1020 },
		{ 0x31e0, 2 }, { 0x3180, 0x11ff }, { 0x301e, 0 },
		{ 0x3780, 0 }, { 0x3070, 2 },
	}, on[] = {
		{ 0x301a, 0x001e },
	};
	u16 id = 0, kind = 0;
	int rc = word(0x0000, &id, false);

	if (rc || id != 0x2803) {
		pr_err("rib-camera: sensor %04x: %d\n", id, rc);
		return rc ? rc : -ENODEV;
	}
	/* The MT9P015 says the same, only this place tells them apart. */
	rc = word(0x301a, &kind, false);
	kind |= 0x20;
	if (!rc)
		rc = word(0x301a, &kind, true);
	if (!rc)
		rc = word(0x31fa, &kind, false);
	if (rc)
		return rc;
	pr_info("rib-camera: MT9P01%d\n", kind & 0xe00 ? 5 : 3);
	rc = words(first, ARRAY_SIZE(first));
	if (rc)
		return rc;
	msleep(20);
	cam.lens_far = cam.lens_close = 0;
	if (!lens(0x01, 0x34) && !lens(0x07, 0x44) && !lens(0x0a, 0xff) &&
	    !lens(0x16, 0x15)) {
		cam.lens_far = lens_read(0x12);
		cam.lens_close = lens_read(0x14);
	}
	pr_info("rib-camera: lens from %d to %d\n", cam.lens_close, cam.lens_far);
	/* Without it only the sharpness is missing. */
	if (focus(cam.step, 140))
		pr_err("rib-camera: the lens does not move\n");
	csi_start();
	msleep(1);
	rc = words(cam.large ? large_clocks : clocks, ARRAY_SIZE(clocks));
	msleep(1);
	if (!rc)
		rc = words(cam.large ? large_size : size, ARRAY_SIZE(size));
	/* The lens is darker at the edges. */
	if (!rc)
		rc = words(rear_shading, ARRAY_SIZE(rear_shading));
	if (!rc && pattern)
		rc = words(bars, ARRAY_SIZE(bars));
	if (!rc)
		rc = exposure(cam.light, cam.gain);
	if (!rc)
		rc = words(on, ARRAY_SIZE(on));
	return rc;
}

static void stop(void)
{
	u16 off = 0x0018;
	int i;

	if (cam.rear)
		word(0x301a, &off, true);
	vfe_stop();
	for (i = 0; i < 4; i++)
		writel(0, cam.csi + C_D0_2 + i * 4);
	writel(0, cam.csi + C_CLOCK);
	msleep(10);
	free_irq(INT_VFE, &cam);
	free_irq(INT_CSI, &cam);
	for (i = 0; i < buffers(); i++)
		if (i != cam.reading)
			dma_unmap_single(&cam.pdev->dev, cam.dma[i], cam.frame,
					 DMA_FROM_DEVICE);
}

static struct miscdevice rib_camera_rear_dev, rib_camera_large_dev;

static int rib_camera_open(struct inode *inode, struct file *file)
{
	int i, rc;

	mutex_lock(&cam.lock);
	rc = cam.open ? -EBUSY : 0;
	if (rc)
		goto out;
	cam.large = iminor(inode) == rib_camera_large_dev.minor;
	cam.rear = cam.large || iminor(inode) == rib_camera_rear_dev.minor;
	cam.line = cam.large ? LARGE_WIDTH : cam.rear ? REAR_WIDTH : 640 * 2;
	cam.lines = cam.large ? LARGE_LINES : cam.rear ? REAR_LINES : 480;
	cam.frame = cam.line * cam.lines;
	rc = power_on();
	if (rc)
		goto off;
	cam.frames = cam.dropped = cam.errors = cam.csi_errors = 0;
	cam.slot[0] = 0;
	cam.slot[1] = 1;
	cam.free = 1 << 2 | 1 << 3;
	cam.ready = cam.reading = -1;
	if (cam.large)
		cam.slot[1] = 0;
	for (i = 0; i < buffers(); i++)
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
		rc = cam.rear ? rear_start() : sensor_start();
	if (rc) {
		stop();
		goto off;
	}
	cam.open = true;
	goto out;
unmap:
	for (i = 0; i < buffers(); i++)
		dma_unmap_single(&cam.pdev->dev, cam.dma[i], cam.frame,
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

	if (n < cam.frame)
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
	dma_unmap_single(&cam.pdev->dev, cam.dma[b], cam.frame, DMA_FROM_DEVICE);
	rc = copy_to_user(to, cam.mem + b * SPACE, cam.frame) ? -EFAULT : cam.frame;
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

static long rib_camera_ioctl(struct file *file, unsigned cmd, unsigned long arg)
{
	u32 value;
	long rc = -ENOTTY;

	if (!cam.rear)
		return rc;
	if (get_user(value, (u32 __user *)arg))
		return -EFAULT;
	mutex_lock(&cam.lock);
	if (cmd == RIB_CAMERA_EXPOSURE)
		rc = exposure(value & 0xffff, value >> 16);
	else if (cmd == RIB_CAMERA_FOCUS)
		rc = focus(value, 15);
	mutex_unlock(&cam.lock);
	return rc;
}

static const struct file_operations rib_camera_fops = {
	.owner		= THIS_MODULE,
	.open		= rib_camera_open,
	.read		= rib_camera_read,
	.release	= rib_camera_release,
	.unlocked_ioctl	= rib_camera_ioctl,
	.llseek		= no_llseek,
};

static struct miscdevice rib_camera_dev = {
	.minor	= MISC_DYNAMIC_MINOR,
	.name	= "rib-camera",
	.fops	= &rib_camera_fops,
};

static struct miscdevice rib_camera_rear_dev = {
	.minor	= MISC_DYNAMIC_MINOR,
	.name	= "rib-camera-rear",
	.fops	= &rib_camera_fops,
};

static struct miscdevice rib_camera_large_dev = {
	.minor	= MISC_DYNAMIC_MINOR,
	.name	= "rib-camera-large",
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
	cam.mem = phys_to_virt(rib_camera_memory);
	cam.bus = i2c_get_adapter(2);
	cam.vfe = ioremap(0xa6000000, 0x1000);
	cam.csi = ioremap(0xa6100000, 0x400);
	if (!cam.bus || !cam.vfe || !cam.csi) {
		pr_err("rib-camera: not available (%d %d)\n", !!cam.bus,
		       !!cam.vfe);
		return -ENODEV;
	}
	i = misc_register(&rib_camera_dev);
	if (!i)
		i = misc_register(&rib_camera_rear_dev);
	return i ? i : misc_register(&rib_camera_large_dev);
}
late_initcall(rib_camera_init);
