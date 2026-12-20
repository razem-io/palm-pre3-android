/*
 * Processor clock and voltage of the Palm Pre 3 ("rib").
 *
 * From acpuclock-7x30.c and spm.c of Linux 3.4, with Palm's frequencies.
 *
 * Copyright (c) 2009-2012, Code Aurora Forum. All rights reserved.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#include <linux/cpufreq.h>
#include <linux/delay.h>
#include <linux/init.h>
#include <linux/io.h>
#include <mach/msm_iomap.h>
#include <mach/rib_sleep.h>
#include "clock-pcom.h"
#include "proc_comm.h"

#define CLK_CTL			(acc + 0x04)
#define CLK_SEL			(acc + 0x08)
#define SAW_VCTL		(saw + 0x08)
#define SAW_STS			(saw + 0x0C)
#define PLL_ENA			(MSM_CLK_CTL_SH2_BASE + 0x264)
#define PLL_STATUS(n)		(MSM_CLK_CTL_BASE + 0x318 + 0x1C * (n))
#define PLL2_L			(MSM_CLK_CTL_BASE + 0x33C)
#define PLL2_M			(MSM_CLK_CTL_BASE + 0x340)
#define PLL2_N			(MSM_CLK_CTL_BASE + 0x344)
#define PLL2_CONFIG		(MSM_CLK_CTL_BASE + 0x34C)

/* Steps of 25 mV from 750 mV on, the top bits switch the output on. */
#define VDD(mv)			(((mv) / 25 - 30) | 0xE0)
#define AXI_MAX			UINT_MAX

struct step {
	unsigned int khz;
	int pll;
	u8 sel, div;
	unsigned int axi;	/* least memory clock in Hz */
	u8 vdd;
	u8 l, m, n, pre;	/* PLL 2 only, in steps of 19.2 MHz */
};

/* PLL 3 runs at 737.28 MHz, the divider counts from 0. Linux 3.4 has 4 for
 * 184 MHz, which really gives 147 MHz. */
static const struct step steps[] = {
	{  122880, 3, 5, 5,  61440000, VDD(900) },
	{  184320, 3, 5, 3,  61440000, VDD(900) },
	{  245760, 3, 5, 2,  61440000, VDD(900) },
	{  368640, 3, 5, 1, 122800000, VDD(900) },
	{  768000, 1, 2, 0, 153600000, VDD(1050) },	/* also on the way */
	{  806400, 2, 3, 0, AXI_MAX, VDD(1100),  42, 0, 1, 0 },
	{ 1024000, 2, 3, 0, AXI_MAX, VDD(1200),  53, 1, 3, 0 },
	{ 1200000, 2, 3, 0, AXI_MAX, VDD(1200), 125, 0, 1, 1 },
	{ 1401600, 2, 3, 0, AXI_MAX, VDD(1250),  73, 0, 1, 0 },
};
#define BACKUP	(&steps[4])
/* The memory clock: needs no PLL while the processor is being switched off. */
static const struct step asleep = { 192000, -1, 1, 0,  61440000, VDD(900) };

static struct cpufreq_frequency_table table[ARRAY_SIZE(steps) + 1];
static const struct step *now;
static void __iomem *acc, *saw;

static int set_vdd(u8 level)
{
	unsigned int wait = 50;
	u32 sts;

	writel(level, SAW_VCTL);
	while ((sts = readl(SAW_STS)) >> 20 & 3 && wait--)
		udelay(1);
	if ((sts >> 20 & 3) || (sts >> 10 & 0xFF) != level) {
		pr_err("rib: processor voltage %x not set, %x\n", level, sts);
		return -EIO;
	}
	udelay(62);
	return 0;
}

static int set_axi(unsigned int hz)
{
	unsigned int id = P_EBI1_CLK;
	int rc = msm_proc_comm(PCOM_CLKCTL_RPC_MIN_RATE, &id, &hz);

	return rc ? rc : (int)id < 0 ? -EINVAL : 0;
}

static int pll_on(int pll)
{
	int wait = 200;

	if (pll < 0)
		return 0;
	writel(readl(PLL_ENA) | BIT(pll), PLL_ENA);
	mb();
	while (!(readl(PLL_STATUS(pll)) & BIT(16))) {
		if (!wait--) {
			pr_err("rib: PLL %d does not start\n", pll);
			return -ETIMEDOUT;
		}
		udelay(1);
	}
	return 0;
}

static void pll_off(int pll)
{
	if (pll < 0)
		return;
	writel(readl(PLL_ENA) & ~BIT(pll), PLL_ENA);
	mb();
}

/* The multiplexer has two inputs; set the idle one, then change over. */
static void set_source(const struct step *s)
{
	u32 sel = readl(CLK_SEL), ctl = readl(CLK_CTL);
	int shift = 8 * (sel & 1);

	ctl &= ~(0xFF << shift);
	ctl |= (s->sel << 4 | s->div) << shift;
	writel(ctl, CLK_CTL);
	writel(sel ^ 1, CLK_SEL);
	mb();
}

