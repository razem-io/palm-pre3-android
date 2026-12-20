/*
 * Watchdog of the Palm Pre 3: nobody has to pull the battery any more.
 *
 * The chip's own reset does not work, its signal only reaches the modem. The
 * warning before it does arrive, and as a fast interrupt it cannot be switched
 * off by a hanging kernel. rib_fiq.S then restarts the phone.
 *
 * While the timer below runs, everything is fine. rib_watchdog_alive() makes
 * it stop at a fixed time, for tests that must end even if all seems well.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#include <linux/debugfs.h>
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/io.h>
#include <linux/jiffies.h>
#include <linux/kernel.h>
#include <linux/ptrace.h>
#include <linux/timer.h>
#include <asm/fiq.h>
#include <mach/msm_iomap.h>
#include <mach/rib_sleep.h>
#include "proc_comm.h"
#include "rib.h"

#define WDT_RST		(MSM_CSR_BASE + 0x38)
#define WDT_EN		(MSM_CSR_BASE + 0x40)
#define WDT_BARK	(MSM_CSR_BASE + 0x4C)
#define WDT_BITE	(MSM_CSR_BASE + 0x5C)
#define WDT_HZ		32768
#define WDT_SECONDS	30
#define WDT_IRQ		3	/* INT_WDT0_ACCSCSSBARK */

#define VIC_INT_SELECT0	(MSM_VIC_BASE + 0x0000)
#define VIC_INT_ENSET0	(MSM_VIC_BASE + 0x0030)
#define VIC_MASTEREN	(MSM_VIC_BASE + 0x0068)

static unsigned long over;
static struct fiq_handler rib_fiq = { .name = "watchdog" };

static void feed(void)
{
	writel(0, WDT_EN);
	writel(1, WDT_RST);
	writel(WDT_SECONDS * WDT_HZ, WDT_BARK);
	writel((WDT_SECONDS + 10) * WDT_HZ, WDT_BITE);
	writel(1, WDT_EN);
	writel(1, WDT_RST);
}

void rib_watchdog_sleep(void)
{
	writel(0, WDT_EN);
	mb();
}

/* Sleep wipes the registers of the fast interrupt. */
void rib_watchdog_wake(void)
{
	struct pt_regs regs = { };

	regs.ARM_r8 = (unsigned long)MSM_SHARED_RAM_BASE;
	regs.ARM_r9 = (unsigned long)MSM_GCC_BASE;
	regs.ARM_r10 = PCOM_RESET_CHIP;
	regs.ARM_fp = 0x77665501;
	regs.ARM_ip = (unsigned long)(RIB_KLOG_BASE + RIB_HUNG);
	set_fiq_regs(&regs);
	feed();
	writel(readl(VIC_INT_SELECT0) | 1 << WDT_IRQ, VIC_INT_SELECT0);
	writel(1 << WDT_IRQ, VIC_INT_ENSET0);
	writel(3, VIC_MASTEREN);
	local_fiq_enable();
}

/* Called twice: as soon as the registers are mapped, and again after the
 * interrupt controller was set up. */
void __init rib_watchdog_early(void)
{
	set_fiq_handler(&rib_fiq_start, &rib_fiq_end - &rib_fiq_start);
	rib_watchdog_wake();
}

static void wag(unsigned long unused);
static DEFINE_TIMER(wag_timer, wag, 0, 0);

static void wag(unsigned long unused)
{
	if (over && time_after(jiffies, over)) {
		pr_emerg("rib: test time is over\n");
		rib_restart(0x77665501);
	}
	writel(1, WDT_RST);
	mod_timer(&wag_timer, jiffies + HZ);
}

void rib_watchdog_alive(unsigned int seconds)
{
	over = seconds ? (jiffies + seconds * HZ) | 1 : 0;
}

static int __init rib_watchdog_init(void)
{
	claim_fiq(&rib_fiq);
	rib_watchdog_alive(130);
	wag(0);
	pr_info("rib: watchdog %u s, EN %x BARK %x\n", WDT_SECONDS,
		readl(WDT_EN), readl(WDT_BARK));
	return 0;
}
core_initcall(rib_watchdog_init);

/* /sys/kernel/debug/rib_hang: proves that the phone comes back by itself. */
static ssize_t hang_write(struct file *file, const char __user *from,
			  size_t size, loff_t *at)
{
	pr_emerg("rib: hanging on purpose\n");
	local_irq_disable();
	for (;;)
		cpu_relax();
	return size;
}

static const struct file_operations hang_fops = { .write = hang_write };

static int __init rib_hang_init(void)
{
	debugfs_create_file("rib_hang", 0200, NULL, NULL, &hang_fops);
	return 0;
}
late_initcall(rib_hang_init);
