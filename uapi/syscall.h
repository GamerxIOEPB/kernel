#ifndef UAPI_SYSCALL_H
#define UAPI_SYSCALL_H

#include <stdint.h>

/*
 * Stable syscall ABI shared by the kernel and the separate userland build.
 *
 * This is deliberately not the Linux ABI. Syscall numbers, register usage, and
 * error values are this kernel's own contract. Both sides include this file;
 * neither side includes the other's implementation headers.
 *
 * Calling convention (x86-64):
 *   rax = syscall number
 *   rdi, rsi, rdx, r10, r8, r9 = arguments 1-6
 *   rax = return value; negative values are -UAPI_E*
 *   rcx and r11 are clobbered by the syscall instruction
 */

#define UAPI_SYS_WRITE        1u
#define UAPI_SYS_EXIT         2u
#define UAPI_SYS_GETPID       3u
#define UAPI_SYS_YIELD        4u
#define UAPI_SYS_GETTID       5u
#define UAPI_SYS_MMAP         6u
#define UAPI_SYS_MUNMAP       7u
#define UAPI_SYS_MPROTECT     8u
#define UAPI_SYS_FORK         9u
#define UAPI_SYS_WAITPID      10u
#define UAPI_SYS_MEMFD_CREATE 11u
#define UAPI_SYS_READ         12u
#define UAPI_SYS_LSEEK        13u
#define UAPI_SYS_CLOSE        14u

/* M7 VFS and filesystem calls. */
#define UAPI_SYS_OPEN         15u
#define UAPI_SYS_MKDIR        16u
#define UAPI_SYS_RMDIR        17u
#define UAPI_SYS_UNLINK       18u
#define UAPI_SYS_RENAME       19u
#define UAPI_SYS_TRUNCATE     20u
#define UAPI_SYS_FTRUNCATE    21u
#define UAPI_SYS_GETDENTS     22u
#define UAPI_SYS_STAT         23u
#define UAPI_SYS_FSTAT        24u
#define UAPI_SYS_FSYNC        25u
#define UAPI_SYS_CHMOD        26u
#define UAPI_SYS_MOUNT        27u
#define UAPI_SYS_UMOUNT       28u

/*
 * mount(2) flags. The numeric values match Linux so userland constants carry
 * over unchanged; only the bind/read-only/recursive subset is implemented.
 */
#define UAPI_MS_RDONLY 1u
#define UAPI_MS_BIND   4096u
#define UAPI_MS_REC    16384u

/* M11 socket calls. */
#define UAPI_SYS_SOCKET       29u
#define UAPI_SYS_BIND         30u
#define UAPI_SYS_CONNECT      31u
#define UAPI_SYS_LISTEN       32u
#define UAPI_SYS_ACCEPT       33u
#define UAPI_SYS_SENDTO       34u
#define UAPI_SYS_RECVFROM     35u
#define UAPI_SYS_SEND         36u
#define UAPI_SYS_RECV         37u

/* M13 namespace and IPC calls. */
#define UAPI_SYS_UNSHARE      38u
#define UAPI_SYS_SETHOSTNAME  39u
#define UAPI_SYS_GETHOSTNAME  40u
#define UAPI_SYS_SETDOMAINNAME 41u
#define UAPI_SYS_GETDOMAINNAME 42u
#define UAPI_SYS_GETUID       43u
#define UAPI_SYS_GETGID       44u
#define UAPI_SYS_SETUID       45u
#define UAPI_SYS_SETGID       46u
#define UAPI_SYS_GETPPID      47u
#define UAPI_SYS_NSGETID      48u
#define UAPI_SYS_MSGGET       49u
#define UAPI_SYS_MSGSND       50u
#define UAPI_SYS_MSGRCV       51u
#define UAPI_SYS_MSGCTL       52u

/* M14 EEVDF scheduler calls. */
#define UAPI_SYS_SCHEDSET     53u
#define UAPI_SYS_SCHEDGET     54u

/* M15 tracing calls. */
#define UAPI_SYS_TRACECTL     55u
#define UAPI_SYS_TRACEREAD    56u

/* M16 container calls. */
#define UAPI_SYS_CONTAINER_CREATE  57u
#define UAPI_SYS_CONTAINER_ENTER   58u
#define UAPI_SYS_CONTAINER_INFO    59u
#define UAPI_SYS_CONTAINER_LIMITS  60u
#define UAPI_SYS_CONTAINER_DESTROY 61u
#define UAPI_SYS_SECCOMP           62u
#define UAPI_SYS_CAPGET            63u

