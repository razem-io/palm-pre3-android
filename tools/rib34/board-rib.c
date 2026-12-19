/*
 * Palm/HP Pre 3 ("rib") on Linux 3.4, first stage: CPU, modem link, USB.
 *
 * Based on board-semc_mogami.c (same MSM7x30 chip) and Palm's 2.6.32
 * board-rib.c.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/platform_device.h>
#include <linux/regulator/consumer.h>
#include <linux/io.h>
#include <linux/err.h>
#include <linux/gpio.h>
#include <linux/mmc/host.h>
#include <asm/mach-types.h>
#include <asm/mach/arch.h>
#include <asm/hardware/vic.h>
#include <asm/mach/mmc.h>
#include <asm/setup.h>
#include <mach/board.h>
#include <mach/gpiomux.h>
#include <mach/memory.h>
#include <mach/msm_iomap.h>
#include <mach/msm_hsusb.h>
#include <mach/msm_memtypes.h>
#include <mach/socinfo.h>
#include "acpuclock.h"
#include "board-msm7x30-regulator.h"
#include "clock.h"
#include "devices.h"
#include "pm.h"
#include "pm-boot.h"
#include "spm.h"
#include "timer.h"

/* Palm puts the memory shared with the modem at the end of the first bank,
 * not at 1 MB like the other MSM7x30 phones. */
#define RIB_SMEM_PHYS	0x0FF00000

unsigned long ebi1_phys_offset = 0x40000000;
EXPORT_SYMBOL(ebi1_phys_offset);

static struct platform_device rib_regulators = {
	.name	= PROCCOMM_REGULATOR_DEV_NAME,
	.id	= -1,
	.dev	= { .platform_data = &msm7x30_proccomm_regulator_data },
};

static struct regulator *usb_3p3;

static int rib_usb_ldo_init(int init)
{
	if (!init) {
		regulator_put(usb_3p3);
		return 0;
	}
	usb_3p3 = regulator_get(NULL, "usb");
	if (IS_ERR(usb_3p3))
		return PTR_ERR(usb_3p3);
	return regulator_set_voltage(usb_3p3, 3400000, 3400000);
}

static int rib_usb_ldo_enable(int enable)
{
	static int on;

	if (on == enable)
		return 0;
	on = enable;
	return enable ? regulator_enable(usb_3p3) : regulator_disable(usb_3p3);
}

static int rib_usb_ldo_voltage(int mv)
{
	return regulator_set_voltage(usb_3p3, mv * 1000, mv * 1000);
}

/* The USB controller itself notices the cable; no power chip needed yet. */
static struct msm_otg_platform_data rib_otg = {
	.pemp_level		= PRE_EMPHASIS_WITH_20_PERCENT,
	.cdr_autoreset		= CDR_AUTO_RESET_DISABLE,
	.drv_ampl		= HS_DRV_AMPLITUDE_DEFAULT,
	.se1_gating		= SE1_GATING_DISABLE,
	.ldo_init		= rib_usb_ldo_init,
	.ldo_enable		= rib_usb_ldo_enable,
	.ldo_set_voltage	= rib_usb_ldo_voltage,
	.swfi_latency		= 443,
};

static struct msm_hsusb_gadget_platform_data rib_gadget = {
	.is_phy_status_timer_on = 1,
};

/* First stage: the CPU only waits for interrupts, it is never switched off. */
static struct msm_pm_platform_data rib_pm[MSM_PM_SLEEP_MODE_NR] = {
	[MSM_PM_MODE(0, MSM_PM_SLEEP_MODE_WAIT_FOR_INTERRUPT)] = {
		.idle_supported = 1,
		.suspend_supported = 1,
		.idle_enabled = 1,
		.suspend_enabled = 1,
		.latency = 2,
		.residency = 0,
	},
};

static struct msm_spm_platform_data rib_spm __initdata = {
	.reg_base_addr = MSM_SAW0_BASE,
	.reg_init_values[MSM_SPM_REG_SAW_CFG] = 0x05,
	.reg_init_values[MSM_SPM_REG_SAW_SPM_CTL] = 0x18,
	.reg_init_values[MSM_SPM_REG_SAW_SPM_SLP_TMR_DLY] = 0x00006666,
	.reg_init_values[MSM_SPM_REG_SAW_SPM_WAKE_TMR_DLY] = 0xFF000666,
	.reg_init_values[MSM_SPM_REG_SAW_SLP_CLK_EN] = 0x01,
	.reg_init_values[MSM_SPM_REG_SAW_SLP_HSFS_PRECLMP_EN] = 0x03,
	.reg_init_values[MSM_SPM_REG_SAW_SLP_HSFS_POSTCLMP_EN] = 0x00,
	.reg_init_values[MSM_SPM_REG_SAW_SLP_CLMP_EN] = 0x01,
	.reg_init_values[MSM_SPM_REG_SAW_SLP_RST_EN] = 0x00,
	.reg_init_values[MSM_SPM_REG_SAW_SPM_MPM_CFG] = 0x00,
	.awake_vlevel = 0xF2,
	.retention_vlevel = 0xE0,
	.collapse_vlevel = 0x72,
	.retention_mid_vlevel = 0xE0,
	.collapse_mid_vlevel = 0xE0,
	.vctl_timeout_us = 50,
};

static void rib_pins(const unsigned *pins, int count)
{
	int i;

	for (i = 0; i < count; i++)
		if (gpio_tlmm_config(pins[i], GPIO_CFG_ENABLE))
			pr_err("rib: pin setting %x failed\n", pins[i]);
}

