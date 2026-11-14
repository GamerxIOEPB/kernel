; M32 retpoline thunks.
;
; GCC emits a direct call to one of these symbols for every indirect branch
; when the kernel is built with -mindirect-branch=thunk-extern and
; -mindirect-branch-register. The call captures the target address in the
; return-address slot, then returns into the speculation trap instead of
; following the attacker-controlled target. The final mov/ret replaces the
; trap return address with the real target, so the branch predictor cannot
; train on the target itself.
;
; These symbols are global and part of the kernel text. Modules are compiled
; with -mindirect-branch=thunk-inline so they do not depend on the whitelist
; export table.

BITS 64

section .text

%macro RETPOLINE_THUNK 2
global %1
%1:
    call %%capture
%%trap:
    pause
    lfence
    jmp %%trap
%%capture:
    mov [rsp], %2
    ret
%endmacro

RETPOLINE_THUNK __x86_indirect_thunk_rax, rax
RETPOLINE_THUNK __x86_indirect_thunk_rbx, rbx
RETPOLINE_THUNK __x86_indirect_thunk_rcx, rcx
RETPOLINE_THUNK __x86_indirect_thunk_rdx, rdx
RETPOLINE_THUNK __x86_indirect_thunk_rsi, rsi
RETPOLINE_THUNK __x86_indirect_thunk_rdi, rdi
RETPOLINE_THUNK __x86_indirect_thunk_rbp, rbp
RETPOLINE_THUNK __x86_indirect_thunk_r8, r8
RETPOLINE_THUNK __x86_indirect_thunk_r9, r9
RETPOLINE_THUNK __x86_indirect_thunk_r10, r10
RETPOLINE_THUNK __x86_indirect_thunk_r11, r11
RETPOLINE_THUNK __x86_indirect_thunk_r12, r12
RETPOLINE_THUNK __x86_indirect_thunk_r13, r13
RETPOLINE_THUNK __x86_indirect_thunk_r14, r14
RETPOLINE_THUNK __x86_indirect_thunk_r15, r15

section .note.GNU-stack noalloc noexec nowrite progbits
