; Kernel thread context switch and initial-thread trampoline.
;
; context_switch(uint64_t *old_rsp, uint64_t new_rsp) saves the callee-saved
; registers plus RFLAGS on the current stack, publishes that stack pointer, then
; installs the next stack pointer and restores the same frame. A brand-new
; thread's stack is prepared by sched.c with the layout documented below.
;
; Saved frame at the lowest address (what `mov [rdi], rsp` stores):
;   +0   RFLAGS
;   +8   R15
;   +16  R14
;   +24  R13
;   +32  R12   (initial threads carry the struct thread pointer here)
;   +40  RBX
;   +48  RBP
;   +56  return address (initial threads return to thread_entry_trampoline)

BITS 64

section .text

global context_switch
context_switch:
    push rbp
    push rbx
    push r12
    push r13
    push r14
    push r15
    pushfq

    mov [rdi], rsp
    mov rsp, rsi

    popfq
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

global thread_entry_trampoline
extern sched_thread_bootstrap
thread_entry_trampoline:
    mov rdi, r12
    xor ebp, ebp
    call sched_thread_bootstrap

.hang:
    cli
    hlt
    jmp .hang

section .note.GNU-stack noalloc noexec nowrite progbits
