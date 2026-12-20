/*
 * Card slots of the Palm Pre 3 ("rib"): the internal storage on slot 2.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#include <linux/dma-mapping.h>
#include <linux/init.h>
#include <linux/mmc/host.h>
#include <linux/platform_data/mmc-msm_sdcc.h>
#include <linux/platform_device.h>
#include <mach/dma.h>
#include <mach/irqs.h>
#include "proc_comm.h"
#include "rib.h"

#define MMC_PIN(n, pull, ma) RIB_PIN(n, 1, OUTPUT, pull, ma)

/* 8 data lines, always powered. The pins stay active. */
static const unsigned int rib_mmc_pins[] __initconst = {
	RIB_PIN(132, 0, INPUT, PULL_DOWN, 2),
	MMC_PIN(64, NO_PULL, 16), MMC_PIN(65, NO_PULL, 8),
	MMC_PIN(69, PULL_UP, 8), MMC_PIN(68, NO_PULL, 8),
	MMC_PIN(67, NO_PULL, 8), MMC_PIN(66, NO_PULL, 8),
	MMC_PIN(115, NO_PULL, 8), MMC_PIN(114, NO_PULL, 8),
	MMC_PIN(113, NO_PULL, 8), MMC_PIN(112, PULL_UP, 8),
};

static struct msm_mmc_platform_data rib_mmc = {
	.ocr_mask	= MMC_VDD_165_195,
	.caps		= MMC_CAP_8_BIT_DATA | MMC_CAP_NONREMOVABLE,
};

static struct resource rib_mmc_resources[] = {
	DEFINE_RES_MEM(0xA0500000, SZ_4K),
	DEFINE_RES_NAMED(INT_SDC2_0, 1, "cmd_irq", IORESOURCE_IRQ),
	DEFINE_RES_DMA(DMOV_NAND_CHAN),
};

static u64 rib_mmc_dma = DMA_BIT_MASK(32);

static struct platform_device rib_mmc_device = {
	.name		= "msm_sdcc",
	.id		= 2,
	.resource	= rib_mmc_resources,
	.num_resources	= ARRAY_SIZE(rib_mmc_resources),
	.dev		= {
		.platform_data		= &rib_mmc,
		.dma_mask		= &rib_mmc_dma,
		.coherent_dma_mask	= DMA_BIT_MASK(32),
	},
};

void rib_pins(const unsigned int *pins, int count)
{
	for (; count--; pins++) {
		unsigned int pin = *pins, enable = 0;

		if (msm_proc_comm(PCOM_RPC_GPIO_TLMM_CONFIG_EX, &pin, &enable))
			pr_err("rib: pin setting %x failed\n", *pins);
	}
}

static int __init rib_mmc_init(void)
{
	rib_pins(rib_mmc_pins, ARRAY_SIZE(rib_mmc_pins));
	return platform_device_register(&rib_mmc_device);
}
device_initcall(rib_mmc_init);
