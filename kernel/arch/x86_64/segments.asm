; Kernel-owned segmentation, IDT exception stubs, and test-only fault probes.
;
; The exception stubs normalize the CPU frame into one struct exception_frame
; layout: fifteen saved general-purpose registers, vector, error code, and the
; five values pushed by the CPU. Error-code exceptions must not push a dummy
; error word; the macros below encode that distinction.
;
; KPTI keeps every ring-0 path on the full kernel PML4. The stubs below are
; part of .entry.text, the only kernel text mapped into a process root. They
; save the CR3 they interrupted, switch to the kernel root before calling C,
; and restore the saved root immediately before returning to the interrupted
; context. An extra saved-CR3 slot sits directly below the exception frame,
; so it stays addressable after the process root is restored.

BITS 64

; Fixed struct percpu offsets read by the KPTI transition assembly. The C
; definitions are checked with _Static_assert in kernel/percpu.c.
%define PERCPU_KERNEL_CR3   24
%define PERCPU_USER_CR3     32
%define PERCPU_KPTI_ENTRIES 40
%define PERCPU_KPTI_RETURNS 48
%define PERCPU_KERNEL_FS_BASE 56
%define PERCPU_USER_FS_BASE   64

section .text

global gdt_load
; void gdt_load(const struct gdt_pointer *pointer, uint16_t tss_selector)
gdt_load:
    mov r11, rdi
    mov r10w, si

    ; In long mode loading a data selector into FS clears the hidden FS base.
    ; Save MSR_IA32_FS_BASE so the compiler stack guard at %fs:0x28 survives
    ; the selector reload below. R10 and R11 are caller-saved.
    mov ecx, 0xC0000100
    rdmsr
    shl rdx, 32
    or rax, rdx
    push rax

    lgdt [r11]

    push qword 0x08
    lea rax, [rel .reload_segments]
    push rax
    retfq

.reload_segments:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax

    ; Reinstall the FS base cleared by "mov fs, ax".
    pop rax
    mov rdx, rax
    shr rdx, 32
    mov ecx, 0xC0000100
    wrmsr

    mov si, r10w
    mov ax, si
    ltr ax
    ret

section .entry.text progbits alloc exec nowrite align=16

extern exception_dispatch
extern stack_protector_rotate_current
extern speculation_user_exit

; Keep these in sync with enum stack_rotation_reason.
%define STACK_ROTATE_IRQ_ENTRY 3
%define STACK_ROTATE_IRQ_EXIT  4

%macro ISR_NO_ERROR 1
global isr_%1
isr_%1:
    push qword 0
    push qword %1
    jmp isr_common
%endmacro

%macro ISR_ERROR 1
global isr_%1
isr_%1:
    push qword %1
    jmp isr_common
%endmacro

ISR_NO_ERROR 0
ISR_NO_ERROR 1
ISR_NO_ERROR 2
ISR_NO_ERROR 3
ISR_NO_ERROR 4
ISR_NO_ERROR 5
ISR_NO_ERROR 6
ISR_NO_ERROR 7
ISR_ERROR    8
ISR_NO_ERROR 9
ISR_ERROR    10
ISR_ERROR    11
ISR_ERROR    12
ISR_ERROR    13
ISR_ERROR    14
ISR_NO_ERROR 15
ISR_NO_ERROR 16
ISR_ERROR    17
ISR_NO_ERROR 18
ISR_NO_ERROR 19
ISR_NO_ERROR 20
ISR_ERROR    21
ISR_NO_ERROR 22
ISR_NO_ERROR 23
ISR_NO_ERROR 24
ISR_NO_ERROR 25
ISR_NO_ERROR 26
ISR_NO_ERROR 27
ISR_NO_ERROR 28
ISR_ERROR    29
ISR_ERROR    30
ISR_NO_ERROR 31

; Test-only vector 21 entry for the software "int $21" probe. A real #CP
; pushes an error code, while "int n" does not; this stub supplies a synthetic
; error code before the common frame so the C handler sees the normal layout.
global isr_test_cp
isr_test_cp:
    push qword 0
    push qword 21
    jmp isr_common

%assign vector 32
%rep 224
ISR_NO_ERROR vector
%assign vector vector + 1
%endrep

isr_common:
    cld

    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15

    ; Saved-CR3 slot directly below the C frame. Pushing it last keeps the
    ; frame pointer at rsp + 8 while leaving the value addressable after the
    ; process root is restored on the way out.
    push qword 0

    ; Slot + 15 GPRs + vector + error = CS at rsp + 152.
    mov rax, cr3
    mov [rsp], rax

    ; The CPU does not swap GS base for an interrupt. If the interrupted CS
    ; was a user selector, switch to the kernel per-CPU base before entering C.
    test byte [rsp + 152], 3
    jz .kernel_gs
    swapgs
    lock inc qword [gs:PERCPU_KPTI_ENTRIES]

    ; Save the interrupted user TLS base before any C code can use %fs for
    ; the kernel stack guard.
    mov ecx, 0xC0000100
    rdmsr
    shl rdx, 32
    or rax, rdx
    mov [gs:PERCPU_USER_FS_BASE], rax
    mov rax, [gs:PERCPU_KERNEL_FS_BASE]
    mov rdx, rax
    shr rdx, 32
    wrmsr
