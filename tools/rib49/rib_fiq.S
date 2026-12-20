/*
 * The watchdog of the Palm Pre 3 barked: nothing has fed it for too long.
 *
 * Runs as a fast interrupt, so it also gets through when the kernel hangs with
 * interrupts switched off. Notes where that was and has the modem restart the
 * phone, which works without any other part of the kernel. Copied into the
 * vector page, so it must not refer to other code.
 *
 * r8 shared memory, r9 GCC, r10 PCOM_RESET_CHIP, r11 restart reason, r12 note
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#include <linux/linkage.h>

	.text
	.align	2
ENTRY(rib_fiq_start)
	str	lr, [r12, #4]
	mrs	lr, spsr
	str	lr, [r12, #8]
	ldr	lr, =0x21514946		@ "FIQ!"
	str	lr, [r12]
	str	r11, [r8, #0x8]
	mov	lr, #0
	str	lr, [r8, #0xc]
	str	r10, [r8]
	dsb
	mov	lr, #1 << 6
	str	lr, [r9, #8]
	dsb
1:	b	1b
	.ltorg
ENTRY(rib_fiq_end)

	.section .note.GNU-stack,"",%progbits
