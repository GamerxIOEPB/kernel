; M19 live-patch targets.
;
; Each target starts with the five-byte architectural NOP. The live-patch
; tests replace that sled with a relative JMP and restore it on rollback.
; The original bodies are deliberately trivial so the observable difference
; between the original and replacement paths is unambiguous.

BITS 64

section .text

global m19_livepatch_target_a
align 16
m19_livepatch_target_a:
    db 0x0f, 0x1f, 0x44, 0x00, 0x00
    lea rax, [rdi + 1]
    ret

global m19_livepatch_target_b
align 16
m19_livepatch_target_b:
    db 0x0f, 0x1f, 0x44, 0x00, 0x00
    lea rax, [rdi + 2]
    ret