/* M17 container filesystem-view calls. */
#define UAPI_SYS_CHROOT            64u
#define UAPI_SYS_CONTAINER_ROOTFS  65u

/* M20 user-visible audit and lockdown controls. */
#define UAPI_SYS_AUDIT_INFO        66u
#define UAPI_SYS_AUDIT_READ        67u
#define UAPI_SYS_LOCKDOWN_GET      68u
#define UAPI_SYS_LOCKDOWN_SET      69u

/* M21 persistent audit log control. */
#define UAPI_SYS_AUDIT_SYNC        70u

/* M22 persistent audit rotation and streaming. */
#define UAPI_SYS_AUDIT_STREAM      71u

/* M42 speculation status and per-process SSBD control. */
#define UAPI_SYS_SPEC_INFO         72u
#define UAPI_SYS_SPEC_CONTROL      73u

/* M44 remote attestation: quote generation and bounded log retrieval. */
#define UAPI_SYS_ATTEST_QUOTE      74u
#define UAPI_SYS_ATTEST_LOG        75u

/* M45 signed revocation distribution: apply a bundle or query status. */
#define UAPI_SYS_REVOCATION_APPLY  76u

/* M47 replaces the current image: execve(path, argv, envp). */
#define UAPI_SYS_EXECVE            77u

/* M48 bounded process signals. */
#define UAPI_SYS_SIGACTION         78u
#define UAPI_SYS_SIGPROCMASK       79u
#define UAPI_SYS_SIGPENDING        80u
#define UAPI_SYS_KILL              81u
#define UAPI_SYS_SIGRETURN         82u

/* M49 threads, futexes, and join support. */
#define UAPI_SYS_CLONE             83u
#define UAPI_SYS_FUTEX             84u
#define UAPI_SYS_SET_TID_ADDRESS   85u

#define UAPI_SYSCALL_MAX UAPI_SYS_SET_TID_ADDRESS

/*
 * M24 userland stack protection. The user image is linked with a global
 * guard symbol whose address is this fixed read-only page. The kernel seeds a
 * per-process canary there before entering ring 3. No new syscall is added.
 */
#define UAPI_USER_STACK_GUARD_ADDRESS 0x600000ull
#define UAPI_USER_STACK_GUARD_FAILURE 0x5au

/*
 * M29 user CET shadow stack. When the CPU reports CET-SS, every user process
 * receives a private 16 KiB shadow stack at this fixed virtual address. The
 * region sits immediately above VM_MMAP_LIMIT, so ordinary mmap() calls
 * cannot collide with it. The initial SSP is the top of the region.
 */
#define UAPI_USER_SHADOW_STACK_BASE 0x7000000000ull
#define UAPI_USER_SHADOW_STACK_SIZE (16u * 1024u)
#define UAPI_USER_SHADOW_STACK_TOP \
    (UAPI_USER_SHADOW_STACK_BASE + UAPI_USER_SHADOW_STACK_SIZE)
#define UAPI_USER_CET_CONTROL_PROTECTION_EXIT 149

/* Frozen ABI prefixes. Historical milestone tests check these exact bounds. */
#define UAPI_SYSCALL_M5_MAX UAPI_SYS_GETTID
#define UAPI_SYSCALL_M6_MAX UAPI_SYS_CLOSE
#define UAPI_SYSCALL_M7_MAX UAPI_SYS_UMOUNT
#define UAPI_SYSCALL_M11_MAX UAPI_SYS_RECV
#define UAPI_SYSCALL_M12_MAX UAPI_SYS_RECV
#define UAPI_SYSCALL_M13_MAX UAPI_SYS_MSGCTL
#define UAPI_SYSCALL_M14_MAX UAPI_SYS_SCHEDGET
#define UAPI_SYSCALL_M15_MAX UAPI_SYS_TRACEREAD
#define UAPI_SYSCALL_M16_MAX UAPI_SYS_CAPGET
#define UAPI_SYSCALL_M17_MAX UAPI_SYS_CONTAINER_ROOTFS
#define UAPI_SYSCALL_M20_MAX UAPI_SYS_LOCKDOWN_SET
#define UAPI_SYSCALL_M21_MAX UAPI_SYS_AUDIT_SYNC
#define UAPI_SYSCALL_M22_MAX UAPI_SYS_AUDIT_STREAM

