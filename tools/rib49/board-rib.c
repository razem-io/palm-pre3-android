/*
 * Palm/HP Pre 3 ("rib") on Linux 4.9.
 *
 * Based on board-msm7x30.c of Linux 3.16, the last one with this chip, and on
 * the board file for Linux 3.4 (tools/rib34).
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#include <linux/init.h>
#include <linux/io.h>
#include <linux/kernel.h>
#include <linux/memblock.h>
#include <linux/platform_device.h>
#include <linux/pm.h>
#include <linux/reboot.h>
#include <asm/mach-types.h>
#include <asm/mach/arch.h>
#include <asm/mach/map.h>
#include <asm/setup.h>
#include <asm/tlbflush.h>
#include <mach/msm_iomap.h>
#include "board-msm7x30-regulator.h"
#include "common.h"
#include "devices.h"
#include "gpiomux.h"
#include "proc_comm.h"
#include "rib.h"

struct msm_gpiomux_config msm_gpiomux_configs[GPIOMUX_NGPIOS];

/* Reasons as in restart_7k.c of Linux 3.4, Palm's boot loader reads them. */
void rib_restart(unsigned int reason)
{
	local_irq_disable();
	msm_proc_comm(PCOM_RESET_CHIP, &reason, NULL);
	for (;;)
		cpu_relax();
}

static void rib_board_restart(enum reboot_mode mode, const char *cmd)
{
	unsigned int reason = 0x77665501, code;

	if (cmd && !strncmp(cmd, "bootloader", 10))
		reason = 0x77665500;
	else if (cmd && !strncmp(cmd, "recovery", 8))
		reason = 0x77665502;
	else if (cmd && !strncmp(cmd, "oem-", 4) && !kstrtouint(cmd + 4, 16, &code))
		reason = 0x6f656d00 | (code & 0xff);
	rib_restart(reason);
}

static void rib_power_off(void)
{
	local_irq_disable();
	msm_proc_comm(PCOM_POWER_DOWN, NULL, NULL);
	for (;;)
		cpu_relax();
}

void rib_pins(const unsigned int *pins, int count)
{
	for (; count--; pins++) {
		unsigned int pin = *pins, enable = 0;

		if (msm_proc_comm(PCOM_RPC_GPIO_TLMM_CONFIG_EX, &pin, &enable))
			pr_err("rib: pin setting %x failed\n", *pins);
	}
}

static struct platform_device rib_regulators = {
	.name	= PROCCOMM_REGULATOR_DEV_NAME,
	.id	= -1,
	.dev	= { .platform_data = &msm7x30_proccomm_regulator_data },
};

static struct platform_device *rib_devices[] __initdata = {
	&msm_clock_7x30,
	&msm_device_gpio_7x30,
	&rib_regulators,
};

static void __init rib_init(void)
{
	pm_power_off = rib_power_off;
	platform_add_devices(rib_devices, ARRAY_SIZE(rib_devices));
}

static struct map_desc rib_klog_map[] __initdata = { {
	.virtual	= (unsigned long)RIB_KLOG_BASE,
	.pfn		= __phys_to_pfn(RIB_KLOG_PHYS),
	.length		= RIB_KLOG_SIZE,
	.type		= MT_DEVICE,
} };

static void __init rib_map_io(void)
{
	msm_map_msm7x30_io();
	iotable_init(rib_klog_map, ARRAY_SIZE(rib_klog_map));
	local_flush_tlb_all();
	rib_klog_early(boot_command_line);
	rib_watchdog_early();
}

/* The pictures lie in the second bank, so that the first keeps its room for
 * the kernel. */
phys_addr_t rib_fb_start;

static void __init rib_reserve(void)
{
	const phys_addr_t size = 0x480000;

	rib_fb_start = memblock_find_in_range(0x40000000, RIB_KLOG_PHYS, size,
					      SZ_1M);
	if (!rib_fb_start)
		panic("no memory for the display");
	memblock_remove(rib_fb_start, size);
	rib_camera_reserve();
}

static void __init rib_init_irq(void)
{
	msm_init_irq();
	rib_watchdog_early();
}

/* Trust the boot loader's memory list, but keep the kernel out of the area
 * below its own start and out of the memory shared with the modem. */
static void __init rib_fixup(struct tag *t, char **cmdline)
{
	for (; t->hdr.size; t = tag_next(t)) {
		u32 end;

		if (t->hdr.tag != ATAG_MEM)
			continue;
		end = t->u.mem.start + t->u.mem.size;
		if (t->u.mem.start < PHYS_OFFSET && end > PHYS_OFFSET)
			t->u.mem.start = PHYS_OFFSET;
		if (t->u.mem.start < MSM_SHARED_RAM_PHYS &&
		    end > MSM_SHARED_RAM_PHYS)
			end = MSM_SHARED_RAM_PHYS;
		t->u.mem.size = end - t->u.mem.start;
	}
}

MACHINE_START(RIB, "Rib")
	.atag_offset	= 0x100,
	.fixup		= rib_fixup,
	.reserve	= rib_reserve,
	.map_io		= rib_map_io,
	.init_irq	= rib_init_irq,
	.init_time	= msm7x30_timer_init,
	.init_machine	= rib_init,
	.restart	= rib_board_restart,
MACHINE_END
