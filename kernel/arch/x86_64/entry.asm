; Freestanding x86-64 entry point for the Limine protocol.
;
; Limine enters the executable in long mode with a bootloader-owned stack, but
; that stack lives in bootloader-reclaimable memory. M0 switches immediately to
; a kernel-owned stack in .bss so later memory reclamation cannot invalidate it.

BITS 64

section .text
global _start
extern kmain
extern kernel_stack_top

_start:
    cli
    cld

    lea rsp, [rel kernel_stack_top]
    xor ebp, ebp

    ; rsp is 16-byte aligned before the call, so kmain sees the SysV ABI
    ; required rsp % 16 == 8 on function entry.
    call kmain

.hang:
    cli
    hlt
    jmp .hang

section .bss
; A dedicated unmapped page immediately below the stack catches overflow.
align 4096
global kernel_stack_guard
kernel_stack_guard:
    resb 4096
global kernel_stack_bottom
kernel_stack_bottom:
    resb 65536
align 16
global kernel_stack_top
kernel_stack_top:

; Mark the stack non-executable for linkers that inspect this note.
section .note.GNU-stack noalloc noexec nowrite progbits