.kernel_gs:
    ; Always install the kernel root. A kernel-origin entry can interrupt the
    ; final part of a user return after the process root was already loaded;
    ; restoring the saved slot on the way out covers that window.
    mov rax, [gs:PERCPU_KERNEL_CR3]
    mov cr3, rax

    ; A user-origin entry has no live instrumented kernel frame yet. Rotate
    ; the thread guard before the C dispatcher starts; r12 is saved in the
    ; exception frame and free as scratch.
    test byte [rsp + 152], 3
    jz .no_user_entry_rotation
    mov r12, rsp
    sub rsp, 16
    and rsp, -16
    xor ebp, ebp
    mov edi, STACK_ROTATE_IRQ_ENTRY
    call stack_protector_rotate_current
    mov rsp, r12
.no_user_entry_rotation:

    lea r12, [rsp + 8]
    mov rsp, r12
    ; Keep the call's return address below the saved-CR3 slot. r12 can be
    ; 16-byte aligned, in which case a plain "and rsp, -16" would place the
    ; return address exactly on top of the slot.
    sub rsp, 16
    and rsp, -16
    xor ebp, ebp
    mov rdi, r12
    call exception_dispatch
    mov rsp, r12

    ; The dispatcher has returned. A CPL3 destination means every
    ; instrumented frame is gone, so keep interrupts off and rotate the
    ; thread guard before restoring the process root and user registers.
    test byte [rsp + 144], 3
    jz .no_user_exit_rotation
    cli
    mov r12, rsp
    sub rsp, 16
    and rsp, -16
    xor ebp, ebp
    mov edi, STACK_ROTATE_IRQ_EXIT
    call stack_protector_rotate_current
    mov rsp, r12

    ; M32 buffer clear immediately before this interrupt returns to ring 3.
    ; Keep the return address below the saved-CR3 slot at [rsp - 8], exactly
    ; as the rotation call above does.
    mov r12, rsp
    sub rsp, 16
    and rsp, -16
    xor ebp, ebp
    call speculation_user_exit
    mov rsp, r12
.no_user_exit_rotation:

    ; Restore the interrupted root. The saved value is directly below the
    ; frame at [rsp - 8]; rax's interrupted value is at [rsp] and is popped
    ; by the normal register restore below.
    mov rax, [rsp - 8]
    mov cr3, rax

    ; Restore the user TLS base only for a CPL3 destination. rax, rcx, and
    ; rdx are still saved in the frame and are popped below.
    test byte [rsp + 144], 3
    jz .no_user_fs_restore
    mov ecx, 0xC0000100
    mov rax, [gs:PERCPU_USER_FS_BASE]
    mov rdx, rax
    shr rdx, 32
    wrmsr
.no_user_fs_restore:

    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rbp
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax

    ; The saved-CR3 slot is now below rsp and is abandoned with the rest of
    ; the entry frame; iretq restores the interrupted stack pointer exactly.
    add rsp, 16

    ; iretq to CPL3 must leave the user GS base in place. Keep interrupts off
    ; across swapgs so no ring-0 handler can observe the user base by mistake.
    test byte [rsp + 8], 3
    jz .kernel_return
    lock inc qword [gs:PERCPU_KPTI_RETURNS]
    cli
    swapgs
.kernel_return:
    iretq

section .text

; Test-only fault helpers. exception_probe_arm() points the faulting frame at
; exc_probe_resume, which returns to the C caller after the handler restores
; the interrupted stack. This avoids instruction-length decoding in the probe
; path while every tested fault still goes through the real IDT entry.
global exc_probe_breakpoint
exc_probe_breakpoint:
    int3
    ret

global exc_probe_ud2
exc_probe_ud2:
    ud2
    ret

global exc_probe_general_protection
exc_probe_general_protection:
    mov ax, 0x28
    mov ds, ax
    ret

global exc_probe_read
exc_probe_read:
    mov rax, [rdi]
    ret

; void exc_probe_write(volatile void *address, uint64_t value)
global exc_probe_write
exc_probe_write:
    mov [rdi], rsi
    ret

; void exc_probe_execute(void *address)
; The call leaves a return address so exc_probe_resume can return to C.
; notrack suppresses the CET-IBT check on the deliberately invalid target:
; the probe must raise the fault being tested (for example a page fault),
; not a #CP caused by the probe mechanism itself.
global exc_probe_execute
exc_probe_execute:
    notrack call rdi
    ret

global exc_probe_resume
exc_probe_resume:
    ret

section .rodata
global isr_stub_table
isr_stub_table:
%assign vector 0
%rep 256
    dq isr_%+vector
%assign vector vector + 1
%endrep

section .note.GNU-stack noalloc noexec nowrite progbits
