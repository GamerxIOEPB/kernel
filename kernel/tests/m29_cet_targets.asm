; M29 CET/IBT probe targets.
;
; m29_ibt_target_valid starts with the architectural ENDBR64 marker so an
; indirect branch to it is legal while supervisor IBT is active. The invalid
; target deliberately omits the marker; the kernel test arms a #CP probe
; before dispatching to it and expects vector 21 with the ENDBR cause when
; CPUID reports CET-IBT. On CPUs without IBT the dispatch simply executes the
; target body, which proves the fallback path is unchanged.

BITS 64

section .text

global m29_ibt_target_valid
align 16
m29_ibt_target_valid:
    endbr64
    lea rax, [rdi + 1]
    ret

global m29_ibt_target_invalid
align 16
m29_ibt_target_invalid:
    lea rax, [rdi + 2]
    ret

; uint64_t m29_ibt_dispatch(void *target, uint64_t argument)
; Tail-jump through an indirect branch so the CET-IBT check applies to the
; destination, not to this dispatcher.
global m29_ibt_dispatch
align 16
m29_ibt_dispatch:
    endbr64
    mov rax, rdi
    mov rdi, rsi
    jmp rax

section .note.GNU-stack noalloc noexec nowrite progbits
