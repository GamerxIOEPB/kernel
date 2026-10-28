; Ring-3 entry and the architectural syscall gate.
;
; syscall_entry is reached through MSR_IA32_LSTAR. At entry:
;   rax = syscall number, rdi/rsi/rdx/r10/r8/r9 = arguments
;   rcx = user RIP, r11 = user RFLAGS, rsp = user stack
; The CPU has already disabled interrupts using MSR_IA32_FMASK.
;
; The frame built below has the same shape as struct exception_frame and
; struct syscall_frame, so C code can inspect it without a second layout.

BITS 64

section .text

extern syscall_dispatch

global syscall_entry
syscall_entry:
    swapgs
    mov [gs:16], rsp
    mov rsp, [gs:8]

    push qword 0x1B             ; user SS
    push qword [gs:16]          ; user RSP
    push r11                    ; user RFLAGS
    push qword 0x23             ; user CS
    push rcx                    ; user RIP
    push qword 0               ; error code
    push qword 0               ; vector

    ; Match isr_common and struct syscall_frame: rax is pushed first (highest
    ; address) and r15 last, so r15 lands at offset zero of the frame.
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

    sti

    mov r12, rsp
    and rsp, -16
    xor ebp, ebp
    mov rdi, r12
    call syscall_dispatch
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

    ; swapgs and iretq form one indivisible return sequence. Interrupts are
    ; kept off until iretq restores the user's RFLAGS.
    cli
    swapgs
    iretq

global usermode_enter
; void usermode_enter(uint64_t entry, uint64_t stack_pointer)
usermode_enter:
    mov rdx, rdi
    mov rcx, rsi

    mov ax, 0x1B
    mov ds, ax
    mov es, ax

    push qword 0x1B             ; SS
    push rcx                    ; RSP
    push qword 0x202            ; RFLAGS: IF=1, all other control flags clear
    push qword 0x23             ; CS
    push rdx                    ; RIP

    xor eax, eax
    xor ebx, ebx
    xor ecx, ecx
    xor edx, edx
    xor esi, esi
    xor edi, edi
    xor ebp, ebp
    xor r8d, r8d
    xor r9d, r9d
    xor r10d, r10d
    xor r11d, r11d
    xor r12d, r12d
    xor r13d, r13d
    xor r14d, r14d
    xor r15d, r15d

    cli
    swapgs
    iretq

global usermode_resume
; void usermode_resume(const struct syscall_frame *frame)
;
; Resume ring 3 from a saved syscall frame. The frame layout is the one
; documented in include/kernel/syscall.h; offsets are spelled out here so the
; assembly does not depend on a generated header.
usermode_resume:
    mov rdx, rdi

    mov ax, 0x1B
    mov ds, ax
    mov es, ax

    push qword [rdx + 168]      ; SS
    push qword [rdx + 160]      ; RSP
    push qword [rdx + 152]      ; RFLAGS
    push qword [rdx + 144]      ; CS
    push qword [rdx + 136]      ; RIP

    mov r15, [rdx + 0]
    mov r14, [rdx + 8]
    mov r13, [rdx + 16]
    mov r12, [rdx + 24]
    mov r11, [rdx + 32]
    mov r10, [rdx + 40]
    mov r9,  [rdx + 48]
    mov r8,  [rdx + 56]
    mov rbp, [rdx + 64]
    mov rdi, [rdx + 72]
    mov rsi, [rdx + 80]
    mov rcx, [rdx + 96]
    mov rbx, [rdx + 104]
    mov rax, [rdx + 112]
    mov rdx, [rdx + 88]

    cli
    swapgs
    iretq

section .note.GNU-stack noalloc noexec nowrite progbits
