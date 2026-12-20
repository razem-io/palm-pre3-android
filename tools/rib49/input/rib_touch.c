/*
 * Touch screen of the Palm Pre 3 ("rib"): pins, supply and serial line.
 * ctp_uart.c receives the data, cy8ctma300_rib.c switches the chip.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#include <linux/clk-provider.h>
#include <linux/clkdev.h>
#include <linux/cy8ctma300.h>
#include <linux/i2c_lm3528_led.h>
#include "rib.h"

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

static struct resource rib_touch_line_resources[] = {
	DEFINE_RES_MEM(0xA3200000, SZ_4K),
	DEFINE_RES_IRQ(INT_UART2DM_IRQ),
};

static struct platform_device rib_touch_line = {
	.name		= "msm_serial_hs",
	.id		= 1,
	.resource	= rib_touch_line_resources,
	.num_resources	= ARRAY_SIZE(rib_touch_line_resources),
};

static struct platform_device *rib_touch_devices[] __initdata = {
	&rib_touch_line, &rib_touch,
};

void rib_watchdog_alive(unsigned int seconds);

/* "alive" in rib_test.c: when the phone restarts by itself. */
void rib_test_alive(unsigned int seconds)
{
	rib_watchdog_alive(seconds);
}

static int __init rib_touch_init(void)
{
	struct clk *bus;

	/* The modem does not switch this one, the processor does it itself. */
	bus = clk_register_gate(NULL, "uart2dm_p_clk", NULL, 0,
				MSM_CLK_CTL_SH2_BASE + 0x3BC, 26, 0, NULL);
	if (IS_ERR(bus))
		return PTR_ERR(bus);
	clk_register_clkdev(bus, "iface_clk", "msm_serial_hs.1");
	rib_pins(rib_touch_pins, ARRAY_SIZE(rib_touch_pins));
	if (gpio_request(CTP_RESET, "CTP_RESET") ||
	    gpio_request(CTP_SHDN, "CTP_SHDN"))
		pr_err("rib: touch pins are taken\n");
	return platform_add_devices(rib_touch_devices,
				    ARRAY_SIZE(rib_touch_devices));
}
subsys_initcall(rib_touch_init);
