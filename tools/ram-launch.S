/* ARM EABI. Run inside a fresh tmpfs chroot, without webOS credentials.
 * argv[1] is the absolute Android executable. No shell, no init or reboot. */
.syntax unified
.arm
.global _start
.text
_start:
    ldr r4, [sp]
    cmp r4, #2
    blo fail
    add r5, sp, #8
    add r6, r5, r4, lsl #2
    mov r0, #0
    mov r1, #0
    mov r7, #206  /* setgroups32 */
    svc 0
    cmp r0, #0
    bne fail
    ldr r0, =65534
    mov r7, #214  /* setgid32 */
    svc 0
    cmp r0, #0
    bne fail
    ldr r0, =65534
    mov r7, #213  /* setuid32 */
    svc 0
    cmp r0, #0
    bne fail
    ldr r0, [r5]
    mov r1, r5
    mov r2, r6
    mov r7, #11   /* execve */
    svc 0
fail:
    mov r0, #125
    mov r7, #1
    svc 0
.section .note.GNU-stack,"",%progbits
