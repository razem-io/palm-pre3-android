/* ARM EABI. Only PID 1 can issue the restart. No mounts or storage I/O. */
#define STR1(x) #x
#define STR(x) STR1(x)
.syntax unified
.arm
.global _start
.text
_start:
    mov r7, #20              @ getpid
    svc #0
    cmp r0, #1
    bne fail
    mov r0, #1
    adr r1, ready
    mov r2, #(end-ready)
    mov r7, #4               @ write to inherited console
    svc #0
    adr r0, delay
    mov r1, #0
    mov r7, #162             @ nanosleep
    svc #0
    ldr r0, =0xfee1dead
    ldr r1, =0x28121969
    ldr r2, =0x01234567      @ LINUX_REBOOT_CMD_RESTART
    mov r3, #0
    mov r7, #88
    svc #0
fail:
    mov r0, #1
    mov r7, #1
    svc #0
.align 2
delay: .word DELAY,0
ready: .ascii "PRE3_MINI_PID1 restart in " STR(DELAY) "s\n"
end:
