#ifndef KERNEL_EXCEPTIONS_H
#define KERNEL_EXCEPTIONS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/compiler.h>

enum cpu_exception {
    EXC_DIVIDE_ERROR = 0,
    EXC_DEBUG = 1,
    EXC_NMI = 2,
    EXC_BREAKPOINT = 3,
    EXC_OVERFLOW = 4,
    EXC_BOUND_RANGE = 5,
    EXC_INVALID_OPCODE = 6,
    EXC_DEVICE_NOT_AVAILABLE = 7,
    EXC_DOUBLE_FAULT = 8,
    EXC_COPROCESSOR_SEGMENT = 9,
    EXC_INVALID_TSS = 10,
    EXC_SEGMENT_NOT_PRESENT = 11,
    EXC_STACK_SEGMENT = 12,
    EXC_GENERAL_PROTECTION = 13,
    EXC_PAGE_FAULT = 14,
    EXC_RESERVED_15 = 15,
    EXC_X87_FLOATING_POINT = 16,
    EXC_ALIGNMENT_CHECK = 17,
    EXC_MACHINE_CHECK = 18,
    EXC_SIMD_FLOATING_POINT = 19,
    EXC_VIRTUALIZATION = 20,
    EXC_CONTROL_PROTECTION = 21,
    EXC_RESERVED_22 = 22,
    EXC_RESERVED_23 = 23,
    EXC_RESERVED_24 = 24,
    EXC_RESERVED_25 = 25,
    EXC_RESERVED_26 = 26,
    EXC_RESERVED_27 = 27,
    EXC_HYPERVISOR_INJECTION = 28,
    EXC_VMM_COMMUNICATION = 29,
    EXC_SECURITY = 30,
    EXC_RESERVED_31 = 31,
};

struct exception_frame {
    uint64_t r15;
    uint64_t r14;
    uint64_t r13;
    uint64_t r12;
    uint64_t r11;
    uint64_t r10;
    uint64_t r9;
    uint64_t r8;
    uint64_t rbp;
    uint64_t rdi;
    uint64_t rsi;
    uint64_t rdx;
    uint64_t rcx;
    uint64_t rbx;
    uint64_t rax;
    uint64_t vector;
    uint64_t error_code;
    uint64_t rip;
    uint64_t cs;
    uint64_t rflags;
    uint64_t rsp;
    uint64_t ss;
};

struct page_fault_error {
    uint64_t raw;
    bool present;
    bool write;
    bool user;
    bool reserved;
    bool instruction;
    bool protection_key;
    bool shadow_stack;
    bool sgx;
};

struct exception_record {
    bool valid;
    uint64_t vector;
    uint64_t error_code;
    uint64_t rip;
    uint64_t cs;
    uint64_t rflags;
    uint64_t rsp;
    uint64_t ss;
    uint64_t cr2;
    uint64_t cr3;
    uint64_t rax;
    uint64_t rbx;
    uint64_t rcx;
    uint64_t rdx;
};

const char *exception_name(uint64_t vector);
bool exception_has_error_code(uint64_t vector);
bool page_fault_decode(uint64_t error_code, struct page_fault_error *decoded);
void page_fault_format(uint64_t error_code, char *buffer, size_t size);

void exception_dispatch(struct exception_frame *frame);

/*
 * Test-only probes. Arm exactly one expected vector, execute a helper, then
 * disarm. The handler records the real frame and resumes at a controlled
 * return stub. A mismatched exception is fatal.
 */
void exception_probe_arm(uint64_t expected_vector, struct exception_record *record);
void exception_probe_disarm(void);

void exc_probe_breakpoint(void);
void exc_probe_ud2(void);
void exc_probe_general_protection(void);
uint64_t exc_probe_read(const volatile uint64_t *address);
void exc_probe_write(volatile void *address, uint64_t value);
void exc_probe_execute(void *address);
void exc_probe_resume(void);

#endif /* KERNEL_EXCEPTIONS_H */
