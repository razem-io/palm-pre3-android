/*
 * The interrupts between the processor and the modem of the Palm Pre 3.
 * Numbers as in Linux 3.4: 4.9 has the names of the last two swapped.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#include <linux/android_alarm.h>
#include <linux/platform_device.h>
#include <mach/board.h>
#include <mach/msm_smd.h>

static struct resource rib_smd_resources[] = {
	DEFINE_RES_IRQ_NAMED(INT_A9_M2A_0, "a9_m2a_0"),
	DEFINE_RES_IRQ_NAMED(INT_A9_M2A_5, "a9_m2a_5"),
	DEFINE_RES_IRQ_NAMED(INT_AD5A_MPROC_APPS_1, "adsp_a11_smsm"),
};

static struct smd_subsystem_config rib_smd_links[] = { {
	.irq_config_id	= SMD_MODEM,
	.subsys_name	= "modem",
	.edge		= SMD_APPS_MODEM,
	.smd_int = {
		.irq_name	= "a9_m2a_0",
		.flags		= IRQF_TRIGGER_RISING,
		.irq_id		= -1,
		.device_name	= "smd_dev",
		.out_bit_pos	= 1 << 0,
		.out_base	= MSM_GCC_BASE,
		.out_offset	= 0x8,
	},
	.smsm_int = {
		.irq_name	= "a9_m2a_5",
		.flags		= IRQF_TRIGGER_RISING,
		.irq_id		= -1,
		.device_name	= "smd_dev",
		.out_bit_pos	= 1 << 5,
		.out_base	= MSM_GCC_BASE,
		.out_offset	= 0x8,
	},
} };

static struct smd_platform rib_smd_data = {
	.num_ss_configs	= ARRAY_SIZE(rib_smd_links),
	.smd_ss_configs	= rib_smd_links,
};

static struct platform_device rib_smd = {
	.name		= "msm_smd",
	.id		= -1,
	.resource	= rib_smd_resources,
	.num_resources	= ARRAY_SIZE(rib_smd_resources),
	.dev		= { .platform_data = &rib_smd_data },
};

static struct resource rib_i2c_resources[] = {
	DEFINE_RES_MEM(0xACD00000, SZ_4K),
	DEFINE_RES_IRQ(INT_PWB_I2C),
};

struct platform_device msm_device_i2c = {
	.name		= "msm_i2c",
	.id		= 0,
	.resource	= rib_i2c_resources,
	.num_resources	= ARRAY_SIZE(rib_i2c_resources),
};

void rib_power_init(void);

static int __init rib_smd_init(void)
{
	rib_power_init();
	return platform_device_register(&rib_smd);
}
arch_initcall(rib_smd_init);

/* The modem keeps the time while the phone is off and tells when it changes. */
int rib_clock_from_modem(void)
{
	struct rtc_device *rtc = rtc_class_open("rtc0");
	struct timespec64 now = { .tv_nsec = NSEC_PER_SEC >> 1 };
	struct rtc_time tm;
	int rc;

	if (!rtc)
		return -ENODEV;
	rc = rtc_read_time(rtc, &tm);
	if (!rc) {
		now.tv_sec = rtc_tm_to_time64(&tm);
		rc = do_settimeofday64(&now);
	}
	rtc_class_close(rtc);
	return rc;
}

/* Sleep is not there yet. 0 means: the slow clock cannot be read. */
int64_t msm_timer_get_sclk_time(int64_t *period)
{
	return 0;
}

void msm_pm_set_max_sleep_time(int64_t ns)
{
}
