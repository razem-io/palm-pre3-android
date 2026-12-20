/*
 * What the sound drivers of Linux 3.4 expect and 4.9 no longer has.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#ifndef __RIB_SOUND_COMPAT_H
#define __RIB_SOUND_COMPAT_H

#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/dma-mapping.h>
#include <linux/gpio.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/pm_qos.h>
#include <linux/poll.h>
#include <linux/sched.h>
#include <linux/slab.h>
#include <linux/uaccess.h>
#include <linux/wakelock.h>
#include <mach/irqs.h>
#include <mach/msm_iomap.h>
#define CONFIG_MSM_SMD		1
#include "../../../../arch/arm/mach-msm/modem/compat/mach/msm_smd.h"
#include "rib_adspdec.h"

#define __devinit
#define __devexit
#define __devexit_p(x)		x
#define __devinitdata
#define IRQF_DISABLED		0
#define INIT_COMPLETION(x)	reinit_completion(&(x))
#define strict_strtoul		kstrtoul

/* The processor may rest while sound plays, but not switch itself off. */
#define msm_cpuidle_get_deep_idle_latency()	100

/* Of the modem's power service: how steady the 2.2 V supply S4 is. */
#define PMAPP_VREG_S4			24
#define PMAPP_SMPS_MODE_VOTE_DONTCARE	0
#define PMAPP_SMPS_MODE_VOTE_PWM	1
#define PMAPP_SMPS_MODE_VOTE_PFM	2
int pmapp_smps_mode_vote(const char *voter, unsigned int supply,
			 unsigned int mode);

/* The supply for microphones of Qualcomm's own codec, not used here. */
#define PM_HSED_CONTROLLER_0		0
#define PM_HSED_ENABLE_OFF		0
#define PM_HSED_ENABLE_PWM_TCXO		2
#define pmic_hsed_enable(controller, mode)	0
#endif