/*
 * M24–M41 add no syscalls. These historical bounds stay pinned to the M22
 * value (71) even after M42 extends UAPI_SYSCALL_MAX to 73.
 */
#define UAPI_SYSCALL_M24_MAX UAPI_SYSCALL_M22_MAX
#define UAPI_SYSCALL_M25_MAX UAPI_SYSCALL_M22_MAX
#define UAPI_SYSCALL_M26_MAX UAPI_SYSCALL_M22_MAX
#define UAPI_SYSCALL_M27_MAX UAPI_SYSCALL_M22_MAX
#define UAPI_SYSCALL_M28_MAX UAPI_SYSCALL_M22_MAX
#define UAPI_SYSCALL_M29_MAX UAPI_SYSCALL_M22_MAX
#define UAPI_SYSCALL_M30_MAX UAPI_SYSCALL_M22_MAX
#define UAPI_SYSCALL_M31_MAX UAPI_SYSCALL_M22_MAX
#define UAPI_SYSCALL_M32_MAX UAPI_SYSCALL_M22_MAX
#define UAPI_SYSCALL_M33_MAX UAPI_SYSCALL_M22_MAX
#define UAPI_SYSCALL_M39_MAX UAPI_SYSCALL_M22_MAX
#define UAPI_SYSCALL_M40_MAX UAPI_SYSCALL_M22_MAX
#define UAPI_SYSCALL_M41_MAX UAPI_SYSCALL_M22_MAX

/* M42 is the only Stage 12 ABI extension: 72 spec_info, 73 spec_control. */
#define UAPI_SYSCALL_M42_MAX UAPI_SYS_SPEC_CONTROL

/* M43 adds no syscall, so its ceiling remains the M42 bound. */
#define UAPI_SYSCALL_M43_MAX UAPI_SYS_SPEC_CONTROL

/* M44 adds 74 attest_quote and 75 attest_log. */
#define UAPI_SYSCALL_M44_MAX UAPI_SYS_ATTEST_LOG

/* M45 adds 76 revocation_apply. */
#define UAPI_SYSCALL_M45_MAX UAPI_SYS_REVOCATION_APPLY

/* M46 keeps the M45 ABI: production Secure Boot adds policy, not a syscall. */
#define UAPI_SYSCALL_M46_MAX UAPI_SYSCALL_M45_MAX

/* M47 adds 77 execve. */
#define UAPI_SYSCALL_M47_MAX UAPI_SYS_EXECVE

/* M48 adds 78 sigaction, 79 sigprocmask, 80 sigpending, 81 kill, 82 sigreturn. */
#define UAPI_SYSCALL_M48_MAX UAPI_SYS_SIGRETURN

/* M49 adds 83 clone, 84 futex, 85 set_tid_address. */
#define UAPI_SYSCALL_M49_MAX UAPI_SYS_SET_TID_ADDRESS

/* M50 keeps the M49 ABI: bind mounts and overlays reuse mount/umount. */
#define UAPI_SYSCALL_M50_MAX UAPI_SYSCALL_M49_MAX

/* M51 keeps the M50 ABI: affinity and _PRT reporting add no syscall. */
#define UAPI_SYSCALL_M51_MAX UAPI_SYSCALL_M50_MAX

/* M52 keeps the M51 ABI: coverage reporting adds no syscall. */
#define UAPI_SYSCALL_M52_MAX UAPI_SYSCALL_M51_MAX

/* M53 keeps the M52 ABI: coverage-guided fuzzing adds no syscall. */
#define UAPI_SYSCALL_M53_MAX UAPI_SYSCALL_M52_MAX

/* M54 keeps the M53 ABI: performance budgets and CI add no syscall. */
#define UAPI_SYSCALL_M54_MAX UAPI_SYSCALL_M53_MAX

/*
 * M49 thread creation. clone() accepts this kernel's thread subset of the
 * familiar flag values. The base VM/FS/FILES/SIGHAND/THREAD set is required;
 * SETTLS and CHILD_CLEARTID are optional. CLONE_NEW* namespace flags belong
 * to unshare() and are rejected here.
 */
#define UAPI_CLONE_VM                0x00000100ull
#define UAPI_CLONE_FS                0x00000200ull
#define UAPI_CLONE_FILES             0x00000400ull
#define UAPI_CLONE_SIGHAND           0x00000800ull
#define UAPI_CLONE_THREAD            0x00010000ull
#define UAPI_CLONE_SETTLS            0x00080000ull
#define UAPI_CLONE_CHILD_CLEARTID    0x00200000ull