#define MMC_PIN(n, pull, ma) \
	GPIO_CFG(n, 1, GPIO_CFG_OUTPUT, GPIO_CFG_##pull, GPIO_CFG_##ma##MA)

/* Internal storage: 8 data lines, always powered. Pins stay active. */
static const unsigned rib_mmc_pins[] = {
	GPIO_CFG(132, 0, GPIO_CFG_INPUT, GPIO_CFG_PULL_DOWN, GPIO_CFG_2MA),
	MMC_PIN(64, NO_PULL, 16), MMC_PIN(65, NO_PULL, 8),
	MMC_PIN(69, PULL_UP, 8), MMC_PIN(68, NO_PULL, 8),
	MMC_PIN(67, NO_PULL, 8), MMC_PIN(66, NO_PULL, 8),
	MMC_PIN(115, NO_PULL, 8), MMC_PIN(114, NO_PULL, 8),
	MMC_PIN(113, NO_PULL, 8), MMC_PIN(112, PULL_UP, 8),
};

static u32 rib_mmc_power(struct device *dev, unsigned int vdd)
{
	return 0;
}

static struct mmc_platform_data rib_mmc = {
	.ocr_mask	= MMC_VDD_165_195,
	.translate_vdd	= rib_mmc_power,
	.mmc_bus_width	= MMC_CAP_8_BIT_DATA,
	.msmsdcc_fmin	= 144000,
	.msmsdcc_fmid	= 24576000,
	.msmsdcc_fmax	= 49152000,
	.nonremovable	= 1,
};

static struct platform_device *rib_devices[] __initdata = {
	&rib_regulators,
	&msm_device_smd,
	&msm_device_dmov,
	&msm_device_otg,
	&msm_device_gadget_peripheral,
};

static void __init rib_init(void)
{
	msm_clock_init(&msm7x30_clock_init_data);
	msm_spm_init(&rib_spm, 1);
	platform_device_register(&msm7x30_device_acpuclk);
	msm_device_otg.dev.platform_data = &rib_otg;
	msm_device_gadget_peripheral.dev.platform_data = &rib_gadget;
	msm_pm_set_platform_data(rib_pm, ARRAY_SIZE(rib_pm));
	msm_pm_register_irqs();
	platform_add_devices(rib_devices, ARRAY_SIZE(rib_devices));
	rib_pins(rib_mmc_pins, ARRAY_SIZE(rib_mmc_pins));
	msm_add_sdcc(2, &rib_mmc);
}

static struct memtype_reserve rib_reserve_table[] __initdata = {
	[MEMTYPE_SMI] = { },
	[MEMTYPE_EBI0] = { .flags = MEMTYPE_FLAGS_1M_ALIGN },
	[MEMTYPE_EBI1] = { .flags = MEMTYPE_FLAGS_1M_ALIGN },
};

static void __init rib_reserve_sizes(void)
{
	/* Needed for the CPU state that survives switching the CPU off. */
	rib_reserve_table[MEMTYPE_EBI0].size = SZ_1M;
}

static int rib_paddr_to_memtype(unsigned int paddr)
{
	return paddr < ebi1_phys_offset ? MEMTYPE_EBI0 : MEMTYPE_EBI1;
}

static struct reserve_info rib_reserve_info __initdata = {
	.memtype_reserve_table = rib_reserve_table,
	.calculate_reserve_sizes = rib_reserve_sizes,
	.paddr_to_memtype = rib_paddr_to_memtype,
};

static void __init rib_reserve(void)
{
	reserve_info = &rib_reserve_info;
	msm_reserve();
}

static void __init rib_map_io(void)
{
	msm_shared_ram_phys = RIB_SMEM_PHYS;
	msm_map_msm7x30_io();
	if (socinfo_init() < 0)
		printk(KERN_ERR "%s: socinfo_init() failed\n", __func__);
}

static void __init rib_init_irq(void)
{
	msm_init_irq();
}

/* Trust the boot loader's memory list, but keep the kernel out of the area
 * below its own start and out of the memory shared with the modem. */
static void __init rib_fixup(struct tag *t, char **cmdline, struct meminfo *mi)
{
	for (; t->hdr.size; t = tag_next(t)) {
		u32 end;

		if (t->hdr.tag != ATAG_MEM)
			continue;
		end = t->u.mem.start + t->u.mem.size;
		if (t->u.mem.start < PHYS_OFFSET && end > PHYS_OFFSET)
			t->u.mem.start = PHYS_OFFSET;
		if (t->u.mem.start < RIB_SMEM_PHYS && end > RIB_SMEM_PHYS)
			end = RIB_SMEM_PHYS;
		t->u.mem.size = end - t->u.mem.start;
	}
}

MACHINE_START(RIB, "Rib")
	.atag_offset = 0x100,
	.fixup = rib_fixup,
	.map_io = rib_map_io,
	.reserve = rib_reserve,
	.init_irq = rib_init_irq,
	.init_machine = rib_init,
	.timer = &msm_timer,
	.handle_irq = vic_handle_irq,
MACHINE_END

/* The USB driver reports host mode events; this phone is only a device. */
#include <linux/usb/host_ext_event.h>
#ifndef CONFIG_USB_HOST_EXTRA_NOTIFICATION
int host_send_uevent(enum usb_host_ext_event event)
{
	return 0;
}
#endif