static int change(const struct step *to, bool keep_vdd)
{
	const struct step *from = now;
	int rc;

	if (to == from)
		return 0;
	if (to->vdd > from->vdd && !keep_vdd) {
		rc = set_vdd(to->vdd);
		if (rc)
			return rc;
	}
	/* A higher memory clock also raises the voltage of the modem's side. */
	if (to->axi > from->axi) {
		rc = set_axi(to->axi);
		if (rc)
			goto fail;
	}
	if (to->pll == 2 && from->pll == 2) {
		rc = pll_on(BACKUP->pll);
		if (rc)
			goto fail;
		set_source(BACKUP);
		now = BACKUP;
		pll_off(2);
	}
	if (to->pll == 2) {
		u32 config = readl(PLL2_CONFIG);

		writel(to->l, PLL2_L);
		writel(to->m, PLL2_M);
		writel(to->n, PLL2_N);
		writel(to->pre ? config | BIT(15) : config & ~BIT(15),
		       PLL2_CONFIG);
		mb();
	}
	if (to->pll != now->pll) {
		rc = pll_on(to->pll);
		if (rc)
			goto fail;
	}
	set_source(to);
	if (to->pll != now->pll)
		pll_off(now->pll);
	now = to;
	if (to->axi < from->axi)
		set_axi(to->axi);
	if (to->vdd < from->vdd && !keep_vdd)
		set_vdd(to->vdd);
	return 0;
fail:
	set_axi(now->axi);
	if (!keep_vdd)
		set_vdd(now->vdd);
	return rc;
}

static int rib_cpu_target(struct cpufreq_policy *policy, unsigned int index)
{
	return change(&steps[index], false);
}

/* The order as in Linux 3.4: the voltage stays until the modem cuts it, and
 * the voltage control is set up again last. */
static const struct step *awake;

int rib_cpu_sleep(void)
{
	awake = now;
	return now ? change(&asleep, true) : 0;
}

void rib_cpu_wake(void)
{
	if (awake && change(awake, true))
		pr_err("rib: processor clock stays at %u kHz\n", now->khz);
}

static unsigned int rib_cpu_get(unsigned int cpu)
{
	return now->khz;
}

static int rib_cpu_policy(struct cpufreq_policy *policy)
{
	return cpufreq_generic_init(policy, table, 50000);
}

static struct cpufreq_driver rib_cpu_driver = {
	.name		= "rib",
	.flags		= CPUFREQ_NEED_INITIAL_FREQ_CHECK,
	.verify		= cpufreq_generic_frequency_table_verify,
	.target_index	= rib_cpu_target,
	.get		= rib_cpu_get,
	.init		= rib_cpu_policy,
	.attr		= cpufreq_generic_attr,
};

/* Voltage control for switching by hand and for sleeping. */
void rib_cpu_wake_voltage(void)
{
	static const u32 saw_setup[][2] = {
		{ 0x04, 0 }, { 0x10, 0x05 }, { 0x14, 0x18 }, { 0x18, 0x6666 },
		{ 0x1C, 0xFF000666 }, { 0x24, 1 }, { 0x28, 3 }, { 0x2C, 0 },
		{ 0x30, 1 }, { 0x34, 0 }, { 0x38, 0 },
	};
	int i;

	for (i = 0; i < ARRAY_SIZE(saw_setup); i++)
		writel(saw_setup[i][1], saw + saw_setup[i][0]);
	mb();
}

static int __init rib_cpu_init(void)
{
	u32 sel, ctl, l = readl(PLL2_L) & 0xFF;
	int i;

	acc = ioremap(0xC0101000, SZ_4K);
	saw = ioremap(0xC0102000, SZ_4K);
	if (!acc || !saw)
		return -ENOMEM;
	sel = readl(CLK_SEL);
	ctl = readl(CLK_CTL) >> 8 * !(sel & 1) & 0xFF;
	pr_info("rib: processor clock: select %x, source %02x, PLL 2 at %u, PLLs %x, voltage %x\n",
		sel, ctl, l, readl(PLL_ENA), readl(SAW_STS) >> 10 & 0xFF);
	for (i = 0; i < ARRAY_SIZE(steps); i++) {
		if (ctl == (steps[i].sel << 4 | steps[i].div) &&
		    (steps[i].pll != 2 || steps[i].l == l))
			now = &steps[i];
		table[i].frequency = steps[i].khz;
	}
	table[i].frequency = CPUFREQ_TABLE_END;
	if ((sel >> 1 & 3) || !now) {
		pr_err("rib: unknown processor clock, it stays as it is\n");
		return -ENODEV;
	}
	rib_cpu_wake_voltage();
	if (set_vdd(now->vdd) || pll_on(now->pll) || set_axi(now->axi))
		return -EIO;
	pr_info("rib: processor runs at %u kHz\n", now->khz);
	return cpufreq_register_driver(&rib_cpu_driver);
}
device_initcall(rib_cpu_init);
