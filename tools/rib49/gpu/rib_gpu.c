/*
 * The graphics part of the Palm Pre 3 ("rib"): an Adreno 205 and its power
 * switch, which the modem controls.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#include <linux/clk.h>
#include <linux/clk-provider.h>
#include <linux/clkdev.h>
#include <linux/init.h>
#include <linux/platform_device.h>
#include <linux/regulator/driver.h>
#include <linux/regulator/machine.h>
#include <mach/kgsl.h>
#include "kgsl.h"
#include "kgsl_mmu.h"
#include "clock-pcom.h"
#include "proc_comm.h"
#include "rib.h"

#define GRP_RAIL	8
#define RAIL_MANUAL	1

/* Named by kgsl_mmu.c, but only chips with another MMU use them. */
struct kgsl_mmu_ops iommu_ops;
struct kgsl_mmu_pt_ops iommu_pt_ops;

/* In arch/arm/mach-msm/modem/dal_axi.c; the modem rules the memory bus. */
int set_grp3d_async(void);

static struct clk *core, *bus;
static bool rail_on = true;

static int rail(unsigned int what, unsigned int value)
{
	unsigned int id = GRP_RAIL;
	int rc = msm_proc_comm(what, &id, &value);

	return rc ? rc : id ? -EINVAL : 0;
}

/* The clocks must run while the power is switched. */
static int rail_switch(bool on)
{
	int rc;

	if (!clk_get_rate(core))
		clk_set_rate(core, 24576000);
	clk_prepare_enable(core);
	clk_prepare_enable(bus);
	rc = rail(on ? PCOM_CLKCTL_RPC_RAIL_ENABLE :
		       PCOM_CLKCTL_RPC_RAIL_DISABLE, 0);
	if (!rc)
		rail_on = on;
	clk_disable_unprepare(bus);
	clk_disable_unprepare(core);
	return rc;
}

static int rail_enable(struct regulator_dev *r)
{
	return rail_switch(true);
}

static int rail_disable(struct regulator_dev *r)
{
	return rail_switch(false);
}

static int rail_is_enabled(struct regulator_dev *r)
{
	return rail_on;
}

static struct regulator_ops rail_ops = {
	.enable		= rail_enable,
	.disable	= rail_disable,
	.is_enabled	= rail_is_enabled,
};

static const struct regulator_desc rail_desc = {
	.name	= "fs_gfx3d",
	.ops	= &rail_ops,
	.type	= REGULATOR_VOLTAGE,
	.owner	= THIS_MODULE,
};

static struct regulator_consumer_supply rail_consumer[] = {
	REGULATOR_SUPPLY("vdd", "kgsl-3d0.0"),
};

static const struct regulator_init_data rail_data = {
	.constraints		= { .valid_ops_mask = REGULATOR_CHANGE_STATUS },
	.consumer_supplies	= rail_consumer,
	.num_consumer_supplies	= 1,
};

/*
 * How fast the memory must be at least while something is drawn. The modem
 * takes the highest vote of the two processors. The clock can only be changed,
 * not switched on.
 */
static unsigned long votes[RIB_VOTES];
static DEFINE_MUTEX(vote_lock);

int rib_memory_vote(int who, unsigned long rate)
{
	unsigned int id = P_EBI1_FIXED_CLK, hz;
	int rc;

	mutex_lock(&vote_lock);
	votes[who] = rate;
	hz = max(votes[RIB_VOTE_GPU], votes[RIB_VOTE_CAMERA]);
	rc = msm_proc_comm(PCOM_CLKCTL_RPC_MIN_RATE, &id, &hz);
	mutex_unlock(&vote_lock);
	return rc || (int)id < 0 ? -EINVAL : 0;
}

static int vote_set(struct clk_hw *hw, unsigned long rate, unsigned long parent)
{
	return rib_memory_vote(RIB_VOTE_GPU, rate);
}

static unsigned long vote_get(struct clk_hw *hw, unsigned long parent)
{
	return votes[RIB_VOTE_GPU];
}

static long vote_round(struct clk_hw *hw, unsigned long rate,
		       unsigned long *parent)
{
	return rate;
}

static const struct clk_ops vote_ops = {
	.set_rate	= vote_set,
	.recalc_rate	= vote_get,
	.round_rate	= vote_round,
};

static const struct clk_init_data vote_data = {
	.name	= "gpu_memory_vote",
	.ops	= &vote_ops,
};

static struct clk_hw vote_hw = { .init = &vote_data };

static struct resource gpu_resources[] = {
	DEFINE_RES_MEM_NAMED(0xA3500000, 0x20000, KGSL_3D0_REG_MEMORY),
	DEFINE_RES_IRQ_NAMED(INT_GRP_3D, KGSL_3D0_IRQ),
};

static struct kgsl_device_platform_data gpu_data = {
	.pwrlevel = {
		{ .gpu_freq = 245760000, .bus_freq = 192000000 },
		{ .gpu_freq = 192000000, .bus_freq = 152000000 },
		{ .gpu_freq = 192000000, .bus_freq = 0 },
	},
	/* Without this the first write to the memory never ends. */
	.set_grp_async	= set_grp3d_async,
	.num_levels	= 3,
	.idle_timeout	= HZ / 20,
	.nap_allowed	= true,
	.idle_needed	= true,
	.clk_map	= KGSL_CLK_CORE | KGSL_CLK_IFACE | KGSL_CLK_MEM,
};

static u64 gpu_dma = DMA_BIT_MASK(32);

static struct platform_device gpu = {
	.name		= "kgsl-3d0",
	.id		= 0,
	.num_resources	= ARRAY_SIZE(gpu_resources),
	.resource	= gpu_resources,
	.dev		= {
		.platform_data		= &gpu_data,
		.dma_mask		= &gpu_dma,
		.coherent_dma_mask	= DMA_BIT_MASK(32),
	},
};

static struct platform_device gpu_rail = { .name = "rib-gpu-rail", .id = -1 };

static int __init gpu_init(void)
{
	struct regulator_config config = { .init_data = &rail_data };
	struct regulator_dev *r;
	int rc = platform_device_register(&gpu_rail);

	if (rc)
		return rc;
	core = clk_get_sys("kgsl-3d0.0", "core_clk");
	bus = clk_get_sys("kgsl-3d0.0", "iface_clk");
	if (IS_ERR(core) || IS_ERR(bus))
		return -ENODEV;
	/* From now on the power does not follow the clocks by itself. */
	rc = rail(PCOM_CLKCTL_RPC_RAIL_ENABLE, 0);
	if (!rc)
		rc = rail(PCOM_CLKCTL_RPC_RAIL_CONTROL, RAIL_MANUAL);
	if (rc) {
		pr_err("rib: no power switch for graphics, error %d\n", rc);
		return rc;
	}
	clk_register_clkdev(clk_register(&gpu_rail.dev, &vote_hw), "bus_clk",
			    "kgsl-3d0.0");
	config.dev = &gpu_rail.dev;
	r = regulator_register(&rail_desc, &config);
	if (IS_ERR(r))
		return PTR_ERR(r);
	return platform_device_register(&gpu);
}
subsys_initcall(gpu_init);
