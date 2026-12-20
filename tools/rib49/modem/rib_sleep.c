/*
 * Sleep for the Palm Pre 3 on Linux 4.9.
 *
 * The modem switches the processor off and on. Both agree on every step in
 * shared memory, as pm2.c of Linux 3.4 does. While it is off, the modem
 * watches pins and interrupts and keeps a slow clock running.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#include <linux/cpu_pm.h>
#include <linux/debugfs.h>
#include <linux/delay.h>
#include <linux/io.h>
#include <linux/module.h>
#include <linux/suspend.h>
#include <asm/cacheflush.h>
#include <asm/cputype.h>
#include <asm/mach/time.h>
#include <asm/suspend.h>
#include <asm/system_misc.h>
#include <mach/msm_iomap.h>
#include <mach/rib_sleep.h>
#include "rib.h"

#define SCLK_HZ			32768
#define SCLK_LIMIT		0x6DDD000	/* the modem's longest sleep */

#define MEMORY_KEEPS_DATA	0x0200

#define APPS_PWRDOWN		(MSM_ACC_BASE + 0x1C)
#define APPS_SECOP		(MSM_TCSR_BASE + 0x38)

/* What the modem says, shifted to the bits for this processor. */
#define MASTER(bit)		((bit) << (6 * SMSM_APPS_STATE))
#define MASTER_RUN		MASTER(0x01)
#define MASTER_RSA		MASTER(0x02)	/* ready to switch off */
#define MASTER_EARLY_EXIT	MASTER(0x04)
#define MASTER_READY		MASTER(0x10)
#define MASTER_TIME_PENDING	(1 << SMSM_APPS_STATE)

/* What this processor says. */
#define SLAVE_RUN		0x0001
#define SLAVE_PWRC		0x0002
#define SLAVE_EARLY_EXIT	0x0008
#define SLAVE_WFPI		0x0010
#define SLAVE_SUSPEND		0x0200
#define SLAVE_TIME_REQUEST	0x0400
#define SLAVE_TIME_POLL		0x0800
#define SLAVE_TIME_INIT		0x1000

struct sleep_data {
	u32 sleep_time;		/* in ticks of the slow clock, 0: no end */
	u32 irq_mask;
	u32 resources_used;
	u32 reserved1;
	u32 wakeup_reason;
	u32 pending_irqs;
	u32 rpc_prog;
	u32 rpc_proc;
	char smd_port_name[20];
	u32 reserved2;
};

extern u32 rib_l2cr1;
u32 rib_save_l2cr1(void);
void rib_resume(void);
int rib_power_off_cpu(unsigned long unused);

static struct sleep_data *data;
static struct rib_pins_asleep *pins;
static u32 __iomem *vector;	/* the processor starts at address 0 */
static u32 max_ticks;

/* For tests: the modem ends the next sleep after this many seconds at most. */
static unsigned int wake_after;
module_param(wake_after, uint, 0644);
static unsigned int naps, refused;
module_param(naps, uint, 0444);
module_param(refused, uint, 0444);

void msm_pm_set_max_sleep_time(int64_t ns)
{
	u64 ticks = ns;

	do_div(ticks, NSEC_PER_SEC / SCLK_HZ);
	max_ticks = ns ? clamp_t(u64, ticks, 1, SCLK_LIMIT) : 0;
}
EXPORT_SYMBOL(msm_pm_set_max_sleep_time);

static bool master(u32 entry, u32 bits, bool set)
{
	int i;

	for (i = 0; i < 200000; i++) {
		if (!!(smsm_get_state(entry) & bits) == set)
			return true;
		udelay(10);
	}
	return false;
}

/* The slow clock runs on in sleep. The modem hands its value over. */
static u32 slow_clock(void)
{
	u32 *shared = smem_alloc(SMEM_SMEM_SLOW_CLOCK_VALUE, sizeof(u32));
	u32 ticks = 0;
	int i;

	if (!shared || !(smsm_get_state(SMSM_MODEM_STATE) & SMSM_INIT))
		return 0;
	if (!master(SMSM_TIME_MASTER_DEM, MASTER_TIME_PENDING, false))
		goto fail;
	smsm_change_state(SMSM_APPS_DEM, SLAVE_TIME_POLL | SLAVE_TIME_INIT,
			  SLAVE_TIME_REQUEST);
	if (!master(SMSM_TIME_MASTER_DEM, MASTER_TIME_PENDING, true))
		goto fail;
	smsm_change_state(SMSM_APPS_DEM, SLAVE_TIME_REQUEST, SLAVE_TIME_POLL);
	for (i = 0; i < 200000 && !(ticks = readl(shared)); i++)
		udelay(10);
fail:
	if (!ticks)
		pr_err("rib: no answer about the slow clock\n");
	smsm_change_state(SMSM_APPS_DEM, SLAVE_TIME_REQUEST | SLAVE_TIME_POLL,
			  SLAVE_TIME_INIT);
	return ticks;
}

