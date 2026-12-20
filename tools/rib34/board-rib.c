/*
 * Palm/HP Pre 3 ("rib") on Linux 3.4, first stage: CPU, modem link, USB.
 *
 * Based on board-semc_mogami.c (same MSM7x30 chip) and Palm's 2.6.32
 * board-rib.c.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/platform_device.h>
#include <linux/regulator/consumer.h>
#include <linux/io.h>
#include <linux/err.h>
#include <linux/bootmem.h>
#include <linux/cy8ctma300.h>
#include <linux/gpio.h>
#include <linux/gpio_keys.h>
#include <linux/i2c.h>
#include <linux/i2c_lm3528_led.h>
#include <linux/input.h>
#include <linux/input/pmic8xxx-keypad.h>
#include <linux/mfd/pmic8058.h>
#include <linux/msm_ssbi.h>
#include <linux/reboot.h>
#include <linux/timer.h>
#include <linux/delay.h>
#include <linux/kobject.h>
#include <mach/rpc_pmapp.h>
#include <linux/mmc/host.h>
#include <asm/mach-types.h>
#include <asm/mach/arch.h>
#include <asm/hardware/vic.h>
#include <asm/mach/mmc.h>
#include <asm/setup.h>
#include <mach/board.h>
#include <mach/gpiomux.h>
#include <mach/memory.h>
#include <mach/msm_iomap.h>
#include <mach/msm_hsusb.h>
#include <mach/msm_memtypes.h>
#include <mach/socinfo.h>
#include "acpuclock.h"
#include "board-msm7x30-regulator.h"
#include "clock.h"
#include "devices.h"
#include "footswitch.h"
#include "pm.h"
#include "pm-boot.h"
#include "spm.h"
#include "timer.h"
#include "rib_keylight.h"

/* Palm puts the memory shared with the modem at the end of the first bank,
 * not at 1 MB like the other MSM7x30 phones. */
#define RIB_SMEM_PHYS	0x0FF00000

unsigned long ebi1_phys_offset = 0x40000000;
EXPORT_SYMBOL(ebi1_phys_offset);

static struct platform_device rib_regulators = {
	.name	= PROCCOMM_REGULATOR_DEV_NAME,
	.id	= -1,
	.dev	= { .platform_data = &msm7x30_proccomm_regulator_data },
};

static struct regulator *usb_3p3;

static int rib_usb_ldo_init(int init)
{
	if (!init) {
		regulator_put(usb_3p3);
		return 0;
	}
	usb_3p3 = regulator_get(NULL, "usb");
	if (IS_ERR(usb_3p3))
		return PTR_ERR(usb_3p3);
	return regulator_set_voltage(usb_3p3, 3400000, 3400000);
}

static int rib_usb_ldo_enable(int enable)
{
	static int on;

	if (on == enable)
		return 0;
	on = enable;
	return enable ? regulator_enable(usb_3p3) : regulator_disable(usb_3p3);
}

static int rib_usb_ldo_voltage(int mv)
{
	return regulator_set_voltage(usb_3p3, mv * 1000, mv * 1000);
}

/* The USB controller itself notices the cable; no power chip needed yet. */
static struct msm_otg_platform_data rib_otg = {
	.pemp_level		= PRE_EMPHASIS_WITH_20_PERCENT,
	.cdr_autoreset		= CDR_AUTO_RESET_DISABLE,
	.drv_ampl		= HS_DRV_AMPLITUDE_DEFAULT,
	.se1_gating		= SE1_GATING_DISABLE,
	.ldo_init		= rib_usb_ldo_init,
	.ldo_enable		= rib_usb_ldo_enable,
	.ldo_set_voltage	= rib_usb_ldo_voltage,
	.swfi_latency		= 443,
};

static struct msm_hsusb_gadget_platform_data rib_gadget = {
	.is_phy_status_timer_on = 1,
};

/* Palm's values. In sleep the modem switches the CPU off. While Android runs,
 * the CPU only waits; idle_enabled in /sys/module/pm2/modes allows more. */
