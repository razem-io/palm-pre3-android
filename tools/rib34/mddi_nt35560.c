/*
 * Display of the Palm/HP Pre 3: 480x800, NT35560 controller on MDDI.
 *
 * Based on Palm's drivers/video/msm/mddi_nt35560.c (2.6.32),
 * Copyright (C) 2008 Palm, Inc.
 * Author: Jacky Cheung <jacky.cheung@palm.com>
 *
 * This software is licensed under the terms of the GNU General Public
 * License version 2, as published by the Free Software Foundation, and
 * may be copied, distributed, and modified under those terms.
 */
#include <linux/delay.h>
#include <linux/gpio.h>
#include "msm_fb.h"
#include "mddihost.h"
#include "mddihosti.h"

#define LCD_RESET	125
#define RESET_ON	GPIO_CFG(LCD_RESET, 0, GPIO_CFG_OUTPUT, \
				GPIO_CFG_PULL_UP, GPIO_CFG_4MA)
#define RESET_SLEEP	GPIO_CFG(LCD_RESET, 0, GPIO_CFG_INPUT, \
				GPIO_CFG_PULL_UP, GPIO_CFG_2MA)

static void reg(u32 addr, u32 val)
{
	mddi_queue_register_write(addr, val, FALSE, 0);
}

static int nt35560_on(struct platform_device *pdev)
{
	static bool running;
	u32 id = 0;

	/* The boot loader has already switched the display on. Like Palm's
	 * kernel, leave it running the first time. */
	if (!running) {
		mddi_host_type host_idx = MDDI_HOST_PRIM; /* for the macros */
		int ret;

		running = true;
		gpio_direction_output(LCD_RESET, 1);
		reg(0x4400, 0x02);
		reg(0x4401, 0xBC);
		reg(0x3500, 0);
		ret = mddi_host_register_read(0x1F80, &id, 1, MDDI_HOST_PRIM);
		pr_info("nt35560: id 0x%x (%d) core %x stat %x int %x pad %x\n",
			id, ret, mddi_host_reg_in(CORE_VER),
			mddi_host_reg_in(STAT), mddi_host_reg_in(INT),
			mddi_host_reg_in(PAD_CTL));
		return ret;
	}

	gpio_tlmm_config(RESET_ON, GPIO_CFG_ENABLE);
	gpio_direction_output(LCD_RESET, 0);
	msleep(20);
	gpio_set_value(LCD_RESET, 1);
	msleep(20);

	reg(0x1100, 0);		/* leave sleep */
	msleep(100);		/* Palm: 10 ms is specified, 100 ms is needed */
	reg(0x2900, 0);		/* display on */
	reg(0x4400, 0x02);	/* sync signal at line 700 */
	reg(0x4401, 0xBC);
	reg(0x3500, 0);
	return 0;
}

static int nt35560_off(struct platform_device *pdev)
{
	gpio_set_value(LCD_RESET, 0);
	reg(0x3400, 0);		/* sync signal off */
	reg(0x2800, 0);		/* display off */
	reg(0x1000, 0);		/* sleep */
	reg(0x4F00, 1);		/* deep sleep */
	gpio_tlmm_config(RESET_SLEEP, GPIO_CFG_ENABLE);
	return 0;
}

static int __devinit nt35560_probe(struct platform_device *pdev)
{
	int ret = gpio_request(LCD_RESET, "lcd_reset");

	if (ret)
		return ret;
	return msm_fb_add_device(pdev) ? 0 : -ENODEV;
}

static struct platform_driver nt35560_driver = {
	.probe	= nt35560_probe,
	.driver	= { .name = "mddi_nt35560" },
};

static struct msm_fb_panel_data nt35560_panel = {
	.on	= nt35560_on,
	.off	= nt35560_off,
	.panel_info = {
		.xres		= 480,
		.yres		= 800,
		.width		= 47,	/* mm, 3.58 inch */
		.height		= 78,
		.type		= MDDI_PANEL,
		.pdest		= DISPLAY_1,
		.bpp		= 24,
		.fb_num		= 3,
		.clk_rate	= 368640000,
		.clk_min	= 368640000,
		.clk_max	= 368640000,
		.bl_max		= 7,
		.bl_min		= 1,
		.mddi.vdopkt	= MDDI_DEFAULT_PRIM_PIX_ATTR,
		.lcd = {
			.vsync_enable	= TRUE,
			.hw_vsync_mode	= TRUE,
			.refx100	= 6000,
			.v_back_porch	= 8,
			.v_front_porch	= 8,
			.vsync_notifier_period = HZ,
			.rev		= 2,
		},
	},
};

static struct platform_device nt35560_device = {
	.name	= "mddi_nt35560",
	.id	= 1,
	.dev	= { .platform_data = &nt35560_panel },
};

static int __init nt35560_init(void)
{
	int ret = platform_driver_register(&nt35560_driver);

	return ret ? ret : platform_device_register(&nt35560_device);
}
module_init(nt35560_init);