#define UAPI_CLONE_THREAD_REQUIRED \
    (UAPI_CLONE_VM | UAPI_CLONE_FS | UAPI_CLONE_FILES | \
     UAPI_CLONE_SIGHAND | UAPI_CLONE_THREAD)
#define UAPI_CLONE_THREAD_OPTIONAL \
    (UAPI_CLONE_SETTLS | UAPI_CLONE_CHILD_CLEARTID)
#define UAPI_CLONE_THREAD_SUPPORTED \
    (UAPI_CLONE_THREAD_REQUIRED | UAPI_CLONE_THREAD_OPTIONAL)

/*
 * M49 futex ABI. The address names a 32-bit word in the shared address space,
 * the timeout is a relative nanosecond count (zero means infinite), and the
 * value argument is checked before a waiter is published. FUTEX_WAKE does not
 * modify the word; the caller publishes the new value before waking.
 */
#define UAPI_FUTEX_WAIT 0u
#define UAPI_FUTEX_WAKE 1u

/*
 * Each user thread owns one 16 KiB shadow-stack window when CET-SS is active.
 * Thread 0 uses the established process window; clone slots follow it.
 */
#define UAPI_USER_THREAD_SHADOW_STACK_MAX 8u
#define UAPI_USER_THREAD_SHADOW_STACK(slot) \
    (UAPI_USER_SHADOW_STACK_BASE + \
     (uint64_t)(slot) * UAPI_USER_SHADOW_STACK_SIZE)

/*
 * M48 signal ABI. Signal numbers and default actions follow the familiar
 * Unix numbering, but the supported set and the signal frame are this
 * kernel's own contract.
 */
#define UAPI_SIGNAL_MAX 31u
#define UAPI_SIG_DFL 0ull
#define UAPI_SIG_IGN 1ull

#define UAPI_SIGHUP   1
#define UAPI_SIGINT   2
#define UAPI_SIGQUIT  3
#define UAPI_SIGILL   4
#define UAPI_SIGTRAP  5
#define UAPI_SIGABRT  6
#define UAPI_SIGBUS   7
#define UAPI_SIGFPE   8
#define UAPI_SIGKILL  9
#define UAPI_SIGUSR1  10
#define UAPI_SIGSEGV  11
#define UAPI_SIGUSR2  12
#define UAPI_SIGPIPE  13
#define UAPI_SIGALRM  14
#define UAPI_SIGTERM  15
#define UAPI_SIGCHLD  17
#define UAPI_SIGCONT  18
#define UAPI_SIGSTOP  19

#define UAPI_SIGNAL_BIT(signal) (1ull << (signal))
#define UAPI_SIGNAL_SUPPORTED_MASK \
    (UAPI_SIGNAL_BIT(UAPI_SIGHUP) | UAPI_SIGNAL_BIT(UAPI_SIGINT) | \
     UAPI_SIGNAL_BIT(UAPI_SIGQUIT) | UAPI_SIGNAL_BIT(UAPI_SIGILL) | \
     UAPI_SIGNAL_BIT(UAPI_SIGTRAP) | UAPI_SIGNAL_BIT(UAPI_SIGABRT) | \
     UAPI_SIGNAL_BIT(UAPI_SIGBUS) | UAPI_SIGNAL_BIT(UAPI_SIGFPE) | \
     UAPI_SIGNAL_BIT(UAPI_SIGKILL) | UAPI_SIGNAL_BIT(UAPI_SIGUSR1) | \
     UAPI_SIGNAL_BIT(UAPI_SIGSEGV) | UAPI_SIGNAL_BIT(UAPI_SIGUSR2) | \
     UAPI_SIGNAL_BIT(UAPI_SIGPIPE) | UAPI_SIGNAL_BIT(UAPI_SIGALRM) | \
     UAPI_SIGNAL_BIT(UAPI_SIGTERM) | UAPI_SIGNAL_BIT(UAPI_SIGCHLD) | \
     UAPI_SIGNAL_BIT(UAPI_SIGCONT) | UAPI_SIGNAL_BIT(UAPI_SIGSTOP))

#define UAPI_SIG_BLOCK   0
#define UAPI_SIG_UNBLOCK 1
#define UAPI_SIG_SETMASK 2

struct uapi_sigaction {
    uint64_t handler;
    uint64_t mask;
    uint64_t flags;
    uint64_t reserved;
};