static struct msm_pm_platform_data rib_pm[MSM_PM_SLEEP_MODE_NR] = {
	[MSM_PM_MODE(0, MSM_PM_SLEEP_MODE_POWER_COLLAPSE)] = {
		.idle_supported = 1,
		.suspend_supported = 1,
		.suspend_enabled = 1,
		.latency = 8594,
		.residency = 23740,
	},
	[MSM_PM_MODE(0, MSM_PM_SLEEP_MODE_POWER_COLLAPSE_NO_XO_SHUTDOWN)] = {
		.idle_supported = 1,
		.suspend_supported = 1,
		.suspend_enabled = 1,
		.latency = 4594,
		.residency = 23740,
	},
	[MSM_PM_MODE(0, MSM_PM_SLEEP_MODE_WAIT_FOR_INTERRUPT)] = {
		.idle_supported = 1,
		.suspend_supported = 1,
		.idle_enabled = 1,
		.suspend_enabled = 1,
		.latency = 2,
		.residency = 0,
	},
};

/* After sleep the CPU starts at address 0. The Xperia phones find the start of
 * the kernel there, here it lies 2 MiB higher. */
static struct msm_pm_boot_platform_data rib_pm_boot __initdata = {
	.mode	= MSM_PM_BOOT_CONFIG_RESET_VECTOR_PHYS,
	.p_addr	= 0,
};

static struct msm_spm_platform_data rib_spm __initdata = {
	.reg_base_addr = MSM_SAW0_BASE,
	.reg_init_values[MSM_SPM_REG_SAW_CFG] = 0x05,
	.reg_init_values[MSM_SPM_REG_SAW_SPM_CTL] = 0x18,
	.reg_init_values[MSM_SPM_REG_SAW_SPM_SLP_TMR_DLY] = 0x00006666,
	.reg_init_values[MSM_SPM_REG_SAW_SPM_WAKE_TMR_DLY] = 0xFF000666,
	.reg_init_values[MSM_SPM_REG_SAW_SLP_CLK_EN] = 0x01,
	.reg_init_values[MSM_SPM_REG_SAW_SLP_HSFS_PRECLMP_EN] = 0x03,
	.reg_init_values[MSM_SPM_REG_SAW_SLP_HSFS_POSTCLMP_EN] = 0x00,
	.reg_init_values[MSM_SPM_REG_SAW_SLP_CLMP_EN] = 0x01,
	.reg_init_values[MSM_SPM_REG_SAW_SLP_RST_EN] = 0x00,
	.reg_init_values[MSM_SPM_REG_SAW_SPM_MPM_CFG] = 0x00,
	.awake_vlevel = 0xF2,
	.retention_vlevel = 0xE0,
	.collapse_vlevel = 0x72,
	.retention_mid_vlevel = 0xE0,
	.collapse_mid_vlevel = 0xE0,
	.vctl_timeout_us = 50,
};

static void rib_pins(const unsigned *pins, int count)
{
	int i;

	for (i = 0; i < count; i++)
		if (gpio_tlmm_config(pins[i], GPIO_CFG_ENABLE))
			pr_err("rib: pin setting %x failed\n", pins[i]);
}

