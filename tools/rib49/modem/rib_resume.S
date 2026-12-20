/*
 * The last and the first steps of the Pre 3's processor around sleep.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#include <linux/linkage.h>
#include <asm/assembler.h>
#include <asm/memory.h>

	.text
/* Waits with empty caches until the modem cuts the power. Coming back from
 * here means that it did not. */
ENTRY(rib_power_off_cpu)
	stmfd	sp!, {r4 - r11, lr}
	bl	v7_flush_kern_cache_all
	mrc	p15, 0, r4, c1, c0, 0
	bic	r0, r4, #1 << 2			@ data cache
	bic	r0, r0, #1 << 12		@ instruction cache
	mcr	p15, 0, r0, c1, c0, 0
	isb
	dsb
	wfi
	mcr	p15, 0, r4, c1, c0, 0
	isb
	mov	r0, #1
	ldmfd	sp!, {r4 - r11, pc}
ENDPROC(rib_power_off_cpu)

/* The processor starts here, at the real address and without page tables.
 * Palm's boot code does not set it up again, so this must. */
	.arm
ENTRY(rib_resume)
	ldr	r0, =0x4ffffff8			@ behind the logs: "wake"
	ldr	r1, =0x656b6177
	str	r1, [r0]
	mrc	p15, 0, r0, c0, c0, 0
	mov	r0, r0, lsr #24
	cmp	r0, #0x51			@ not in the emulator
	bne	1f
	bl	__cpu_early_init
	adr	r0, 2f
	ldr	r1, [r0]
	ldr	r1, [r0, r1]
	mcr	p15, 3, r1, c15, c0, 3		@ L2CR1
	isb
1:	b	cpu_resume_arm
	.ltorg
	.align	2
2:	.long	rib_l2cr1 - .
ENDPROC(rib_resume)

ENTRY(rib_save_l2cr1)
	mrc	p15, 3, r0, c15, c0, 3
	bx	lr
ENDPROC(rib_save_l2cr1)

	.data
	.align	2
ENTRY(rib_l2cr1)
	.long	0
