; Application-processor entry point for the Limine MP protocol.
;
; Limine calls this symbol on each released AP with a pointer to that AP's
; limine_mp_info record in RDI, on a bootloader-owned stack, and while the
; bootloader page tables are still active. The kernel publishes a pointer to
; struct ap_bootstrap in limine_mp_info.extra_argument (offset 24).
;
; struct ap_bootstrap layout is fixed by include/kernel/smp.h:
;   0  uint64_t stack_top
;   8  uint64_t cr3
;  16  uint32_t cpu_index
;  20  uint32_t lapic_id
;
; The stack and CR3 must be installed before any kernel virtual address outside
; the bootloader's own mappings is touched. CR4.PGE is toggled around the CR3
; load so global entries from the bootloader tables cannot survive the switch.

BITS 64

section .text

global ap_entry
extern ap_main

ap_entry:
    cli
    cld

    mov rax, [rdi + 24]       ; struct ap_bootstrap *
    mov rdx, [rax + 0]        ; stack_top
    mov rcx, [rax + 8]        ; cr3

    mov r8, cr4
    mov r9, r8
    and r8, ~(1 << 7)         ; clear CR4.PGE
    mov cr4, r8
    mov cr3, rcx
    mov cr4, r9               ; restore CR4.PGE

    mov rsp, rdx
    xor ebp, ebp
    mov rdi, rax
    call ap_main

.hang:
    cli
    hlt
    jmp .hang

section .note.GNU-stack noalloc noexec nowrite progbits
