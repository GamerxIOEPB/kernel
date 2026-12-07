; Ring-3 entry and the architectural syscall gate.
;
; syscall_entry is reached through MSR_IA32_LSTAR. At entry:
;   rax = syscall number, rdi/rsi/rdx/r10/r8/r9 = arguments
;   rcx = user RIP, r11 = user RFLAGS, rsp = user stack
; The CPU has already disabled interrupts using MSR_IA32_FMASK.
;
; The frame built below has the same shape as struct exception_frame and
; struct syscall_frame, so C code can inspect it without a second layout.
;
; KPTI: this file lives in .entry.text, mapped into every process root. The
; syscall gate and the iretq paths switch CR3 only at the last possible
; moment. All C code, including syscall_dispatch(), runs on the kernel PML4.

BITS 64

%define PERCPU_KERNEL_CR3   24
%define PERCPU_USER_CR3     32
%define PERCPU_KPTI_ENTRIES 40
%define PERCPU_KPTI_RETURNS 48
%define PERCPU_KERNEL_FS_BASE 56
%define PERCPU_USER_FS_BASE   64

; Keep these in sync with enum stack_rotation_reason.
%define STACK_ROTATE_SYSCALL_ENTRY 1
%define STACK_ROTATE_SYSCALL_EXIT  2
%define STACK_ROTATE_INITIAL_ENTRY 5

section .entry.text progbits alloc exec nowrite align=16

extern syscall_dispatch
extern stack_protector_rotate_current
extern speculation_user_exit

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

    ; The user root is still active here. Switch to the full kernel root and
    ; account the transition before any C code can run. rax's user value is
    ; already on the stack.
    mov rax, [gs:PERCPU_KERNEL_CR3]
    mov cr3, rax
    lock inc qword [gs:PERCPU_KPTI_ENTRIES]

    ; Save the interrupted user TLS base and install the kernel stack-guard
    ; base before any instrumented C code can read %fs:0x28.
    mov ecx, 0xC0000100
    rdmsr
    shl rdx, 32
    or rax, rdx
    mov [gs:PERCPU_USER_FS_BASE], rax
    mov rax, [gs:PERCPU_KERNEL_FS_BASE]
    mov rdx, rax
    shr rdx, 32
    wrmsr

    ; No instrumented C frame is live at a ring-3 entry. Rotate the thread's
    ; TLS canary before the dispatcher creates its frame; r12 is saved in the
    ; syscall frame and free as scratch.
    mov r12, rsp
    and rsp, -16
    xor ebp, ebp
    mov edi, STACK_ROTATE_SYSCALL_ENTRY
    call stack_protector_rotate_current
    mov rsp, r12

    sti

    mov r12, rsp
    and rsp, -16
    xor ebp, ebp
    mov rdi, r12
    call syscall_dispatch
    mov rsp, r12

    ; The dispatcher and every instrumented caller have returned. Keep
    ; interrupts off and install a fresh guard before restoring user state.
    cli
    mov r12, rsp
    and rsp, -16
    xor ebp, ebp
    mov edi, STACK_ROTATE_SYSCALL_EXIT
    call stack_protector_rotate_current
    mov rsp, r12

    ; The last kernel operation before returning to ring 3 is the M32 buffer
    ; clear. It runs with the fresh guard installed and interrupts off.
    mov r12, rsp
    and rsp, -16
    xor ebp, ebp
    call speculation_user_exit
    mov rsp, r12

    pop r15
    pop r14
    pop r13
    pop r12
    pop r11

    ; r10 still holds the user's value on the stack, so it can be used as the
    ; CR3 scratch register. Restore the process root before the remaining
    ; pops and iretq; the kernel stack and this stub are mapped there.
    lock inc qword [gs:PERCPU_KPTI_RETURNS]
    mov r10, [gs:PERCPU_USER_CR3]
    mov cr3, r10

    ; Restore the thread's user TLS base immediately before iretq. rax, rcx,
    ; and rdx were saved in the frame and are popped below.
    mov ecx, 0xC0000100
    mov rax, [gs:PERCPU_USER_FS_BASE]
    mov rdx, rax
    shr rdx, 32
    wrmsr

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

    ; This path never returns to its C callers and still runs on the kernel
    ; root, so a fresh guard can be installed before the final iretq.
    cli
    mov r12, rsp
    and rsp, -16
    xor ebp, ebp
    mov edi, STACK_ROTATE_INITIAL_ENTRY
    call stack_protector_rotate_current
    mov rsp, r12

    mov r12, rsp
    and rsp, -16
    xor ebp, ebp
    call speculation_user_exit
    mov rsp, r12

    ; Install the new thread's user TLS base before iretq.
    mov ecx, 0xC0000100
    mov rax, [gs:PERCPU_USER_FS_BASE]
    mov rdx, rax
    shr rdx, 32
    wrmsr

    ; Park the destination root in r10 until the general registers have been
    ; zeroed; the scheduler published it in the per-CPU slot.
    mov r10, [gs:PERCPU_USER_CR3]

    xor eax, eax
    xor ebx, ebx
    xor ecx, ecx
    xor edx, edx
    xor esi, esi
    xor edi, edi
    xor ebp, ebp
    xor r8d, r8d
    xor r9d, r9d

    mov cr3, r10
    xor r10d, r10d
    xor r11d, r11d
    xor r12d, r12d
    xor r13d, r13d
    xor r14d, r14d
    xor r15d, r15d

    lock inc qword [gs:PERCPU_KPTI_RETURNS]

    cli
    swapgs
    iretq

global usermode_resume
; void usermode_resume(const struct syscall_frame *frame)
;
; Resume ring 3 from a saved syscall frame. The frame layout is the one
; documented in include/kernel/syscall.h; offsets are spelled out here so the
; assembly does not depend on a generated header. The source frame lives in
; kernel .bss and is not mapped in the process root, so it is copied to the
; kernel stack before CR3 changes.
usermode_resume:
    ; The caller's C frames are abandoned by iretq, so rotate the forked
    ; thread's own guard before building the resume frame. rbx holds the
    ; frame pointer across the call and is reloaded from the frame below.
    cli
    mov rbx, rdi
    sub rsp, 8
    xor ebp, ebp
    mov edi, STACK_ROTATE_INITIAL_ENTRY
    call stack_protector_rotate_current
    add rsp, 8

    mov r12, rsp
    and rsp, -16
    xor ebp, ebp
    call speculation_user_exit
    mov rsp, r12

    ; Install the new thread's user TLS base before touching the resume frame.
    mov ecx, 0xC0000100
    mov rax, [gs:PERCPU_USER_FS_BASE]
    mov rdx, rax
    shr rdx, 32
    wrmsr

    mov rdx, rbx

    mov ax, 0x1B
    mov ds, ax
    mov es, ax

    push qword [rdx + 168]      ; SS
    push qword [rdx + 160]      ; RSP
    push qword [rdx + 152]      ; RFLAGS
    push qword [rdx + 144]      ; CS
    push qword [rdx + 136]      ; RIP

    ; Copy user RAX and the destination root above the iret frame. [rsp] is
    ; the root, [rsp + 8] is user RAX; both are consumed before iretq.
    push qword [rdx + 112]      ; user RAX
    push qword [gs:PERCPU_USER_CR3]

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
    mov rdx, [rdx + 88]

    mov rax, [rsp]
    mov cr3, rax
    lock inc qword [gs:PERCPU_KPTI_RETURNS]
    mov rax, [rsp + 8]
    add rsp, 16

    cli
    swapgs
    iretq

section .note.GNU-stack noalloc noexec nowrite progbits