/*
 * The kernel writes one of these frames below the interrupted user stack and
 * redirects execution to the handler. The handler's return address is the
 * fixed restorer trampoline, which calls sigreturn with the frame pointer.
 * The saved fields are validated before sigreturn publishes them.
 */
#define UAPI_SIGNAL_FRAME_MAGIC 0x4d34385349474652ull

struct uapi_signal_frame {
    uint64_t magic;
    uint64_t cookie;
    uint64_t previous;
    uint64_t signal;
    uint64_t saved_mask;
    uint64_t saved_ssp;
    uint64_t reserved[4];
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
    uint64_t rip;
    uint64_t cs;
    uint64_t rflags;
    uint64_t rsp;
    uint64_t ss;
};

/*
 * waitpid status encoding. Normal exits are the low 31 bits unchanged;
 * signalled children set the high bit and carry the signal number in the low
 * seven bits. This keeps a signalled child distinguishable from a process
 * that called exit(128 + signal).
 */
#define UAPI_WAIT_STATUS_SIGNAL_BIT 0x80000000u
#define UAPI_WAIT_STATUS_IS_SIGNALED(status) \
    (((uint32_t)(status) & UAPI_WAIT_STATUS_SIGNAL_BIT) != 0u)
#define UAPI_WAIT_STATUS_SIGNAL(status) ((uint32_t)(status) & 0x7fu)

/* Fixed user page holding the sigreturn trampoline for every process. */
#define UAPI_USER_SIGNAL_RESTORER 0x610000ull
#define UAPI_USER_SIGNAL_RESTORER_SIZE 4096ull

/* M16 container ABI. Zero limits mean unlimited. */
#define UAPI_CONTAINER_NAME_MAX 32u
#define UAPI_CONTAINER_NS_COUNT 6u
#define UAPI_CONTAINER_SECCOMP_WORDS 2u
#define UAPI_CONTAINER_PAGE_SIZE 4096u
#define UAPI_CONTAINER_STATE_CREATED 1u
#define UAPI_CONTAINER_STATE_ACTIVE  2u

/*
 * A container root filesystem is seeded once from a newc cpio image. The
 * limit keeps the syscall copy bounded while leaving room for a useful
 * directory tree of small files.
 */
#define UAPI_CONTAINER_ROOTFS_MAX (64u * 1024u)

/* Exit status recorded when the CPU quota terminates a container task. */
#define UAPI_CONTAINER_EXIT_CPU 137

struct uapi_container_limits {
    uint64_t cpu_ns;
    uint64_t memory_pages;
    uint64_t io_bytes;
    uint32_t pid_max;
    uint32_t flags;
};

struct uapi_container_info {
    uint32_t id;
    uint32_t state;
    uint32_t owner_pid;
    uint32_t pids;
    uint64_t caps;
    struct uapi_container_limits limits;
    uint64_t cpu_ns_used;
    uint64_t memory_pages_used;
    uint64_t io_bytes_used;
    uint64_t cpu_limit_hits;
    uint64_t memory_limit_hits;
    uint64_t io_limit_hits;
    uint64_t pid_limit_hits;
    uint64_t seccomp_denials;
    uint64_t ns_ids[UAPI_CONTAINER_NS_COUNT];
    char name[UAPI_CONTAINER_NAME_MAX];
};

/* M20 user-visible audit and lockdown ABI. */
#define UAPI_AUDIT_RING_CAPACITY 32u

#define UAPI_AUDIT_TYPE_BOOT                1u
#define UAPI_AUDIT_TYPE_LIVEPATCH_REGISTER 10u
#define UAPI_AUDIT_TYPE_LIVEPATCH_APPLY    11u
#define UAPI_AUDIT_TYPE_LIVEPATCH_ROLLBACK 12u
#define UAPI_AUDIT_TYPE_LIVEPATCH_DENIED   13u
#define UAPI_AUDIT_TYPE_LOCKDOWN_SET       20u
#define UAPI_AUDIT_TYPE_LOCKDOWN_DENIED    21u
#define UAPI_AUDIT_TYPE_LOCKDOWN_PRIVILEGE 22u
#define UAPI_AUDIT_TYPE_LOCKDOWN_BOOT      23u
#define UAPI_AUDIT_TYPE_MODULE_LOAD        30u
#define UAPI_AUDIT_TYPE_MODULE_DENIED      31u
#define UAPI_AUDIT_TYPE_SELFTEST          100u

