/*
 * What the modem link of Linux 3.4 expects and 4.9 no longer has.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#ifndef __RIB_MODEM_COMPAT_H
#define __RIB_MODEM_COMPAT_H

#include <linux/cdev.h>
#include <linux/completion.h>
#include <linux/delay.h>
#include <linux/device.h>
#include <linux/export.h>
#include <linux/fs.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/poll.h>
#include <linux/sched.h>
#include <linux/slab.h>
#include <linux/uaccess.h>
#include <linux/workqueue.h>
#include <linux/wakelock.h>
#include <asm/cacheflush.h>
#include <mach/irqs.h>
#include <mach/msm_iomap.h>

#define __devinit
#define __devexit
#define __devexit_p(x)		x
#define IRQF_DISABLED		0
#define INIT_COMPLETION(x)	reinit_completion(&(x))

/* Palm's modem speaks the protocol of this version. */
#define MSM_TMR_BASE			MSM_CSR_BASE
#define strict_strtoul			kstrtoul
#define CONFIG_MSM_AMSS_VERSION		6225
#define CONFIG_MSM_SMD			1
#define CONFIG_MSM_REMOTE_SPINLOCK_DEKKERS 1
#define CONFIG_MSM_SMD_PKG3		1
#define CONFIG_MSM_SMD_LOGGING		1
#define CONFIG_MSM_N_WAY_SMD		1
#define CONFIG_MSM_N_WAY_SMSM		1
#ifdef CONFIG_DEBUG_FS
#define CONFIG_MSM_SMD_DEBUG		1
#define CONFIG_MSM_ONCRPCROUTER_DEBUG	1
#endif

/* Before those of the same name in the 4.9 tree. */
#include "mach/socinfo.h"
#include "mach/msm_smsm.h"
#include "mach/msm_smd.h"
#endif
