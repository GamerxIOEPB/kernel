; M40 return-stack-buffer fill sequence.
;
; The sequence executes a bounded number of architectural calls without
; matching returns, then discards the pushed return addresses and returns to
; the caller. On CPUs that predict returns with an RSB, each call overwrites
; the oldest speculative entry with an address inside this routine, so a
; later return cannot be steered into an attacker-chosen target.
;
; The fill count is fixed at 32, the architectural minimum commonly used for
; this pattern. This code does not read or claim a hardware RSB depth; the
; self-test and host audit verify the shape and the call sites, not the
; microarchitectural state.
;
; The function is a direct-call target, so it does not need an ENDBR64
; prologue for supervisor CET-IBT. It clobbers only RCX and flags.

BITS 64

section .text

global __rsb_fill
global __rsb_fill_end

__rsb_fill:
    mov ecx, 32
.loop:
    call .pause
.pause:
    pause
    lfence
    dec ecx
    jnz .loop
    add rsp, 32 * 8
    ret
__rsb_fill_end:

section .note.GNU-stack noalloc noexec nowrite progbits