int64_t msm_timer_get_sclk_time(int64_t *period)
{
	u32 ticks = slow_clock();

	if (ticks && period)
		*period = ((u64)NSEC_PER_SEC << 32) / SCLK_HZ;
	return ticks * (u64)NSEC_PER_SEC / SCLK_HZ;
}

/* Linux asks before and after each sleep. The clock starts over every 36
 * hours, the modem wakes the phone more often than that. */
static void sleep_clock(struct timespec64 *ts)
{
	static u64 total;
	static u32 last;
	u32 ticks = slow_clock();

	if (ticks) {
		total += ticks - last;
		last = ticks;
	}
	*ts = ns_to_timespec64(total * (NSEC_PER_SEC / 512) / (SCLK_HZ / 512));
}

/* Waits for one of the bits. False: the modem restarts. */
static bool wait_for(u32 bits, const char *what)
{
	int i;

	for (i = 0; i < 50000; i++) {
		if (smsm_get_state(SMSM_POWER_MASTER_DEM) & bits)
			return true;
		if (smsm_get_state(SMSM_MODEM_STATE) & SMSM_RESET) {
			pr_err("rib: modem restarts (%s)\n", what);
			return false;
		}
		udelay(50);
	}
	pr_emerg("rib: modem does not answer (%s), state %x\n", what,
		 smsm_get_state(SMSM_POWER_MASTER_DEM));
	rib_restart(0x77665501);
	return false;
}

/* Everything but losing the power: ends up in rib_resume all the same. */
static int rehearse(unsigned long unused)
{
	soft_restart(virt_to_phys(rib_resume));
	return 1;
}

static int lose_state(int (*how)(unsigned long))
{
	int rc;

	cpu_pm_enter();
	if (read_cpuid_id() >> 24 == 0x51)
		rib_l2cr1 = rib_save_l2cr1();
	sync_cache_w(&rib_l2cr1);
	local_fiq_disable();
	rc = cpu_suspend(0, how);
	if (!rc)
		flush_cache_all();
	cpu_pm_exit();
	return rc;
}

static int rib_sleep_enter(suspend_state_t state)
{
	u32 old[2], ticks;
	int i, rc = -EAGAIN;
	bool off = false;

	for (i = 0; i < 30; i++) {
		if (smsm_get_state(SMSM_POWER_MASTER_DEM) & MASTER_READY)
			break;
		udelay(500);
	}
	if (i == 30) {
		refused++;
		pr_info("rib: no sleep, modem not ready\n");
		return -EBUSY;
	}
	ticks = max_ticks;
	if (wake_after) {
		ticks = min_not_zero(ticks, (u32)min_t(u64, SCLK_LIMIT,
						(u64)wake_after * SCLK_HZ));
		wake_after = 0;
	}

	memset(data, 0, sizeof(*data));
	data->irq_mask = msm_irq_sleep_mask();
	msm_gpio_enter_sleep(pins);
	data->sleep_time = ticks;
	data->resources_used = MEMORY_KEEPS_DATA;
	smsm_change_state(SMSM_APPS_DEM, SLAVE_RUN, SLAVE_PWRC | SLAVE_SUSPEND);
	if (!wait_for(MASTER_RSA, "going to sleep"))
		goto early_exit;
	rib_watchdog_sleep();
	rc = msm_irq_enter_sleep();
	if (rc) {
		rib_watchdog_wake();
		goto early_exit;
	}

	writel(4, APPS_SECOP);
	mb();
	writel(1, APPS_PWRDOWN);
	mb();
	rc = rib_cpu_sleep();
	if (!rc) {
		old[0] = readl(vector);
		old[1] = readl(vector + 1);
		writel(0xE51FF004, vector);		/* ldr pc, [pc, #-4] */
		writel(virt_to_phys(rib_resume), vector + 1);
		mb();
		off = !lose_state(rib_power_off_cpu);
		msm7x30_timer_wake();
		writel(old[0], vector);
		writel(old[1], vector + 1);
		rib_cpu_wake();
		rc = -EAGAIN;
	}
	msm_irq_exit_sleep();
	writel(0, APPS_SECOP);
	mb();
	writel(0, APPS_PWRDOWN);
	mb();
	rib_cpu_wake_voltage();
	rib_watchdog_wake();

	if (!wait_for(MASTER_RSA | MASTER_EARLY_EXIT, "waking up") || !off)
		goto early_exit;
	smsm_change_state(SMSM_APPS_DEM, SLAVE_PWRC | SLAVE_SUSPEND,
			  SLAVE_WFPI);
	if (wait_for(MASTER_RUN, "running again")) {
		pr_info("rib: slept, limit %u s, reason %x, interrupts %x\n",
			ticks / SCLK_HZ, data->wakeup_reason,
			data->pending_irqs);
		msm_irq_replay(data->pending_irqs);
		rc = 0;
		naps++;
	}
	msm_gpio_exit_sleep(pins);
	smsm_change_state(SMSM_APPS_DEM, SLAVE_WFPI | SLAVE_PWRC |
			  SLAVE_SUSPEND, SLAVE_RUN);
	smd_sleep_exit();
	return rc;

early_exit:
	refused++;
	smsm_change_state(SMSM_APPS_DEM, SLAVE_PWRC | SLAVE_SUSPEND,
			  SLAVE_EARLY_EXIT);
	wait_for(MASTER_EARLY_EXIT, "staying awake");
	msm_gpio_exit_sleep(pins);
	smsm_change_state(SMSM_APPS_DEM, SLAVE_EARLY_EXIT, SLAVE_RUN);
	if (off)
		smd_sleep_exit();
	pr_info("rib: sleep ended early, off %d, rc %d, reason %x\n", off, rc,
		data->wakeup_reason);
	return rc;
}