#define UAPI_LOCKDOWN_NONE            0u
#define UAPI_LOCKDOWN_INTEGRITY       1u
#define UAPI_LOCKDOWN_CONFIDENTIALITY 2u
#define UAPI_LOCKDOWN_MAX UAPI_LOCKDOWN_CONFIDENTIALITY

struct uapi_audit_info {
    uint64_t capacity;
    uint64_t latest;
    uint64_t oldest;
    uint64_t overwrites;
};

struct uapi_audit_record {
    uint64_t sequence;
    uint64_t timestamp;
    uint32_t type;
    int32_t status;
    uint64_t subject;
    uint64_t detail;
};

/*
 * M22 persistent-log view. Unlike uapi_audit_record, an entry carries the
 * boot id, so a stream consumer can distinguish sequence numbers reused by a
 * later boot. Index 0 is the oldest record still retained on disk.
 */
struct uapi_audit_entry {
    uint64_t boot_id;
    uint64_t sequence;
    uint64_t timestamp;
    uint32_t type;
    int32_t status;
    uint64_t subject;
    uint64_t detail;
};

/*
 * Capability bits. They use Linux's numbering for the familiar names; the
 * kernel's custom ABI is otherwise unrelated. CAP_SYS_TRACE is this kernel's
 * own capability for the M15 tracing interface.
 */
#define UAPI_CAP_CHOWN          (1ull << 0)
#define UAPI_CAP_DAC_OVERRIDE   (1ull << 1)
#define UAPI_CAP_FOWNER         (1ull << 3)
#define UAPI_CAP_KILL           (1ull << 5)
#define UAPI_CAP_SETGID         (1ull << 6)
#define UAPI_CAP_SETUID         (1ull << 7)
#define UAPI_CAP_NET_ADMIN      (1ull << 12)
#define UAPI_CAP_NET_RAW        (1ull << 13)
#define UAPI_CAP_SYS_MODULE     (1ull << 16)
#define UAPI_CAP_SYS_RAWIO      (1ull << 17)
#define UAPI_CAP_SYS_CHROOT     (1ull << 18)
#define UAPI_CAP_SYS_PTRACE     (1ull << 19)
#define UAPI_CAP_SYS_ADMIN      (1ull << 21)
#define UAPI_CAP_SYS_BOOT       (1ull << 22)
#define UAPI_CAP_SYS_NICE       (1ull << 23)
#define UAPI_CAP_SYS_RESOURCE   (1ull << 24)
#define UAPI_CAP_SYS_TIME       (1ull << 25)
#define UAPI_CAP_SYS_TTY_CONFIG (1ull << 29)
#define UAPI_CAP_SYS_TRACE      (1ull << 30)

#define UAPI_CAP_ALL (UAPI_CAP_CHOWN | UAPI_CAP_DAC_OVERRIDE | \
                      UAPI_CAP_FOWNER | UAPI_CAP_KILL | UAPI_CAP_SETGID | \
                      UAPI_CAP_SETUID | UAPI_CAP_NET_ADMIN | \
                      UAPI_CAP_NET_RAW | UAPI_CAP_SYS_MODULE | \
                      UAPI_CAP_SYS_RAWIO | UAPI_CAP_SYS_CHROOT | \
                      UAPI_CAP_SYS_PTRACE | UAPI_CAP_SYS_ADMIN | \
                      UAPI_CAP_SYS_BOOT | UAPI_CAP_SYS_NICE | \
                      UAPI_CAP_SYS_RESOURCE | UAPI_CAP_SYS_TIME | \
                      UAPI_CAP_SYS_TTY_CONFIG | UAPI_CAP_SYS_TRACE)

#define UAPI_CAP_CONTAINER_DEFAULT \
    (UAPI_CAP_CHOWN | UAPI_CAP_DAC_OVERRIDE | UAPI_CAP_FOWNER | \
     UAPI_CAP_KILL | UAPI_CAP_SETGID | UAPI_CAP_SETUID | \
     UAPI_CAP_NET_ADMIN | UAPI_CAP_NET_RAW | UAPI_CAP_SYS_CHROOT | \
     UAPI_CAP_SYS_ADMIN | UAPI_CAP_SYS_NICE | UAPI_CAP_SYS_RESOURCE)

/* EEVDF scheduling parameters. Slices are weighted virtual-time requests. */
#define UAPI_SCHED_NICE_MIN (-20)
#define UAPI_SCHED_NICE_MAX 19
#define UAPI_SCHED_SLICE_MIN_NS 1000000ull
#define UAPI_SCHED_SLICE_MAX_NS 100000000ull
#define UAPI_SCHED_SLICE_DEFAULT_NS 20000000ull

