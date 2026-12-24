.syntax unified
.arch armv7-a
.arm
.section .text.crt0,"ax"
.global plugin_start
plugin_start:
    .word 0
    .word plugin_mod0-plugin_start
    .space 0x78
.section .rodata.mod0,"a"
.global plugin_mod0
.hidden plugin_mod0
plugin_mod0:
    .ascii "MOD0"
    .word __dynamic_start__-plugin_mod0
    .word __bss_start__-plugin_mod0
    .word __bss_end__-plugin_mod0
    .word 0
    .word 0
    .word plugin_module_runtime-plugin_mod0
.section .bss,"aw",%nobits
.balign 4
.global plugin_module_runtime
.hidden plugin_module_runtime
plugin_module_runtime:
    .space 0xd0
.text
.global sync_code
.hidden sync_code
sync_code:
    push {r4, lr}
    mov r2, r0
    mov r3, #0
    movw r0, #0x8001
    movt r0, #0xffff
    mov r1, #8
    mov r4, #0
    svc 0x5f
    dsb sy
    isb
    pop {r4, pc}
.global init
.global fini
init:
fini:
    bx lr
.section .note.GNU-stack,"",%progbits