static const struct platform_suspend_ops rib_sleep_ops = {
	.valid	= suspend_valid_only_mem,
	.enter	= rib_sleep_enter,
};

/* /sys/kernel/debug/rib_rehearse: wakes up as often as told without having
 * slept. Everything but the modem and the missing power is real. */
static ssize_t rehearse_write(struct file *file, const char __user *from,
			      size_t size, loff_t *at)
{
	unsigned long flags;
	unsigned int count;
	int rc = kstrtouint_from_user(from, size, 0, &count);

	if (rc)
		return rc;
	while (count--) {
		local_irq_save(flags);
		rc = lose_state(rehearse);
		rib_watchdog_wake();
		local_irq_restore(flags);
		pr_info("rib: rehearsal %d\n", rc);
		if (rc)
			return -EIO;
	}
	return size;
}

/* The emulator gets no further than the drivers, so it does this early on. */
static int __init rib_emulator_init(void)
{
	if (read_cpuid_id() >> 24 != 0x51) {
		local_irq_disable();
		pr_info("rib: emulator woke up: %d %d\n", lose_state(rehearse),
			lose_state(rehearse));
		local_irq_enable();
	}
	return 0;
}
postcore_initcall(rib_emulator_init);

static const struct file_operations rehearse_fops = { .write = rehearse_write };

static int __init rib_sleep_init(void)
{
	debugfs_create_file("rib_rehearse", 0200, NULL, NULL, &rehearse_fops);
	data = smem_alloc(SMEM_APPS_DEM_SLAVE_DATA, sizeof(*data));
	pins = smem_alloc(SMEM_GPIO_INT, sizeof(*pins));
	vector = ioremap(0, PAGE_SIZE);
	if (!data || !vector) {
		pr_err("rib: no sleep, %s missing\n",
		       data ? "start address" : "shared memory");
		return -ENODEV;
	}
	/* These states are read, they need no interrupt. */
	smsm_change_intr_mask(SMSM_TIME_MASTER_DEM, 0xFFFFFFFF, 0);
	smsm_change_intr_mask(SMSM_POWER_MASTER_DEM, 0xFFFFFFFF, 0);
	smsm_change_state(SMSM_APPS_DEM, SLAVE_TIME_REQUEST | SLAVE_TIME_POLL,
			  SLAVE_TIME_INIT);
	/* This early it means: Linux says what the memory does in sleep. */
	data->wakeup_reason = 1;
	smsm_change_state(SMSM_APPS_DEM, 0, SLAVE_RUN);
	register_persistent_clock(NULL, sleep_clock);
	suspend_set_ops(&rib_sleep_ops);
	return 0;
}
late_initcall(rib_sleep_init);