struct uapi_sched_info {
    int32_t pid;
    int32_t tid;
    int32_t nice;
    uint32_t weight;
    uint32_t cpu;
    uint32_t state;
    uint32_t queued;
    uint32_t running;
    uint32_t reserved;
    uint64_t slice_ns;
    uint64_t vruntime_ns;
    uint64_t deadline_ns;
    uint64_t ticks;
    uint64_t switches;
};

/* unshare(2) namespace flags (Linux-compatible values). */
#define UAPI_CLONE_NEWNS   0x00020000ull
#define UAPI_CLONE_NEWUTS  0x04000000ull
#define UAPI_CLONE_NEWIPC  0x08000000ull
#define UAPI_CLONE_NEWUSER 0x10000000ull
#define UAPI_CLONE_NEWPID  0x20000000ull
#define UAPI_CLONE_NEWNET  0x40000000ull
#define UAPI_CLONE_NEWALL  (UAPI_CLONE_NEWNS | UAPI_CLONE_NEWUTS | \
                            UAPI_CLONE_NEWIPC | UAPI_CLONE_NEWUSER | \
                            UAPI_CLONE_NEWPID | UAPI_CLONE_NEWNET)

/* Namespace type identifiers for nsgetid(2), matching enum ns_type. */
#define UAPI_NS_USER 0u
#define UAPI_NS_UTS  1u
#define UAPI_NS_PID  2u
#define UAPI_NS_MNT  3u
#define UAPI_NS_NET  4u
#define UAPI_NS_IPC  5u
#define UAPI_NS_TYPE_MAX UAPI_NS_IPC

/* SysV-style message queue ABI. */
#define UAPI_IPC_PRIVATE 0
#define UAPI_IPC_CREAT  01000
#define UAPI_IPC_EXCL   02000
#define UAPI_IPC_NOWAIT 04000
#define UAPI_IPC_RMID   0
#define UAPI_IPC_STAT   2
#define UAPI_MSG_NOERROR 010000
#define UAPI_MSGMAX 256u
#define UAPI_MSGMNB 1024u

struct uapi_msgbuf {
    int64_t mtype;
    char mtext[UAPI_MSGMAX];
};

struct uapi_msqid_ds {
    uint32_t msg_perm_mode;
    uint32_t msg_qnum;
    uint32_t msg_qbytes;
    uint32_t msg_lspid;
    uint32_t msg_lrpid;
    uint32_t reserved;
};

#define UAPI_EPERM        1
#define UAPI_ENOENT       2
#define UAPI_ESRCH        3
#define UAPI_EINTR        4
#define UAPI_EIO          5
#define UAPI_ENXIO        6
#define UAPI_E2BIG        7
#define UAPI_ENOEXEC      8
#define UAPI_EBADF        9
#define UAPI_ECHILD       10
#define UAPI_EAGAIN       11
#define UAPI_ENOMEM       12
#define UAPI_EACCES       13
#define UAPI_EFAULT       14
#define UAPI_EBUSY        16
#define UAPI_EEXIST       17
#define UAPI_EXDEV        18
#define UAPI_ENODEV       19
#define UAPI_ENOTDIR      20
#define UAPI_EISDIR       21
#define UAPI_EINVAL       22
#define UAPI_EMFILE       24
#define UAPI_ENOSPC       28
#define UAPI_EROFS        30
#define UAPI_ERANGE       34
#define UAPI_ENAMETOOLONG 36
#define UAPI_ENOSYS       38
#define UAPI_ENOTEMPTY    39
#define UAPI_ELOOP        40
#define UAPI_ENOMSG       42
#define UAPI_EIDRM        43
#define UAPI_EMSGSIZE     90
#define UAPI_EPROTONOSUPPORT 93
#define UAPI_ENOTSUP      95
#define UAPI_EAFNOSUPPORT 97
#define UAPI_EADDRINUSE   98
#define UAPI_EADDRNOTAVAIL 99
#define UAPI_ENETUNREACH  101
#define UAPI_ECONNRESET   104
#define UAPI_ENOTCONN     107
#define UAPI_ETIMEDOUT    110
#define UAPI_ECONNREFUSED 111
#define UAPI_EINPROGRESS  115
#define UAPI_EDQUOT       122

