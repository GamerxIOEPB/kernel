; Guarded module-call entry and recovery resume stub.
;
; int kmod_recovery_enter(struct kmod_recovery *recovery)
;
; Saves the caller's stack pointer, callee-saved registers, and RFLAGS in the
; structure. The exception path rewrites the faulting frame to resume at
; kmod_recovery_resume with the saved registers restored. The resume stub then
; switches back to the saved stack, re-pushes the original return address, and
; returns 1 from the original call.
;
; The return address must be saved separately: the module call made after
; kmod_recovery_enter returns reuses the stack slot that held it.
;
; The structure offsets must match include/kernel/module_loader.h.

BITS 64

section .text

global kmod_recovery_enter
kmod_recovery_enter:
    mov rax, [rsp]
    mov [rel kmod_recovery_saved_ret], rax
    lea rax, [rsp + 8]
    mov [rel kmod_recovery_saved_rsp], rax
    mov [rdi + 0], rax
    mov [rdi + 8], rbp
    mov [rdi + 16], rbx
    mov [rdi + 24], r12
    mov [rdi + 32], r13
    mov [rdi + 40], r14
    mov [rdi + 48], r15
    pushfq
    pop rax
    mov [rdi + 56], rax
    xor eax, eax
    ret

global kmod_recovery_resume
kmod_recovery_resume:
    mov rsp, [rel kmod_recovery_saved_rsp]
    mov rax, [rel kmod_recovery_saved_ret]
    push rax
    mov eax, 1
    ret

section .bss
global kmod_recovery_saved_rsp
kmod_recovery_saved_rsp: resq 1
global kmod_recovery_saved_ret
kmod_recovery_saved_ret: resq 1

section .note.GNU-stack noalloc noexec nowrite progbits
