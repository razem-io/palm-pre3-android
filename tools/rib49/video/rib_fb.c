/*
 * Display devices of the Palm Pre 3 ("rib").
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#include <linux/i2c.h>
#include <linux/i2c_lm3528_led.h>
#include <linux/platform_device.h>
#include "msm_fb.h"
#include "rib_video.h"
#include "clock-pcom.h"
#include "proc_comm.h"

/* Taken from the kernel's memory in the board file. */
extern phys_addr_t rib_fb_start;
#define RIB_FB_SIZE	0x480000

static struct resource rib_fb_resource = { .flags = IORESOURCE_DMA };

static int rib_fb_detect(const char *name)
{
	return -EPERM;
}

static struct msm_fb_platform_data rib_fb_data = {
	.detect_client	= rib_fb_detect,
	.mddi_prescan	= 1,
};

static struct platform_device rib_fb = {
	.name		= "msm_fb",
	.num_resources	= 1,
	.resource	= &rib_fb_resource,
	.dev		= { .platform_data = &rib_fb_data },
};

static struct msm_panel_common_pdata rib_mdp_data = {
	.hw_revision_addr = 0xac001270,
	.gpio		= 24,	/* sync signal of the display */
	.mdp_max_clk	= 192000000,
	.mdp_rev	= MDP_REV_40,
	.mem_hid	= MEMTYPE_EBI0,
};

static struct resource rib_mdp_resources[] = {
	DEFINE_RES_MEM_NAMED(0xA3F00000, 0x000F0000, "mdp"),
	DEFINE_RES_IRQ(INT_MDP),
};

static struct platform_device rib_mdp = {
	.name		= "mdp",
	.num_resources	= ARRAY_SIZE(rib_mdp_resources),
	.resource	= rib_mdp_resources,
	.dev		= {
		.platform_data = &rib_mdp_data,
		.coherent_dma_mask = DMA_BIT_MASK(32),
	},
};

static struct mddi_platform_data rib_mddi_data;

static struct resource rib_mddi_resources[] = {
	DEFINE_RES_MEM_NAMED(0xAD600000, SZ_4K, "pmdh"),
};

static struct platform_device rib_mddi = {
	.name		= "mddi",
	.num_resources	= ARRAY_SIZE(rib_mddi_resources),
	.resource	= rib_mddi_resources,
	.dev		= {
		.platform_data = &rib_mddi_data,
		.coherent_dma_mask = DMA_BIT_MASK(32),
	},
};

static struct lm3528_platform_data rib_backlight = {
	.cdev			= { .name = "lcd" },
	.default_brightness	= 40,
	.boost_wait_time	= 2,
	.dev_name		= "lm3528",
};

static struct i2c_board_info rib_backlight_chip[] __initdata = {
	{
		I2C_BOARD_INFO(LM3528_I2C_DEVICE, LM3528_I2C_ADDR),
		.platform_data = &rib_backlight,
	},
};

static struct platform_device *rib_fb_devices[] __initdata = {
	&rib_fb, &rib_mdp, &rib_mddi,
};

/* The register view of 3.4 also needs the drivers of other panels. */
int mdp_debugfs_init(void)
{
	return 0;
}

/* The kernel's own clk_set_max_rate does not tell the modem. */
int rib_mddi_max_rate(unsigned int hz)
{
	unsigned int id = P_PMDH_CLK;
	int rc = msm_proc_comm(PCOM_CLKCTL_RPC_MAX_RATE, &id, &hz);

	return rc < 0 ? rc : (int)id < 0 ? -EINVAL : 0;
}

static int __init rib_fb_init(void)
{
	rib_fb_resource.start = rib_fb_start;
	rib_fb_resource.end = rib_fb_start + RIB_FB_SIZE - 1;
	i2c_register_board_info(4, rib_backlight_chip, 1);
	return platform_add_devices(rib_fb_devices, ARRAY_SIZE(rib_fb_devices));
}
arch_initcall(rib_fb_init);
