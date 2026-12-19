/*
 * Test images only: waking up without having slept.
 *
 * Writing 1 to /sys/module/rib_pmtest/parameters/wake checks the place where
 * the processor starts after sleep, then saves its state, switches the address
 * translation off and jumps to the wake-up code just like that start does. The
 * modem and the power supply are not involved. Writing 2 makes the next sleep a
 * dry run: the modem agrees to it, but the processor stays on.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#include <linux/io.h>
#include <linux/irqflags.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/sched.h>
#include <asm/fiq.h>
#include <asm/system.h>
#include "idle.h"

extern u32 rib_pm_test;		/* in idle-v7.S */

static int wake_set(const char *text, const struct kernel_param *kp)
{
	unsigned long flags;
	u32 __iomem *start;
	u32 old, back;
	int rc, mode;

	if (kstrtoint(text, 0, &mode) || mode < 0 || mode > 2)
		return -EINVAL;
	if (mode != 1) {
		rib_pm_test = mode;
		return 0;
	}
	start = ioremap(0, PAGE_SIZE);
	if (!start)
		return -ENOMEM;
	local_irq_save(flags);
	old = readl(start);
	writel(0xE51FF004, start);
	back = readl(start);
	writel(old, start);
	local_irq_restore(flags);
	pr_info("rib: start address holds %08x, test %08x, again %08x\n", old,
		back, readl(start));
	iounmap(start);

	local_irq_save(flags);
	rib_pm_test = 1;
	rc = msm_pm_collapse();
	rib_pm_test = 0;
	if (rc) {
		cpu_init();
		local_fiq_enable();
	}
	local_irq_restore(flags);
	pr_info("rib: came back with %d\n", rc);
	return 0;
}

static const struct kernel_param_ops wake_ops = { .set = wake_set };
module_param_cb(wake, &wake_ops, NULL, 0200);
