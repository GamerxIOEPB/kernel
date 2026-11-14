; M33 CFI negative fixtures.
;
; These functions intentionally do not start with ENDBR64. The CFI registry
; must refuse to register them, demonstrating that the type registry does not
; weaken the architectural IBT text-marker requirement.

BITS 64

section .text

global m33_unmarked_target
align 16
m33_unmarked_target:
    mov rax, rdi
    inc rax
    ret
