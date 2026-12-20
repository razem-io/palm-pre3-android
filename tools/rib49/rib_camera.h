/*
 * What rib_camera.c of the 3.4 port gets from other parts of the kernel there.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#include <linux/clkdev.h>
#include <linux/dma-mapping.h>
#include "modem/compat/mach/board.h"
#include "proc_comm.h"
#include "rib.h"

#define GPIO_CFG_4MA	1

/* In sound/soc/rib/rib_smps.c */
#define PMAPP_VREG_S4			24
#define PMAPP_SMPS_MODE_VOTE_DONTCARE	0
#define PMAPP_SMPS_MODE_VOTE_PWM	1
int pmapp_smps_mode_vote(const char *voter, unsigned int supply,
			 unsigned int mode);

/* The second I2C bus has a clock with the same task. */
static struct clk *rib_camera_clock(const char *name)
{
	if (!strcmp(name, "camif_pad_pclk"))
		return clk_get_sys("qup_i2c.4", "iface_clk");
	return clk_get(NULL, name);
}

/* The power of the image processor is up to the modem. Its clocks must run
 * while it is switched. */
#define VFE_RAIL	41
#define RAIL_MANUAL	1
static int rib_camera_rail_set(unsigned int what, unsigned int value)
{
	unsigned int id = VFE_RAIL;
	int rc = msm_proc_comm(what, &id, &value);

	return rc ? rc : id ? -EINVAL : 0;
}

static int rib_camera_rail(bool on)
{
	struct clk *core = clk_get(NULL, "vfe_clk");
	struct clk *bus = clk_get(NULL, "vfe_pclk");
	int rc;

	if (IS_ERR(core) || IS_ERR(bus))
		return -ENODEV;
	if (!clk_get_rate(core))
		clk_set_rate(core, 24576000);
	clk_prepare_enable(core);
	clk_prepare_enable(bus);
	rc = rib_camera_rail_set(on ? PCOM_CLKCTL_RPC_RAIL_ENABLE :
				 PCOM_CLKCTL_RPC_RAIL_DISABLE, 0);
	clk_disable_unprepare(bus);
	clk_disable_unprepare(core);
	clk_put(bus);
	clk_put(core);
	if (rc)
		pr_err("rib-camera: power switch: %d\n", rc);
	return rc;
}

static struct resource rib_camera_bus_res[] = {
	DEFINE_RES_MEM(0xACF00000, SZ_4K),
	DEFINE_RES_IRQ(INT_PWB_I2C_2),
};
static struct platform_device msm_device_i2c_2 = {
	.name		= "msm_i2c",
	.id		= 2,
	.resource	= rib_camera_bus_res,
	.num_resources	= ARRAY_SIZE(rib_camera_bus_res),
};
