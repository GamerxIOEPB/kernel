; Compiler stack-canary failure entry.
;
; GCC emits `call __stack_chk_fail` from an instrumented epilogue. This stub
; tail-jumps to the C handler so the return address captured there is the
; instrumented caller (which may live in a loadable module), not this stub.
; stack_protector_fail() is compiled with the stack protector disabled.

BITS 64

section .text

global __stack_chk_fail
extern stack_protector_fail

__stack_chk_fail:
    jmp stack_protector_fail

section .note.GNU-stack noalloc noexec nowrite progbits