#define MMC_PIN(n, pull, ma) \
	GPIO_CFG(n, 1, GPIO_CFG_OUTPUT, GPIO_CFG_##pull, GPIO_CFG_##ma##MA)

/* Internal storage: 8 data lines, always powered. Pins stay active. */
static const unsigned rib_mmc_pins[] = {
	GPIO_CFG(132, 0, GPIO_CFG_INPUT, GPIO_CFG_PULL_DOWN, GPIO_CFG_2MA),
	MMC_PIN(64, NO_PULL, 16), MMC_PIN(65, NO_PULL, 8),
	MMC_PIN(69, PULL_UP, 8), MMC_PIN(68, NO_PULL, 8),
	MMC_PIN(67, NO_PULL, 8), MMC_PIN(66, NO_PULL, 8),
	MMC_PIN(115, NO_PULL, 8), MMC_PIN(114, NO_PULL, 8),
	MMC_PIN(113, NO_PULL, 8), MMC_PIN(112, PULL_UP, 8),
};

static u32 rib_mmc_power(struct device *dev, unsigned int vdd)
{
	return 0;
}

static struct mmc_platform_data rib_mmc = {
	.ocr_mask	= MMC_VDD_165_195,
	.translate_vdd	= rib_mmc_power,
	.mmc_bus_width	= MMC_CAP_8_BIT_DATA,
	.msmsdcc_fmin	= 144000,
	.msmsdcc_fmid	= 24576000,
	.msmsdcc_fmax	= 49152000,
	.nonremovable	= 1,
};

/* Wi-Fi chip AR6003 on the third card slot. It has no supply before Android
 * asks for it through /sys/kernel/rib_wifi, its driver needs /system. */
#define WIFI_RESET	162
#define WIFI_EN		164
#define WIFI_PIN(pin, pull, ma) \
	GPIO_CFG(pin, 1, GPIO_CFG_INPUT, GPIO_CFG_##pull, GPIO_CFG_##ma##MA)

static const unsigned rib_wifi_pins[] = {
	GPIO_CFG(WIFI_RESET, 0, GPIO_CFG_OUTPUT, GPIO_CFG_PULL_UP, GPIO_CFG_4MA),
	GPIO_CFG(WIFI_EN, 0, GPIO_CFG_OUTPUT, GPIO_CFG_NO_PULL, GPIO_CFG_2MA),
	GPIO_CFG(142, 0, GPIO_CFG_INPUT, GPIO_CFG_PULL_UP, GPIO_CFG_4MA),
	WIFI_PIN(110, NO_PULL, 16), WIFI_PIN(111, NO_PULL, 8),
	WIFI_PIN(116, NO_PULL, 8), WIFI_PIN(117, NO_PULL, 8),
	WIFI_PIN(118, NO_PULL, 8), WIFI_PIN(119, NO_PULL, 8),
};

static void (*rib_wifi_changed)(int present, void *host);
static void *rib_wifi_host;
static int rib_wifi_on;

static int rib_wifi_register(void (*callback)(int, void *), void *host)
{
	rib_wifi_changed = callback;
	rib_wifi_host = host;
	return 0;
}

static struct mmc_platform_data rib_wifi_slot = {
	.ocr_mask	= MMC_VDD_20_21,
	.translate_vdd	= rib_mmc_power,
	.mmc_bus_width	= MMC_CAP_4_BIT_DATA,
	.msmsdcc_fmin	= 144000,
	.msmsdcc_fmid	= 24576000,
	.msmsdcc_fmax	= 49152000,
	.register_status_notify = rib_wifi_register,
};

static ssize_t rib_wifi_show(struct kobject *k, struct kobj_attribute *a,
			     char *buf)
{
	return sprintf(buf, "%d\n", rib_wifi_on);
}

static ssize_t rib_wifi_store(struct kobject *k, struct kobj_attribute *a,
			      const char *buf, size_t size)
{
	int on = buf[0] == '1';

	if (on != rib_wifi_on) {
		/* The shared supply must not enter its saving mode meanwhile. */
		int rc = pmapp_smps_mode_vote("WIFI", PMAPP_VREG_S4, on ?
					PMAPP_SMPS_MODE_VOTE_PWM :
					PMAPP_SMPS_MODE_VOTE_DONTCARE);
		if (rc)
			return rc < 0 ? rc : -EIO;
		rib_pins(rib_wifi_pins, ARRAY_SIZE(rib_wifi_pins));
		gpio_set_value(WIFI_RESET, on);
		gpio_set_value(WIFI_EN, on);
		rib_wifi_on = on;
		msleep(250);
		if (rib_wifi_changed)
			rib_wifi_changed(on, rib_wifi_host);
	}
	return size;
}

static struct kobj_attribute rib_wifi_attr =
	__ATTR(rib_wifi, 0600, rib_wifi_show, rib_wifi_store);

/* Picture memory: three pictures of 480x800 in 32 bit, rounded up. */
#define RIB_FB_SIZE	0x480000

static struct resource rib_fb_resources[] = {
	{ .flags = IORESOURCE_DMA },
};

static int rib_fb_detect(const char *name)
{
	return -ENODEV;
}

static struct msm_fb_platform_data rib_fb_data = {
	.detect_client	= rib_fb_detect,
	.mddi_prescan	= 1,
};

static struct platform_device rib_fb = {
	.name		= "msm_fb",
	.id		= 0,
	.num_resources	= ARRAY_SIZE(rib_fb_resources),
	.resource	= rib_fb_resources,
	.dev		= { .platform_data = &rib_fb_data },
};

static struct msm_panel_common_pdata rib_mdp = {
	.hw_revision_addr = 0xac001270,
	.gpio		= 24,	/* sync signal of the display */
	.mdp_max_clk	= 192000000,
	.mdp_rev	= MDP_REV_40,
	.mem_hid	= MEMTYPE_EBI0,
};

static struct mddi_platform_data rib_mddi;

/* Second I2C bus: backlight and keyboard light. */
static void rib_qup_pins(int bus, int hw)
{
	static const unsigned pins[2][2] = {
		{ GPIO_CFG(16, 0, GPIO_CFG_OUTPUT, GPIO_CFG_NO_PULL, GPIO_CFG_16MA),
		  GPIO_CFG(17, 0, GPIO_CFG_OUTPUT, GPIO_CFG_NO_PULL, GPIO_CFG_16MA) },
		{ GPIO_CFG(16, 2, GPIO_CFG_INPUT, GPIO_CFG_NO_PULL, GPIO_CFG_16MA),
		  GPIO_CFG(17, 2, GPIO_CFG_INPUT, GPIO_CFG_NO_PULL, GPIO_CFG_16MA) },
	};

	if (bus == 4)
		rib_pins(pins[!!hw], 2);
}

static struct msm_i2c_platform_data rib_qup = {
	.clk_freq		= 400000,
	.msm_i2c_config_gpio	= rib_qup_pins,
};

static struct lm3528_platform_data rib_backlight = {
	.cdev			= { .name = "lcd" },
	.default_brightness	= 40,
	.boost_wait_time	= 2,
	.dev_name		= "lm3528",
};

static struct i2c_board_info rib_qup_devices[] __initdata = {
	{
		I2C_BOARD_INFO(LM3528_I2C_DEVICE, LM3528_I2C_ADDR),
		.platform_data = &rib_backlight,
	},
	{
		I2C_BOARD_INFO("rib-keylight", 0x33),
	},
};

/* Power chip. So far only its inputs for the keyboard are used. */
#define PM8058_INT_GPIO	27
#define PM8058_GPIO(n)	(NR_GPIO_IRQS + (n))

/* Same codes as Palm's kernel, so that one system works with both. */
#define RIB_SW_RINGER		0x05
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

static struct pm8xxx_keypad_platform_data rib_keypad = {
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

static struct pm8xxx_irq_platform_data rib_pm8058_irq = {
	.irq_base		= PMIC8058_IRQ_BASE,
	.devirq			= MSM_GPIO_TO_INT(PM8058_INT_GPIO),
	.irq_trigger_flag	= IRQF_TRIGGER_LOW,
};

static struct pm8xxx_gpio_platform_data rib_pm8058_gpio = {
	.gpio_base = PM8058_GPIO(0),
};

static struct pm8xxx_mpp_platform_data rib_pm8058_mpp = {
	.mpp_base = PM8058_GPIO(PM8058_GPIOS),
};

static struct pm8058_platform_data rib_pm8058 = {
	.irq_pdata	= &rib_pm8058_irq,
	.gpio_pdata	= &rib_pm8058_gpio,
	.mpp_pdata	= &rib_pm8058_mpp,
	.keypad_pdata	= &rib_keypad,
};

static struct msm_ssbi_platform_data rib_ssbi = {
	.rsl_id		 = "D:PMIC_SSBI",
	.controller_type = MSM_SBI_CTRL_SSBI2,
	.slave		 = { .name = "pm8058-core", .platform_data = &rib_pm8058 },
};

#define RIB_BUTTON(n, t, c, d, ms) { .gpio = n, .type = t, .code = c, \
	.desc = d, .debounce_interval = ms, .active_low = 1, .wakeup = 1 }

static struct gpio_keys_button rib_buttons[] = {
	RIB_BUTTON(43, EV_KEY, KEY_VOLUMEUP, "volume up", 10),
	RIB_BUTTON(37, EV_KEY, KEY_VOLUMEDOWN, "volume down", 10),
	RIB_BUTTON(180, EV_SW, RIB_SW_RINGER, "ring silence", 100),
	RIB_BUTTON(40, EV_KEY, KEY_END, "power", 10),
	RIB_BUTTON(20, EV_KEY, RIB_KEY_SLIDER_OPEN, "slider open", 10),
	RIB_BUTTON(44, EV_KEY, RIB_KEY_SLIDER_CLOSE, "slider close", 10),
};

static struct gpio_keys_platform_data rib_gpio_keys = {
	.buttons	= rib_buttons,
	.nbuttons	= ARRAY_SIZE(rib_buttons),
};

static struct platform_device rib_gpio_keys_device = {
	.name	= "gpio-keys",
	.id	= -1,
	.dev	= { .platform_data = &rib_gpio_keys },
};

static const unsigned rib_key_pins[] = {
	GPIO_CFG(PM8058_INT_GPIO, 1, GPIO_CFG_INPUT, GPIO_CFG_NO_PULL, GPIO_CFG_2MA),
	GPIO_CFG(43, 0, GPIO_CFG_INPUT, GPIO_CFG_PULL_UP, GPIO_CFG_4MA),
	GPIO_CFG(37, 0, GPIO_CFG_INPUT, GPIO_CFG_PULL_UP, GPIO_CFG_4MA),
	GPIO_CFG(180, 0, GPIO_CFG_INPUT, GPIO_CFG_PULL_UP, GPIO_CFG_2MA),
	GPIO_CFG(40, 0, GPIO_CFG_INPUT, GPIO_CFG_PULL_UP, GPIO_CFG_2MA),
	GPIO_CFG(20, 0, GPIO_CFG_INPUT, GPIO_CFG_PULL_UP, GPIO_CFG_2MA),
	GPIO_CFG(44, 0, GPIO_CFG_INPUT, GPIO_CFG_PULL_UP, GPIO_CFG_2MA),
	GPIO_CFG(124, 0, GPIO_CFG_OUTPUT, GPIO_CFG_PULL_UP, GPIO_CFG_4MA), /* keyboard light on */
};

/* Touch screen: the chip sends over a serial line, see ctp_uart.c. */
#define CTP_SHDN	30
#define CTP_SCLK	45
#define CTP_WAKE	48	/* also the data line for programming */
#define CTP_RX		85
#define CTP_RESET	128

#define CTP_WAKE_PIN \
	GPIO_CFG(CTP_WAKE, 0, GPIO_CFG_OUTPUT, GPIO_CFG_NO_PULL, GPIO_CFG_4MA)

static const unsigned rib_touch_pins[] = {
	GPIO_CFG(CTP_RESET, 0, GPIO_CFG_OUTPUT, GPIO_CFG_NO_PULL, GPIO_CFG_4MA),
	GPIO_CFG(CTP_SHDN, 0, GPIO_CFG_OUTPUT, GPIO_CFG_NO_PULL, GPIO_CFG_4MA),
	GPIO_CFG(CTP_SCLK, 0, GPIO_CFG_OUTPUT, GPIO_CFG_NO_PULL, GPIO_CFG_4MA),
	GPIO_CFG(CTP_RX, 3, GPIO_CFG_INPUT, GPIO_CFG_PULL_UP, GPIO_CFG_4MA),
	CTP_WAKE_PIN,
};

static int rib_touch_sclk(int request)
{
	if (request)
		return gpio_request(CTP_SCLK, "CY8CTMA300_SCLK");
	gpio_free(CTP_SCLK);
	return 0;
}

static int rib_touch_sdata(int request)
{
	static const unsigned pins[] = {
		CTP_WAKE_PIN,
		GPIO_CFG(CTP_WAKE, 0, GPIO_CFG_OUTPUT, GPIO_CFG_PULL_DOWN, GPIO_CFG_4MA),
	};

	rib_pins(&pins[!!request], 1);
	return 0;
}

static void rib_touch_reset(int assert)
{
	gpio_direction_output(CTP_RESET, !assert);
}

/* The chip gets its supply from the backlight chip. */
static void rib_touch_supply(int on)
{
	if ((on ? lm3528_boost_request(1) : lm3528_boost_release()) < 0)
		pr_err("rib: touch supply failed\n");
	gpio_direction_output(CTP_SHDN, on);
}

static struct cy8ctma300_platform_data rib_touch_data = {
	.prec_len		= 64,
	.nr_srecs		= 2,
	.block_len		= 128,
	.nr_blocks		= 256,
	.sclk_request		= rib_touch_sclk,
	.sdata_request		= rib_touch_sdata,
	.vcpin_enable		= rib_touch_supply,
	.xres_assert		= rib_touch_reset,
	.sclk			= CTP_SCLK,
	.sdata			= CTP_WAKE,
	.xres_us		= 263,
	.reset_ns		= 500,
	.ssclk_ns		= 40,
	.hsclk_ns		= 40,
	.dsclk_ns		= 70,
	.wait_and_poll_ms	= 200,
};

static struct platform_device rib_touch = {
	.name	= CY8CTMA300_DEVICE,
	.id	= -1,
	.dev	= { .platform_data = &rib_touch_data },
};

static struct platform_device *rib_devices[] __initdata = {
	&rib_regulators,
	&msm_device_smd,
	&msm_device_dmov,
	&msm_device_otg,
	&msm_device_gadget_peripheral,
	FS_PCOM(FS_MDP, "vdd", "mdp.0"),
	&rib_fb,
	FS_PCOM(FS_GFX3D, "vdd", "kgsl-3d0.0"),
	&msm_kgsl_3d0,
	&qup_device_i2c,
	&msm_device_ssbi_pmic1,
	&rib_gpio_keys_device,
	&msm_device_uart_dm2,
	&rib_touch,
};

/* Test image only: if a driver blocks the start, init never gets to restart
 * the phone. This timer does it after its 90 seconds have long passed. */
static void rib_test_over(unsigned long unused)
{
	emergency_restart();
}
static DEFINE_TIMER(rib_test_timer, rib_test_over, 0, 0);

/* "alive" in rib_test.c: a running Android asks for more time. */
void rib_test_alive(unsigned seconds)
{
	if (seconds)
		mod_timer(&rib_test_timer, jiffies + seconds * HZ);
	else
		del_timer(&rib_test_timer);
}

void __init rib_sound_init(void);
void __init rib_power_init(void);

static void __init rib_init(void)
{
	mod_timer(&rib_test_timer, jiffies + 130 * HZ);
	msm_clock_init(&msm7x30_clock_init_data);
	msm_spm_init(&rib_spm, 1);
	platform_device_register(&msm7x30_device_acpuclk);
	msm_device_otg.dev.platform_data = &rib_otg;
	msm_device_gadget_peripheral.dev.platform_data = &rib_gadget;
	msm_pm_set_platform_data(rib_pm, ARRAY_SIZE(rib_pm));
	if (msm_pm_boot_init(&rib_pm_boot))
		pr_err("rib: no way back from sleep\n");
	msm_pm_register_irqs();
	qup_device_i2c.dev.platform_data = &rib_qup;
	i2c_register_board_info(4, rib_qup_devices,
				ARRAY_SIZE(rib_qup_devices));
	rib_pins(rib_key_pins, ARRAY_SIZE(rib_key_pins));
	rib_pins(rib_touch_pins, ARRAY_SIZE(rib_touch_pins));
	if (gpio_request(CTP_RESET, "CTP_RESET") ||
	    gpio_request(CTP_SHDN, "CTP_SHDN"))
		pr_err("rib: touch pins are taken\n");
	msm_device_ssbi_pmic1.dev.platform_data = &rib_ssbi;
	platform_add_devices(rib_devices, ARRAY_SIZE(rib_devices));
	rib_pins(rib_mmc_pins, ARRAY_SIZE(rib_mmc_pins));
	msm_add_sdcc(2, &rib_mmc);
	if (gpio_request(WIFI_RESET, "WIFI_RESET") ||
	    gpio_request(WIFI_EN, "WIFI_EN") ||
	    sysfs_create_file(kernel_kobj, &rib_wifi_attr.attr))
		pr_err("rib: no Wi-Fi control\n");
	msm_add_sdcc(3, &rib_wifi_slot);
	rib_sound_init();
	rib_power_init();
	msm_fb_register_device("mdp", &rib_mdp);
	msm_fb_register_device("pmdh", &rib_mddi);
}

static struct memtype_reserve rib_reserve_table[] __initdata = {
	[MEMTYPE_SMI] = { },
	[MEMTYPE_EBI0] = { .flags = MEMTYPE_FLAGS_1M_ALIGN },
	[MEMTYPE_EBI1] = { .flags = MEMTYPE_FLAGS_1M_ALIGN },
};

static void __init rib_reserve_sizes(void)
{
	/* Needed for the CPU state that survives switching the CPU off. */
	rib_reserve_table[MEMTYPE_EBI0].size = SZ_1M;
}

static int rib_paddr_to_memtype(unsigned int paddr)
{
	return paddr < ebi1_phys_offset ? MEMTYPE_EBI0 : MEMTYPE_EBI1;
}

static struct reserve_info rib_reserve_info __initdata = {
	.memtype_reserve_table = rib_reserve_table,
	.calculate_reserve_sizes = rib_reserve_sizes,
	.paddr_to_memtype = rib_paddr_to_memtype,
};

void rib_camera_reserve(void);

static void __init rib_reserve(void)
{
	reserve_info = &rib_reserve_info;
	msm_reserve();
	rib_camera_reserve();
}

static void __init rib_map_io(void)
{
	msm_shared_ram_phys = RIB_SMEM_PHYS;
	msm_map_msm7x30_io();
	if (socinfo_init() < 0)
		printk(KERN_ERR "%s: socinfo_init() failed\n", __func__);
}

/* The first moment at which memory can be allocated, map_io is too early. */
static void __init rib_init_early(void)
{
	void *fb = alloc_bootmem_align(RIB_FB_SIZE, PAGE_SIZE);

	rib_fb_resources[0].start = __pa(fb);
	rib_fb_resources[0].end = __pa(fb) + RIB_FB_SIZE - 1;
}

static void __init rib_init_irq(void)
{
	msm_init_irq();
}

/* Trust the boot loader's memory list, but keep the kernel out of the area
 * below its own start and out of the memory shared with the modem. */
static void __init rib_fixup(struct tag *t, char **cmdline, struct meminfo *mi)
{
	for (; t->hdr.size; t = tag_next(t)) {
		u32 end;

		if (t->hdr.tag != ATAG_MEM)
			continue;
		end = t->u.mem.start + t->u.mem.size;
		if (t->u.mem.start < PHYS_OFFSET && end > PHYS_OFFSET)
			t->u.mem.start = PHYS_OFFSET;
		if (t->u.mem.start < RIB_SMEM_PHYS && end > RIB_SMEM_PHYS)
			end = RIB_SMEM_PHYS;
		t->u.mem.size = end - t->u.mem.start;
	}
}

MACHINE_START(RIB, "Rib")
	.atag_offset = 0x100,
	.fixup = rib_fixup,
	.map_io = rib_map_io,
	.reserve = rib_reserve,
	.init_early = rib_init_early,
	.init_irq = rib_init_irq,
	.init_machine = rib_init,
	.timer = &msm_timer,
	.handle_irq = vic_handle_irq,
MACHINE_END

/* The USB driver reports host mode events; this phone is only a device. */
#if __has_include(<linux/usb/host_ext_event.h>)
#include <linux/usb/host_ext_event.h>
#endif
#if defined(__HOST_EXT_EVENT_H__) && !defined(CONFIG_USB_HOST_EXTRA_NOTIFICATION)
int host_send_uevent(enum usb_host_ext_event event)
{
	return 0;
}
#endif
