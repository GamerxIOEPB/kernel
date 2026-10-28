; Userland entry. The kernel enters here with the SysV process stack:
;   [rsp]     argc
;   [rsp+8]   argv[0]
;   ...
; It calls user_start_c(argc, argv), which never returns.

BITS 64

section .text.start

global _start
extern user_start_c

_start:
    xor ebp, ebp
    mov rdi, [rsp]
    lea rsi, [rsp + 8]
    and rsp, -16
    call user_start_c
    ud2

section .note.GNU-stack noalloc noexec nowrite progbits
