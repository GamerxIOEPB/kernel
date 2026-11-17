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
;  24  uint64_t fs_base
;  32  uint64_t gs_base
;
; The stack, CR3, and FS base must be installed before any kernel C code runs.
; CR4.PGE is toggled around the CR3 load so global entries from the bootloader
; tables cannot survive the switch. The FS base points at the per-CPU stack
; guard page so the first instrumented C function reads a valid canary.

BITS 64

section .text

global ap_entry
extern ap_main

ap_entry:
    cli
    cld

    mov r11, [rdi + 24]       ; struct ap_bootstrap *
    mov rdx, [r11 + 0]        ; stack_top
    mov rcx, [r11 + 8]        ; cr3

    mov r8, cr4
    mov r9, r8
    and r8, ~(1 << 7)         ; clear CR4.PGE
    mov cr4, r8
    mov cr3, rcx
    mov cr4, r9               ; restore CR4.PGE

    mov rsp, rdx
    xor ebp, ebp

    ; Program MSR_IA32_GS_BASE = &percpu[cpu] before the first instrumented C
    ; function. The entry instrumentation callback reads %gs:0.
    mov rax, [r11 + 32]
    mov rcx, 0xC0000101
    mov rdx, rax
    shr rdx, 32
    wrmsr

    ; Program MSR_IA32_FS_BASE = fs_base. The value was computed by the BSP as
    ; &percpu[cpu].stack_guard - 0x28 before this CPU was released.
    mov rax, [r11 + 24]
    mov rcx, 0xC0000100
    mov rdx, rax
    shr rdx, 32
    wrmsr

    mov rdi, r11
    call ap_main

.hang:
    cli
    hlt
    jmp .hang

section .note.GNU-stack noalloc noexec nowrite progbits
