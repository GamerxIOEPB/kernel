; M18 VMX launch trampoline and tiny 64-bit guests.
;
; The guest images are copied into guest physical page 0 and executed with
; identity guest paging. They use only RIP-relative references so the copied
; bytes do not depend on their kernel link address.

BITS 64

%define VMCS_HOST_RSP    0x6C14
%define VMCS_HOST_RIP    0x6C16
%define VMCS_EXIT_REASON 0x4402
%define VMCS_EXIT_QUAL   0x6400
%define VMCS_GUEST_PHYS  0x2400
%define VMCS_INSN_ERROR  0x4400

section .text

; long vmx_launch(struct vmx_launch_context *context);
;   context + 0   exit reason
;   context + 8   exit qualification
;   context + 16  guest physical address
;   context + 24  VM-instruction error
;   context + 32  RFLAGS immediately after VMLAUNCH
;
; Returns 0 in all normal cases; the caller inspects RFLAGS and the VMCS
; fields to distinguish a successful VM exit from a VM-instruction failure.
global vmx_launch
vmx_launch:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13

    mov r12, rdi

    mov rcx, VMCS_HOST_RSP
    mov rax, rsp
    vmwrite rcx, rax

    lea rax, [rel .Lafter_launch]
    mov rcx, VMCS_HOST_RIP
    vmwrite rcx, rax

    ; Clear CF so a VMfailInvalid result is unambiguous; successful VM
    ; entry does not modify CF and VMfailValid reports through ZF instead.
    clc
    vmlaunch

.Lafter_launch:
    pushfq
    pop rbx
    mov [r12 + 32], rbx

    mov rcx, VMCS_EXIT_REASON
    vmread rax, rcx
    mov [r12 + 0], rax

    mov rcx, VMCS_EXIT_QUAL
    vmread rax, rcx
    mov [r12 + 8], rax

    mov rcx, VMCS_GUEST_PHYS
    vmread rax, rcx
    mov [r12 + 16], rax

    mov rcx, VMCS_INSN_ERROR
    vmread rax, rcx
    mov [r12 + 24], rax

    xor eax, eax
    pop r13
    pop r12
    pop rbx
    leave
    ret

; Guest 0: write the M18 marker/version and halt (HLT exit, reason 12).
global vmx_guest_hlt_start
global vmx_guest_hlt_end
vmx_guest_hlt_start:
    mov dword [abs 0x110], 0x4d31384d
    mov dword [abs 0x114], 0x00000001
    hlt
vmx_guest_hlt_end:

; Guest 1: write the marker, then read an EPT-unmapped guest page (reason 48).
global vmx_guest_ept_start
global vmx_guest_ept_end
vmx_guest_ept_start:
    mov dword [abs 0x110], 0x4d31384d
    mov dword [abs 0x114], 0x00000002
    mov eax, [abs 0x100000]
    hlt
vmx_guest_ept_end:

; Guest 2: write the marker and issue VMCALL (reason 18).
global vmx_guest_vmcall_start
global vmx_guest_vmcall_end
vmx_guest_vmcall_start:
    mov dword [abs 0x110], 0x4d31384d
    mov dword [abs 0x114], 0x00000003
    vmcall
    hlt
vmx_guest_vmcall_end:
