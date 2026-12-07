#ifndef KERNEL_SYSCALL_H
#define KERNEL_SYSCALL_H

#include <stdbool.h>
#include <stdint.h>

#include <kernel/compiler.h>

/*
 * The saved register frame built by kernel/arch/x86_64/usermode.asm. Its
 * layout deliberately matches struct exception_frame: fifteen GPRs, vector,
 * error code, and the five iretq slots.
 */
struct syscall_frame {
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

struct syscall_stats {
    uint64_t calls;
    uint64_t writes;
    uint64_t exits;
    uint64_t getpid;
    uint64_t yields;
    uint64_t gettid;
    uint64_t mmaps;
    uint64_t munmaps;
    uint64_t mprotects;
    uint64_t forks;
    uint64_t execs;
    uint64_t waits;
    uint64_t memfds;
    uint64_t reads;
    uint64_t seeks;
    uint64_t closes;
    uint64_t file_writes;
    uint64_t unknown;
    uint64_t opens;
    uint64_t mkdirs;
    uint64_t rmdirs;
    uint64_t unlinks;
    uint64_t renames;
    uint64_t truncates;
    uint64_t getdents;
    uint64_t stats;
    uint64_t fsyncs;
    uint64_t chmods;
    uint64_t mounts;
    uint64_t umounts;
    uint64_t sockets;
    uint64_t binds;
    uint64_t connects;
    uint64_t cfi_denials;
    uint64_t listens;
    uint64_t accepts;
    uint64_t sendtos;
    uint64_t recvfroms;
    uint64_t sends;
    uint64_t recvs;
    uint64_t unshares;
    uint64_t sethostname;
    uint64_t gethostname;
    uint64_t setdomainname;
    uint64_t getdomainname;
    uint64_t getuid;
    uint64_t getgid;
    uint64_t setuid;
    uint64_t setgid;
    uint64_t getppid;
    uint64_t nsgetid;
    uint64_t msgget;
    uint64_t msgsnd;
    uint64_t msgrcv;
    uint64_t msgctl;
    uint64_t schedsets;
    uint64_t schedgets;
    uint64_t tracectls;
    uint64_t tracereads;
    uint64_t container_creates;
    uint64_t container_enters;
    uint64_t container_infos;
    uint64_t container_limits;
    uint64_t container_destroys;
    uint64_t seccomps;
    uint64_t capgets;
    uint64_t chroots;
    uint64_t container_rootfs;
    uint64_t audit_infos;
    uint64_t audit_reads;
    uint64_t audit_denials;
    uint64_t audit_syncs;
    uint64_t audit_streams;
    uint64_t lockdown_gets;
    uint64_t lockdown_sets;
    uint64_t lockdown_denials;
    uint64_t spec_infos;
    uint64_t spec_controls;
};

bool syscall_init(void);
bool syscall_init_cpu(void);
void syscall_report(void);
void syscall_dispatch(struct syscall_frame *frame);
/* Frame of the syscall currently executing on this CPU, or NULL. */
struct syscall_frame *syscall_active_frame(void);
uint64_t syscall_nospec_masks(void);

uint32_t syscall_count(void);
bool syscall_is_valid(uint64_t number);
const char *syscall_name(uint64_t number);
/* Internal CFI/test accessor: handler address, or 0 for an invalid number. */
uint64_t syscall_handler_address(uint64_t number);
long syscall_invoke(uint64_t number, uint64_t arg1, uint64_t arg2,
                    uint64_t arg3, uint64_t arg4, uint64_t arg5,
                    uint64_t arg6);
const struct syscall_stats *syscall_get_stats(void);

#if CONFIG_SELFTEST
/* Simulate a non-admin caller for privilege-gate tests. */
void syscall_test_set_admin_denied(bool denied);
#endif

#endif /* KERNEL_SYSCALL_H */
