/*
 * Keys on pins and the second I2C bus of the Palm Pre 3 ("rib").
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#include <linux/i2c.h>
#include <linux/init.h>
#include <linux/input.h>
#include <linux/types.h>
#include <linux/gpio_keys.h>
#include <linux/platform_data/i2c-msm.h>
#include <linux/platform_device.h>
#include <mach/irqs.h>
#include "devices.h"
#include "rib.h"

/* Same codes as Palm's kernel. */
#define RIB_SW_RINGER		0x05
#define RIB_KEY_SLIDER_OPEN	247
#define RIB_KEY_SLIDER_CLOSE	248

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

static const unsigned int rib_key_pins[] __initconst = {
	RIB_PIN(43, 0, INPUT, PULL_UP, 4),
	RIB_PIN(37, 0, INPUT, PULL_UP, 4),
	RIB_PIN(180, 0, INPUT, PULL_UP, 2),
	RIB_PIN(40, 0, INPUT, PULL_UP, 2),
	RIB_PIN(20, 0, INPUT, PULL_UP, 2),
	RIB_PIN(44, 0, INPUT, PULL_UP, 2),
};

/* Pins of the bus when it sleeps and when it is in use. */
static void rib_i2c_pins(int bus, int in_use)
{
	static const unsigned int pins[2][2] = {
		{ RIB_PIN(16, 0, OUTPUT, NO_PULL, 16),
		  RIB_PIN(17, 0, OUTPUT, NO_PULL, 16) },
		{ RIB_PIN(16, 2, INPUT, NO_PULL, 16),
		  RIB_PIN(17, 2, INPUT, NO_PULL, 16) },
	};

	rib_pins(pins[!!in_use], 2);
}

static struct msm_i2c_platform_data rib_i2c = {
	.clk_freq		= 400000,
	.src_clk_rate		= 19200000,
	.msm_i2c_config_gpio	= rib_i2c_pins,
};

static struct resource rib_i2c_resources[] = {
	DEFINE_RES_MEM_NAMED(0xA8301000, SZ_4K, "qup_phys_addr"),
	DEFINE_RES_MEM_NAMED(0xA8300000, 4, "gsbi_qup_i2c_addr"),
	DEFINE_RES_IRQ_NAMED(INT_PWB_QUP_IN, "qup_in_intr"),
	DEFINE_RES_IRQ_NAMED(INT_PWB_QUP_OUT, "qup_out_intr"),
	DEFINE_RES_IRQ_NAMED(INT_PWB_QUP_ERR, "qup_err_intr"),
};

static struct platform_device rib_i2c_device = {
	.name		= "qup_i2c",
	.id		= 4,
	.resource	= rib_i2c_resources,
	.num_resources	= ARRAY_SIZE(rib_i2c_resources),
	.dev		= { .platform_data = &rib_i2c },
};

static struct i2c_board_info rib_keylight[] __initdata = {
	{ I2C_BOARD_INFO("rib-keylight", 0x33) },
};

static struct platform_device *rib_io_devices[] __initdata = {
	&rib_gpio_keys_device,
	&rib_i2c_device,
};

static int __init rib_io_init(void)
{
	rib_pins(rib_key_pins, ARRAY_SIZE(rib_key_pins));
	i2c_register_board_info(4, rib_keylight, ARRAY_SIZE(rib_keylight));
	return platform_add_devices(rib_io_devices, ARRAY_SIZE(rib_io_devices));
}
subsys_initcall(rib_io_init);
