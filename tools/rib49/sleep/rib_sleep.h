/*
 * What the parts of the Palm Pre 3 have to do around sleep, see rib_sleep.c.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#ifndef __MACH_RIB_SLEEP_H
#define __MACH_RIB_SLEEP_H

#include <linux/types.h>

/* Shared memory: the modem watches these pins while the processor is off and
 * tells which of them fired. Palm's modem has no such list (NULL). */
struct rib_pins_asleep {
	u16 num_fired[2];
	u16 fired[2][8];
	u32 enabled[6];
	u32 detection[6];
	u32 polarity[6];
};

/* gpio-msm-v1.c */
void msm_gpio_enter_sleep(struct rib_pins_asleep *pins);
void msm_gpio_exit_sleep(struct rib_pins_asleep *pins);

/* irq-vic.c */
u32 msm_irq_sleep_mask(void);
int msm_irq_enter_sleep(void);
void msm_irq_exit_sleep(void);
void msm_irq_replay(u32 pending);

/* qcom-timer.c */
void msm7x30_timer_wake(void);

/* rib_cpu.c */
int rib_cpu_sleep(void);
void rib_cpu_wake(void);
void rib_cpu_wake_voltage(void);

/* rib_watchdog.c */
void rib_watchdog_sleep(void);
void rib_watchdog_wake(void);

#endif
