; Kernel-owned segmentation, IDT exception stubs, and test-only fault probes.
;
; The exception stubs normalize the CPU frame into one struct exception_frame
; layout: fifteen saved general-purpose registers, vector, error code, and the
; five values pushed by the CPU. Error-code exceptions must not push a dummy
; error word; the macros below encode that distinction.

BITS 64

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

extern exception_dispatch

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

    ; The CPU does not swap GS base for an interrupt. If the interrupted CS
    ; was a user selector, switch to the kernel per-CPU base before entering C.
    test byte [rsp + 144], 3
    jz .kernel_gs
    swapgs
.kernel_gs:

    mov r12, rsp
    and rsp, -16
    xor ebp, ebp
    mov rdi, r12
    call exception_dispatch
    mov rsp, r12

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

    add rsp, 16

    ; iretq to CPL3 must leave the user GS base in place. Keep interrupts off
    ; across swapgs so no ring-0 handler can observe the user base by mistake.
    test byte [rsp + 8], 3
    jz .kernel_return
    cli
    swapgs
.kernel_return:
    iretq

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
global exc_probe_execute
exc_probe_execute:
    call rdi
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