#define UAPI_STDIN_FILENO  0
#define UAPI_STDOUT_FILENO 1
#define UAPI_STDERR_FILENO 2

/* mmap/mprotect protection bits. x86 has no separate read-enable bit. */
#define UAPI_PROT_NONE  0x0u
#define UAPI_PROT_READ  0x1u
#define UAPI_PROT_WRITE 0x2u
#define UAPI_PROT_EXEC  0x4u

/* mmap flags. Exactly one of SHARED/PRIVATE must be supplied. */
#define UAPI_MAP_SHARED    0x01u
#define UAPI_MAP_PRIVATE   0x02u
#define UAPI_MAP_FIXED     0x10u
#define UAPI_MAP_ANONYMOUS 0x20u

/* lseek whence values. */
#define UAPI_SEEK_SET 0
#define UAPI_SEEK_CUR 1
#define UAPI_SEEK_END 2

/* open(2) flags. */
#define UAPI_O_RDONLY    0x0000u
#define UAPI_O_WRONLY    0x0001u
#define UAPI_O_RDWR      0x0002u
#define UAPI_O_ACCMODE   0x0003u
#define UAPI_O_CREAT     0x0040u
#define UAPI_O_EXCL      0x0080u
#define UAPI_O_TRUNC     0x0200u
#define UAPI_O_APPEND    0x0400u
#define UAPI_O_DIRECTORY 0x10000u
#define UAPI_O_CLOEXEC   0x80000u

/*
 * M47 execve limits. The kernel copies the argv/envp vectors into a bounded
 * kernel buffer before loading anything, so an over-limit request fails with
 * E2BIG without touching the old image.
 */
#define UAPI_EXEC_MAX_ARGS   16u
#define UAPI_EXEC_MAX_ENV    16u
#define UAPI_EXEC_MAX_STRING 128u
#define UAPI_EXEC_MAX_IMAGE  (1024u * 1024u)

/* File mode bits and directory-entry types. */
#define UAPI_S_IFMT  0170000u
#define UAPI_S_IFREG 0100000u
#define UAPI_S_IFDIR 0040000u
#define UAPI_S_IFLNK 0120000u
#define UAPI_S_IRWXU 0000700u
#define UAPI_S_IRUSR 0000400u
#define UAPI_S_IWUSR 0000200u
#define UAPI_S_IXUSR 0000100u
#define UAPI_S_IRWXG 0000070u
#define UAPI_S_IRGRP 0000040u
#define UAPI_S_IWGRP 0000020u
#define UAPI_S_IXGRP 0000010u
#define UAPI_S_IRWXO 0000007u
#define UAPI_S_IROTH 0000004u
#define UAPI_S_IWOTH 0000002u
#define UAPI_S_IXOTH 0000001u

#define UAPI_DT_UNKNOWN 0u
#define UAPI_DT_FILE    1u
#define UAPI_DT_DIR     2u
#define UAPI_DT_SYMLINK 3u

#define UAPI_NAME_MAX 48u

struct uapi_dirent {
    uint64_t ino;
    uint32_t type;
    uint32_t name_len;
    char name[UAPI_NAME_MAX];
};

struct uapi_stat {
    uint64_t ino;
    uint64_t size;
    uint64_t blocks;
    uint32_t mode;
    uint32_t uid;
    uint32_t gid;
    uint32_t nlink;
    uint32_t type;
    uint32_t reserved;
    uint64_t atime;
    uint64_t mtime;
    uint64_t ctime;
};

/* M11 socket ABI. Ports and IPv4 addresses use network byte order. */
#define UAPI_AF_INET  2u
#define UAPI_AF_INET6 10u
#define UAPI_SOCK_STREAM 1u
#define UAPI_SOCK_DGRAM  2u
#define UAPI_IPPROTO_IP  0u
#define UAPI_IPPROTO_TCP 6u
#define UAPI_IPPROTO_UDP 17u

#define UAPI_MSG_DONTWAIT 0x40u

struct uapi_sockaddr_in {
    uint16_t family;
    uint16_t port;
    uint32_t address;
    uint8_t zero[8];
};

struct uapi_sockaddr_in6 {
    uint16_t family;
    uint16_t port;
    uint32_t flowinfo;
    uint8_t address[16];
    uint32_t scope_id;
};

struct uapi_sockaddr {
    uint16_t family;
    uint8_t data[30];
};

#define UAPI_MAP_FAILED ((void *)(uintptr_t)-1)

#endif /* UAPI_SYSCALL_H */
