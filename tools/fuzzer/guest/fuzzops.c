/*
 * Corpus model: turns an absolute operation index into one concrete syscall.
 *
 * Every helper here is a pure function of (seed, index) plus the fixed arena
 * address, so any window of operations can be regenerated in isolation. That
 * property is what makes host-side bisection safe, and it is why the runner
 * never keeps PRNG state between calls.
 */

#include <stddef.h>
#include <stdint.h>

#include <uapi/syscall.h>

#include <app.h>

#include "fuzzproto.h"

/* Arena layout (one 4 KiB page, see FZ_ARENA_BASE). */
#define FZ_SLOT_STRIDE 32u
#define FZ_LONG_OFFSET 768u
#define FZ_PATTERN_OFFSET 1536u

/* Sandbox sub-ranges, kept disjoint so one op cannot invalidate another. */
#define FZ_MPROTECT_SPAN 0x10000ull
#define FZ_MUNMAP_SPAN 0x10000ull

static const char *const fz_strings[FZ_STRING_SLOTS] = {
    "",          "/",         "//",        "///",       ".",
    "..",        "/.",        "/..",       "../..",     "/mnt",
    "/mnt/persist", "/tmp",  "/bin",      "/bin/init", "/dev",
    "/dev/null", "/etc",     "/etc/revocations.bundle", "/proc",
    "/mnt/../..", "/tmp/../..", "a",      "aaa",       "/~!#%&'",
};

static const char fz_long_name[256] = {
    /* 254 'a' bytes plus the terminator, built at compile time via a string. */
    [0 ... 253] = 'a', [254] = '/', [255] = '\0'
};

void fuzz_arena_init(const struct fz_arena *arena)
{
    uint8_t *base = (uint8_t *)arena->arena;

    for (uint32_t i = 0; i < FZ_STRING_SLOTS; i++) {
        const char *text = fz_strings[i];
        uint8_t *slot = base + i * FZ_SLOT_STRIDE;

        for (uint32_t j = 0; j < FZ_SLOT_STRIDE - 1u; j++) {
            slot[j] = (uint8_t)(text[j] != '\0' ? text[j] : 0);
            if (text[j] == '\0') {
                break;
            }
        }
        slot[FZ_SLOT_STRIDE - 1u] = 0;
    }

    /*
     * Long names: 254 characters, an exactly-maximum name, and a name with an
     * embedded NUL so length-vs-termination handling is exercised.
     */
    for (uint32_t i = 0; i < 255u; i++) {
        base[FZ_LONG_OFFSET + i] = (uint8_t)fz_long_name[i];
    }
    base[FZ_LONG_OFFSET + 255u] = 0;
    for (uint32_t i = 0; i < 48u; i++) {
        base[FZ_LONG_OFFSET + 256u + i] = 'b';
    }
    base[FZ_LONG_OFFSET + 256u + 48u] = '\0';
    for (uint32_t i = 0; i < 60u; i++) {
        base[FZ_LONG_OFFSET + 320u + i] = (uint8_t)"/."[i % 2u];
    }
    base[FZ_LONG_OFFSET + 320u + 60u] = '\0';

    /* Deterministic byte pattern for buffer-shaped arguments. */
    for (uint32_t i = 0; i < 512u; i++) {
        base[FZ_PATTERN_OFFSET + i] = (uint8_t)(i * 7u + 0xa5u);
    }

    /* Zero the output regions so stale bytes cannot confuse a check. */
    for (uint32_t i = 0; i < 1024u; i++) {
        base[FZ_STRUCT_OFFSET + i] = 0;
    }

    /* Thread fixtures: zero futex word, join word, tid word, and mask word. */
    for (uint32_t i = 0; i < 4u; i++) {
        *(uint32_t *)(void *)(base + FZ_FUTEX_OFFSET + i * 4u) = 0;
    }
    *(uint64_t *)(void *)(base + FZ_SIGMASK_OFFSET) = 0;
}

static uint64_t pick_unmapped(uint64_t r)
{
    switch (r % 4u) {
    case 0:
        return 0ull;
    case 1:
        return FZ_UNMAPPED_TIB;
    case 2:
        return FZ_UNMAPPED_4G;
    default:
        return FZ_NONCANONICAL;
    }
}

/* Any pointer at all: mapped, partially mapped, read-only, or poison. */
static uint64_t ptr_any(uint64_t r, const struct fz_arena *arena)
{
    switch (r % 11u) {
    case 0:
        return (uint64_t)arena->arena;
    case 1:
        return (uint64_t)arena->arena + 64u;
    case 2:
        /* Last byte of the mapped page: a copy of 8 bytes must fail. */
        return (uint64_t)arena->arena + FZ_ARENA_SIZE - 1u;
    case 3:
        return FZ_GUARD_ADDR;
    case 4:
        return (uint64_t)arena->sandbox;
    case 5:
        return (uint64_t)(uintptr_t)(void *)&user_main; /* mapped read-only */
    case 6:
        return (uint64_t)arena->arena + FZ_STRUCT_OFFSET;
    default:
        return pick_unmapped(r >> 4);
    }
}

/* A pointer the kernel must accept: mapped, writable, inside the arena. */
static uint64_t ptr_rw(uint64_t r, const struct fz_arena *arena)
{
    switch (r % 4u) {
    case 0:
        return (uint64_t)arena->arena;
    case 1:
        return (uint64_t)arena->arena + FZ_STRUCT_OFFSET;
    case 2:
        return (uint64_t)arena->arena + FZ_PATTERN_OFFSET;
    default:
        return (uint64_t)arena->sandbox;
    }
}

/*
 * Scratch page used only by ops that are allowed to destroy their target.
 * Each destructive syscall class gets its own sub-range so a page it unmaps or
 * makes unreadable cannot invalidate the target of a later op.
 */
static uint64_t ptr_sandbox(uint64_t r, const struct fz_arena *arena,
                            uint64_t span, uint64_t offset)
{
    return (uint64_t)arena->sandbox + offset + (r % (span >> 12)) * 4096ull;
}

static uint64_t ptr_cstr(uint64_t r, const struct fz_arena *arena)
{
    switch (r % 8u) {
    case 0:
        return (uint64_t)arena->arena;
    case 1:
        return (uint64_t)arena->arena + FZ_LONG_OFFSET; /* 254-byte name */
    case 2:
        return (uint64_t)arena->arena + FZ_LONG_OFFSET + 256u; /* 48-byte */
    case 3:
        return (uint64_t)arena->arena + FZ_LONG_OFFSET + 320u; /* "../" x30 */
    case 4:
        return (uint64_t)arena->arena + FZ_PATTERN_OFFSET; /* no NUL in range */
    case 5:
        /* Valid string start with an unterminated tail near the page edge. */
        return (uint64_t)arena->arena + FZ_ARENA_SIZE - 2u;
    case 6:
        return ptr_any(r >> 8, arena);
    default:
        return (uint64_t)arena->arena + (r % FZ_STRING_SLOTS) * FZ_SLOT_STRIDE;
    }
}

/* Length argument: small, page-boundary, huge, or impossible. */
static uint64_t len_arg(uint64_t r)
{
    static const uint64_t values[] = {0ull, 1ull, 2ull, 7ull, 8ull, 63ull,
                                      64ull, 255ull, 256ull, 1023ull,
                                      4095ull, 4096ull, 4097ull, 8192ull,
                                      65536ull, 0x7fffffffffffffffull};

    return values[r % (sizeof(values) / sizeof(values[0]))];
}

/*
 * Length for a call that may actually copy bytes to the serial console.
 * A write(1, valid_pointer, 65536) costs ~6 s of serial time and buries the
 * log, so console-sized writes stay small while malformed calls keep the full
 * boundary-value set.
 */
static uint64_t len_console(uint64_t r)
{
    static const uint64_t values[] = {0ull, 1ull, 2ull, 4ull, 8ull,
                                      16ull, 63ull, 64ull};

    return values[r % (sizeof(values) / sizeof(values[0]))];
}

static int ptr_mapped(uint64_t ptr, const struct fz_arena *arena)
{
    if (ptr >= (uint64_t)arena->arena &&
        ptr < (uint64_t)arena->arena + FZ_ARENA_SIZE) {
        return 1;
    }
    return ptr >= (uint64_t)arena->sandbox &&
           ptr < (uint64_t)arena->sandbox + FZ_SANDBOX_SIZE;
}

/* Bounded length: used where a huge value would only exhaust kernel memory. */
static uint64_t len_small(uint64_t r)
{
    static const uint64_t values[] = {0ull, 1ull, 7ull, 64ull, 255ull,
                                      1024ull, 4096ull, 65536ull};

    return values[r % (sizeof(values) / sizeof(values[0]))];
}

/*
 * execve paths are restricted to strings that cannot name a runnable image.
 * A successful exec would replace the runner in the middle of a batch, so the
 * generator tests loader validation (path, argv, envp, permissions) without
 * handing control to a real ELF.
 */
static uint64_t ptr_exec_path(uint64_t r, const struct fz_arena *arena)
{
    static const char *const paths[] = {
        "a", "..", "/tmp", "/etc", "/dev/null", "/mnt",
        "/etc/revocations.bundle", "/tmp/../..",
    };

    switch (r % 6u) {
    case 0:
        return (uint64_t)arena->arena + FZ_LONG_OFFSET; /* 254-byte name */
    case 1:
        return (uint64_t)arena->arena + FZ_ARENA_SIZE - 2u; /* no NUL */
    case 2:
        return ptr_any(r >> 8, arena);
    default:
        return (uint64_t)(uintptr_t)paths[r % (sizeof(paths) /
                                               sizeof(paths[0]))];
    }
}

/*
 * Signals for kill(). The supervisor installs a catch-all handler, so the
 * safe subset exercises delivery without ending the batch. SIGKILL and
 * SIGSTOP are only aimed at an invalid pid: SIGKILL would end the batch and
 * SIGSTOP would hang it forever.
 */
static uint64_t kill_signal(uint64_t r, int self)
{
    /*
     * Self-delivery is limited to signals whose default action cannot end the
     * batch. A fuzzed sigaction can install SIG_DFL, so a fatal default here
     * would turn ordinary signal handling into a false finding.
     */
    static const int safe[] = {0, UAPI_SIGCHLD, UAPI_SIGCONT, 0,
                               UAPI_SIGCONT, UAPI_SIGCHLD, UAPI_SIGCONT};
    static const int invalid[] = {0, 32, 33, 64, 255, 0x7fffffff};

    if (self != 0) {
        return (uint64_t)(uint32_t)safe[r % (sizeof(safe) / sizeof(safe[0]))];
    }
    if ((r & 3u) == 0u) {
        return (uint64_t)(uint32_t)
            safe[(r >> 8) % (sizeof(safe) / sizeof(safe[0]))];
    }
    return (uint64_t)(uint32_t)
        invalid[(r >> 8) % (sizeof(invalid) / sizeof(invalid[0]))];
}

static uint64_t fd_arg(uint64_t r)
{
    static const uint64_t values[] = {0ull, 1ull, 2ull, 3ull, 4ull, 5ull,
                                      6ull, 7ull, 8ull, 15ull, 1023ull,
                                      0x7fffffffull, (uint64_t)-1};

    return values[r % (sizeof(values) / sizeof(values[0]))];
}

static uint64_t int_arg(uint64_t r)
{
    static const uint64_t values[] = {0ull, 1ull, 2ull, 3ull, 5ull, 7ull,
                                      16ull, 255ull, 256ull, 65535ull,
                                      (uint64_t)-1};

    return values[r % (sizeof(values) / sizeof(values[0]))];
}

static uint64_t open_flags(uint64_t r)
{
    static const uint64_t values[] = {
        UAPI_O_RDONLY, UAPI_O_WRONLY, UAPI_O_RDWR,
        UAPI_O_RDWR | UAPI_O_CREAT, UAPI_O_CREAT | UAPI_O_EXCL,
        UAPI_O_WRONLY | UAPI_O_TRUNC, UAPI_O_RDWR | UAPI_O_APPEND,
        UAPI_O_DIRECTORY, 0xffffffffull};

    return values[r % (sizeof(values) / sizeof(values[0]))];
}

static uint64_t mode_arg(uint64_t r)
{
    static const uint64_t values[] = {0ull, 0600ull, 0644ull, 0755ull,
                                      0777ull, 0177777ull};

    return values[r % (sizeof(values) / sizeof(values[0]))];
}

static uint64_t prot_arg(uint64_t r)
{
    static const uint64_t values[] = {UAPI_PROT_NONE, UAPI_PROT_READ,
                                      UAPI_PROT_READ | UAPI_PROT_WRITE,
                                      UAPI_PROT_READ | UAPI_PROT_WRITE |
                                          UAPI_PROT_EXEC,
                                      0xffffffffull};

    return values[r % (sizeof(values) / sizeof(values[0]))];
}

static void build_sockaddr(const struct fz_arena *arena, uint64_t r,
                           uint32_t *length)
{
    struct uapi_sockaddr_in *addr =
        (struct uapi_sockaddr_in *)(void *)((uintptr_t)arena->arena +
                                            FZ_SOCKADDR_OFFSET);
    static const uint16_t ports[] = {0u, 1u, 7u, 80u, 12345u, 65535u};
    static const uint32_t hosts[] = {0x0100007fu, 0x00000000u, 0xffffffffu};

    uint8_t *bytes = (uint8_t *)addr;

    for (uint32_t i = 0; i < sizeof(*addr); i++) {
        bytes[i] = 0;
    }
    addr->family = UAPI_AF_INET;
    addr->port = ports[r % (sizeof(ports) / sizeof(ports[0]))];
    addr->address = hosts[(r >> 8) % (sizeof(hosts) / sizeof(hosts[0]))];
    *length = (uint32_t)sizeof(*addr);
}

/*
 * Syscalls this harness does not exercise by default:
 *   62 seccomp       - monotonic mask could deny the runner's own exit(2)
 *   69 lockdown_set  - monotonic machine-wide policy, not per-process state
 * Both are reachable with aggressive mode, which keeps the syscalls the runner
 * needs for its own lifecycle in the mask.
 */
#define FZ_SYS_SECCOMP 62u
#define FZ_SYS_LOCKDOWN_SET 69u

void fuzz_shape(uint64_t seed, uint64_t index, const struct fz_arena *arena,
                uint32_t aggressive, struct fuzz_op *op)
{
    uint64_t r[8];
    uint32_t nr;

    fz_rand_block(seed, index, r);

    /* One in sixteen operations probes syscall dispatch with an out-of-range
     * number instead of a defined entry point. */
    if ((r[0] & 0x0fu) == 0u) {
        nr = (uint32_t)((r[0] >> 8) % 256u);
    } else {
        nr = (uint32_t)(1u + ((r[0] >> 8) % UAPI_SYSCALL_MAX));
    }
    if (aggressive == 0u &&
        (nr == FZ_SYS_SECCOMP || nr == FZ_SYS_LOCKDOWN_SET)) {
        nr = 55u; /* tracectl: safe stand-in for an excluded call */
    }

    op->nr = nr;
    op->pad = 0;
    for (uint32_t i = 0; i < 6u; i++) {
        op->args[i] = r[i + 1u]; /* default: raw garbage */
    }

    switch (nr) {
    case UAPI_SYS_WRITE: {
        uint64_t fd = fd_arg(r[1]);
        uint64_t ptr = ptr_any(r[2], arena);
        /* fds 0..2 all reach the serial console in this kernel. */
        int console = fd <= (uint64_t)UAPI_STDERR_FILENO;

        op->args[0] = fd;
        if (console) {
            /* Data that reaches the serial console must stay printable and
             * short, or it corrupts the log the host parses. */
            ptr = (uint64_t)arena->arena +
                  (r[2] % FZ_STRING_SLOTS) * FZ_SLOT_STRIDE;
            op->args[2] = len_console(r[3]);
        } else if (!ptr_mapped(ptr, arena)) {
            op->args[2] = len_arg(r[3]);      /* rejected before any copy */
        } else {
            op->args[2] = len_small(r[3]);
        }
        op->args[1] = ptr;
        break;
    }
    case UAPI_SYS_EXIT:
        op->args[0] = int_arg(r[1]);
        break;
    case UAPI_SYS_MMAP:
        op->args[0] = ((r[1] & 1u) != 0u) ? 0ull : ptr_any(r[1] >> 8, arena);
        op->args[1] = len_small(r[2]);
        op->args[2] = prot_arg(r[3]);
        op->args[3] = (r[4] & 1u) != 0u
                          ? (UAPI_MAP_PRIVATE | UAPI_MAP_ANONYMOUS)
                          : (UAPI_MAP_SHARED | UAPI_MAP_ANONYMOUS);
        op->args[4] = fd_arg(r[5]);
        op->args[5] = (r[6] % 4u) * 4096ull;
        break;
    case UAPI_SYS_MUNMAP:
        op->args[0] = ptr_sandbox(r[1], arena, FZ_MUNMAP_SPAN,
                                  FZ_MPROTECT_SPAN);
        op->args[1] = len_small(r[2]);
        break;
    case UAPI_SYS_MPROTECT:
        op->args[0] = ptr_sandbox(r[1], arena, FZ_MPROTECT_SPAN, 0ull);
        op->args[1] = len_small(r[2]);
        op->args[2] = prot_arg(r[3]);
        break;
    case UAPI_SYS_WAITPID:
        /* pid -1 blocks until a child completes; that would hang the batch. */
        op->args[0] = (r[1] % 6u == 0u) ? 0ull : int_arg(r[1]);
        op->args[1] = ptr_rw(r[2], arena);
        op->args[2] = (r[3] & 1u) != 0u ? 0ull : r[3];
        break;
    case UAPI_SYS_MEMFD_CREATE:
        op->args[0] = ptr_cstr(r[1], arena);
        op->args[1] = len_small(r[2]);
        break;
    case UAPI_SYS_READ: {
        uint64_t ptr = ptr_any(r[2], arena);

        /*
         * Reads from the console fds can block until input arrives, which
         * would consume the kernel's 30 s init budget. Files and sockets opened
         * by earlier operations are still fair game.
         */
        op->args[0] = (r[1] & 1u) != 0u ? fd_arg(r[1]) : 3ull + (r[1] % 13u);
        op->args[1] = ptr;
        op->args[2] = ptr_mapped(ptr, arena) ? len_small(r[3]) : len_arg(r[3]);
        break;
    }
    case UAPI_SYS_LSEEK:
        op->args[0] = fd_arg(r[1]);
        op->args[1] = (r[2] & 1u) != 0u ? (int64_t)r[2] : (int64_t)len_arg(r[2]);
        op->args[2] = (r[3] % 4u == 0u) ? 0xffffffffull : int_arg(r[3]);
        break;
    case UAPI_SYS_CLOSE:
        op->args[0] = fd_arg(r[1]);
        break;
    case UAPI_SYS_OPEN:
        op->args[0] = ptr_cstr(r[1], arena);
        op->args[1] = open_flags(r[2]);
        op->args[2] = mode_arg(r[3]);
        break;
    case UAPI_SYS_MKDIR:
        op->args[0] = ptr_cstr(r[1], arena);
        op->args[1] = mode_arg(r[2]);
        break;
    case UAPI_SYS_RMDIR:
    case UAPI_SYS_UNLINK:
        op->args[0] = ptr_cstr(r[1], arena);
        break;
    case UAPI_SYS_RENAME:
        op->args[0] = ptr_cstr(r[1], arena);
        op->args[1] = ptr_cstr(r[2], arena);
        break;
    case UAPI_SYS_TRUNCATE:
        op->args[0] = ptr_cstr(r[1], arena);
        op->args[1] = (r[2] & 1u) != 0u ? (int64_t)-1 : (int64_t)len_small(r[2]);
        break;
    case UAPI_SYS_FTRUNCATE:
        op->args[0] = fd_arg(r[1]);
        op->args[1] = (r[2] & 1u) != 0u ? (int64_t)-1 : (int64_t)len_small(r[2]);
        break;
    case UAPI_SYS_GETDENTS:
        op->args[0] = fd_arg(r[1]);
        op->args[1] = ptr_any(r[2], arena);
        op->args[2] = len_small(r[3]);
        break;
    case UAPI_SYS_STAT:
        op->args[0] = ptr_cstr(r[1], arena);
        op->args[1] = ptr_any(r[2], arena);
        break;
    case UAPI_SYS_FSTAT:
        op->args[0] = fd_arg(r[1]);
        op->args[1] = ptr_any(r[2], arena);
        break;
    case UAPI_SYS_FSYNC:
        op->args[0] = fd_arg(r[1]);
        break;
    case UAPI_SYS_CHMOD:
        op->args[0] = ptr_cstr(r[1], arena);
        op->args[1] = mode_arg(r[2]);
        break;
    case UAPI_SYS_MOUNT:
        op->args[0] = ptr_cstr(r[1], arena);
        op->args[1] = ptr_cstr(r[2], arena);
        op->args[2] = ptr_cstr(r[3], arena);
        op->args[3] = int_arg(r[4]);
        break;
    case UAPI_SYS_UMOUNT:
        op->args[0] = ptr_cstr(r[1], arena);
        op->args[1] = int_arg(r[2]);
        break;
    case UAPI_SYS_SOCKET:
        op->args[0] = (r[1] % 4u == 0u)
                          ? int_arg(r[1])
                          : (r[1] & 1u) != 0u ? UAPI_AF_INET : UAPI_AF_INET6;
        op->args[1] = (r[2] % 4u == 0u)
                          ? int_arg(r[2])
                          : (r[2] & 1u) != 0u ? UAPI_SOCK_STREAM
                                             : UAPI_SOCK_DGRAM;
        op->args[2] = (r[3] & 1u) != 0u ? UAPI_IPPROTO_TCP
                                        : (r[3] & 2u) != 0u ? UAPI_IPPROTO_UDP
                                                           : int_arg(r[3]);
        break;
    case UAPI_SYS_BIND:
    case UAPI_SYS_CONNECT:
    case UAPI_SYS_SENDTO: {
        uint32_t length = 0;
        uint64_t address;

        build_sockaddr(arena, r[2], &length);
        address = (uint64_t)arena->arena + FZ_SOCKADDR_OFFSET;
        if (nr == UAPI_SYS_BIND || nr == UAPI_SYS_CONNECT) {
            op->args[0] = fd_arg(r[1]);
            op->args[1] = (r[6] & 1u) != 0u ? address : ptr_any(r[2], arena);
            op->args[2] = (r[6] & 2u) != 0u ? length : len_small(r[3]);
        } else {
            op->args[0] = fd_arg(r[1]);
            op->args[1] = ptr_any(r[2], arena);
            op->args[2] = len_small(r[3]);
            op->args[3] = (r[4] & 1u) != 0u ? UAPI_MSG_DONTWAIT : 0ull;
            op->args[4] = address;
            op->args[5] = length;
        }
        break;
    }
    case UAPI_SYS_LISTEN:
        op->args[0] = fd_arg(r[1]);
        op->args[1] = int_arg(r[2]);
        break;
    case UAPI_SYS_ACCEPT:
        op->args[0] = fd_arg(r[1]);
        op->args[1] = ptr_rw(r[2], arena);
        op->args[2] = ptr_rw(r[3], arena);
        break;
    case UAPI_SYS_RECVFROM:
        op->args[0] = fd_arg(r[1]);
        op->args[1] = ptr_any(r[2], arena);
        op->args[2] = len_small(r[3]);
        op->args[3] = UAPI_MSG_DONTWAIT; /* never block the batch */
        op->args[4] = ptr_any(r[5], arena);
        op->args[5] = ptr_rw(r[6], arena);
        break;
    case UAPI_SYS_SEND:
    case UAPI_SYS_RECV:
        op->args[0] = fd_arg(r[1]);
        op->args[1] = ptr_any(r[2], arena);
        op->args[2] = len_small(r[3]);
        op->args[3] = (nr == UAPI_SYS_RECV) ? UAPI_MSG_DONTWAIT
                                           : (r[4] & 1u) != 0u
                                                 ? UAPI_MSG_DONTWAIT
                                                 : 0ull;
        break;
    case UAPI_SYS_UNSHARE:
        op->args[0] = (r[1] % 3u == 0u) ? int_arg(r[1])
                                        : (r[1] & (UAPI_CLONE_NEWNS |
                                                   UAPI_CLONE_NEWUTS |
                                                   UAPI_CLONE_NEWIPC |
                                                   UAPI_CLONE_NEWUSER |
                                                   UAPI_CLONE_NEWPID |
                                                   UAPI_CLONE_NEWNET));
        break;
    case UAPI_SYS_SETHOSTNAME:
    case UAPI_SYS_SETDOMAINNAME:
        op->args[0] = ptr_cstr(r[1], arena);
        op->args[1] = len_small(r[2]);
        break;
    case UAPI_SYS_GETHOSTNAME:
    case UAPI_SYS_GETDOMAINNAME:
        op->args[0] = ptr_any(r[1], arena);
        op->args[1] = len_small(r[2]);
        break;
    case UAPI_SYS_SETUID:
    case UAPI_SYS_SETGID:
        op->args[0] = int_arg(r[1]);
        break;
    case UAPI_SYS_NSGETID:
        op->args[0] = (r[1] % 3u == 0u) ? int_arg(r[1]) : r[1] % 7u;
        break;
    case UAPI_SYS_MSGGET:
        op->args[0] = (r[1] & 1u) != 0u ? (int64_t)-1 : (int64_t)(r[1] % 64u);
        op->args[1] = (r[2] & 3u) != 0u
                          ? (uint64_t)(UAPI_IPC_CREAT |
                                       ((r[2] & 2u) != 0u ? UAPI_IPC_EXCL : 0u))
                          : int_arg(r[2]);
        break;
    case UAPI_SYS_MSGSND:
        op->args[0] = int_arg(r[1]);
        op->args[1] = ptr_any(r[2], arena);
        op->args[2] = len_small(r[3]);
        op->args[3] = UAPI_IPC_NOWAIT; /* never block the batch */
        break;
    case UAPI_SYS_MSGRCV:
        op->args[0] = int_arg(r[1]);
        op->args[1] = ptr_any(r[2], arena);
        op->args[2] = len_small(r[3]);
        op->args[3] = (r[4] & 1u) != 0u
                          ? 0ull
                          : (uint64_t)((int64_t)(r[4] % 4u) - 1);
        op->args[4] = (uint64_t)(UAPI_IPC_NOWAIT | UAPI_MSG_NOERROR);
        break;
    case UAPI_SYS_MSGCTL:
        op->args[0] = int_arg(r[1]);
        op->args[1] = int_arg(r[2]);
        op->args[2] = ptr_any(r[3], arena);
        break;
    case UAPI_SYS_SCHEDSET:
        op->args[0] = (r[1] % 3u == 0u)
                          ? int_arg(r[1])
                          : (uint64_t)((int64_t)(r[1] % 64u) - 32);
        op->args[1] = (r[2] & 1u) != 0u
                          ? r[2]
                          : UAPI_SCHED_SLICE_DEFAULT_NS + (r[2] % 200000000ull);
        break;
    case UAPI_SYS_SCHEDGET:
    case UAPI_SYS_CAPGET:
    case UAPI_SYS_AUDIT_INFO:
    case UAPI_SYS_SPEC_INFO:
        op->args[0] = ptr_any(r[1], arena);
        break;
    case UAPI_SYS_TRACECTL:
        op->args[0] = int_arg(r[1]);
        op->args[1] = ptr_any(r[2], arena);
        break;
    case UAPI_SYS_TRACEREAD:
        op->args[0] = ptr_any(r[1], arena);
        op->args[1] = len_small(r[2]);
        break;
    case UAPI_SYS_AUDIT_READ:
        op->args[0] = (r[1] & 1u) != 0u ? 0ull : r[1] % 64u;
        op->args[1] = ptr_any(r[2], arena);
        break;
    case UAPI_SYS_AUDIT_STREAM:
        op->args[0] = (r[1] & 1u) != 0u ? 0ull : r[1] % 64u;
        op->args[1] = ptr_any(r[2], arena);
        break;
    case UAPI_SYS_CONTAINER_CREATE:
        op->args[0] = ptr_cstr(r[1], arena);
        op->args[1] = ptr_rw(r[2], arena);
        op->args[2] = (r[3] & 1u) != 0u ? UAPI_CAP_ALL : (r[3] & 0xffffffffull);
        op->args[3] = ptr_rw(r[4], arena);
        break;
    case UAPI_SYS_CONTAINER_ENTER:
    case UAPI_SYS_CONTAINER_DESTROY:
        op->args[0] = int_arg(r[1]);
        break;
    case UAPI_SYS_CONTAINER_INFO:
    case UAPI_SYS_CONTAINER_LIMITS:
        op->args[0] = int_arg(r[1]);
        op->args[1] = ptr_any(r[2], arena);
        break;
    case UAPI_SYS_CONTAINER_ROOTFS:
        op->args[0] = int_arg(r[1]);
        op->args[1] = ptr_any(r[2], arena);
        op->args[2] = len_small(r[3]);
        break;
    case UAPI_SYS_EXECVE:
        /*
         * Never point at a real image: a successful exec would replace the
         * runner mid-batch. A valid argv/envp pair is still generated so the
         * loader's argument validation runs before the path lookup fails.
         */
        op->args[0] = ptr_exec_path(r[1], arena);
        op->args[1] = (r[2] & 1u) != 0u
                          ? (uint64_t)arena->arena + FZ_STRUCT_OFFSET
                          : ptr_any(r[2], arena);
        op->args[2] = (r[3] & 1u) != 0u
                          ? (uint64_t)arena->arena + FZ_STRUCT_OFFSET
                          : ptr_any(r[3], arena);
        break;
    case UAPI_SYS_SIGACTION: {
        uint64_t *action = (uint64_t *)(void *)((uintptr_t)arena->arena +
                                                FZ_STRUCT_OFFSET);
        uint64_t handler;

        switch (r[2] % 3u) {
        case 0:
            handler = UAPI_SIG_DFL;
            break;
        case 1:
            handler = UAPI_SIG_IGN;
            break;
        default:
            handler = (uint64_t)(uintptr_t)fuzz_signal_handler;
            break;
        }
        action[0] = handler;
        action[1] = (r[3] & 1u) != 0u ? UAPI_SIGNAL_SUPPORTED_MASK : 0ull;
        action[2] = (r[3] & 2u) != 0u ? 0xffffffffull : 0ull;
        action[3] = 0ull;
        op->args[0] = (r[1] & 1u) != 0u ? (uint64_t)(r[1] % 32u)
                                        : int_arg(r[1]);
        op->args[1] = (r[4] & 1u) != 0u
                          ? (uint64_t)(uintptr_t)action
                          : ptr_any(r[4], arena);
        op->args[2] = (r[5] & 1u) != 0u
                          ? (uint64_t)arena->arena + FZ_STRUCT_OFFSET + 128u
                          : ptr_any(r[5], arena);
        break;
    }
    case UAPI_SYS_SIGPROCMASK: {
        uint64_t *mask = (uint64_t *)(void *)((uintptr_t)arena->arena +
                                              FZ_SIGMASK_OFFSET);

        *mask = (r[2] & 1u) != 0u
                    ? UAPI_SIGNAL_SUPPORTED_MASK
                    : (r[2] >> 8) & UAPI_SIGNAL_SUPPORTED_MASK;
        op->args[0] = (r[1] % 4u == 0u) ? int_arg(r[1]) : r[1] % 3u;
        op->args[1] = (r[3] & 1u) != 0u
                          ? (uint64_t)(uintptr_t)mask
                          : ptr_any(r[3], arena);
        op->args[2] = (r[4] & 1u) != 0u
                          ? (uint64_t)arena->arena + FZ_STRUCT_OFFSET + 192u
                          : ptr_any(r[4], arena);
        break;
    }
    case UAPI_SYS_SIGPENDING:
        op->args[0] = (r[1] & 1u) != 0u
                          ? (uint64_t)arena->arena + FZ_STRUCT_OFFSET + 192u
                          : ptr_any(r[1], arena);
        break;
    case UAPI_SYS_KILL: {
        uint64_t pid;
        int self;

        if (r[1] % 8u == 0u) {
            pid = 0xffffffffull; /* above INT32_MAX: syscall returns EINVAL */
        } else if ((r[1] & 1u) != 0u) {
            pid = FZ_KILL_SELF;
        } else {
            pid = 0x7fffffffull; /* valid range, no such process */
        }
        self = pid == FZ_KILL_SELF;
        op->args[0] = pid;
        op->args[1] = kill_signal(r[2], self);
        break;
    }
    case UAPI_SYS_SIGRETURN:
        op->args[0] = (r[1] & 1u) != 0u
                          ? (uint64_t)arena->arena + FZ_STRUCT_OFFSET
                          : ptr_any(r[1], arena);
        break;
    case UAPI_SYS_CLONE: {
        uint64_t flags = UAPI_CLONE_THREAD_REQUIRED;
        uint64_t stack = (uint64_t)arena->sandbox + FZ_CLONE_STACK_OFFSET +
                         FZ_CLONE_STACK_SIZE - 64ull;
        uint64_t tls;

        if ((r[2] & 1u) != 0u) {
            flags |= UAPI_CLONE_SETTLS;
        }
        if ((r[2] & 2u) != 0u) {
            flags |= UAPI_CLONE_CHILD_CLEARTID;
        }
        if (r[2] % 8u == 0u) {
            flags = r[2]; /* invalid combinations reach the flag check */
        }
        if (r[3] % 4u == 0u) {
            stack = ptr_any(r[3], arena);
        }
        if ((r[5] & 1u) != 0u) {
            tls = (uint64_t)arena->arena + FZ_STRUCT_OFFSET;
        } else if ((r[5] & 2u) != 0u) {
            tls = 0ull;
        } else {
            tls = ptr_any(r[5], arena);
        }
        op->args[0] = flags;
        op->args[1] = stack;
        op->args[2] = (r[4] & 1u) != 0u
                          ? (uint64_t)arena->arena + FZ_JOIN_OFFSET
                          : ptr_any(r[4], arena);
        op->args[3] = tls;
        break;
    }
    case UAPI_SYS_FUTEX: {
        uint32_t *word = (uint32_t *)(void *)((uintptr_t)arena->arena +
                                              FZ_FUTEX_OFFSET);
        uint64_t operation = (r[2] & 1u) != 0u ? UAPI_FUTEX_WAKE
                                               : UAPI_FUTEX_WAIT;

        op->args[0] = (r[5] % 8u == 0u) ? ptr_any(r[5], arena)
                                        : (uint64_t)(uintptr_t)word;
        op->args[1] = operation;
        op->args[2] = (r[3] & 1u) != 0u ? 0ull : (r[3] >> 8);
        /* Zero is infinite; a short finite timeout keeps WAIT non-blocking. */
        op->args[3] = operation == UAPI_FUTEX_WAIT
                          ? 1ull + (r[4] % 1000000ull)
                          : 0ull;
        break;
    }
    case UAPI_SYS_SET_TID_ADDRESS:
        op->args[0] = (r[1] & 1u) != 0u
                          ? (uint64_t)arena->arena + FZ_TID_OFFSET
                          : ptr_any(r[1], arena);
        break;
    case UAPI_SYS_SECCOMP: /* aggressive mode only */
        /* Keep exit(2), fork(9), waitpid(10) and mmap(6) allowed forever. */
        op->args[0] = r[1] | (1ull << UAPI_SYS_EXIT) | (1ull << 6u) |
                      (1ull << 9u);
        op->args[1] = (r[2] & 1u) != 0u ? 0ull : r[2];
        break;
    case UAPI_SYS_LOCKDOWN_SET: /* aggressive mode only */
        op->args[0] = (r[1] % 4u);
        break;
    case UAPI_SYS_CHROOT:
        op->args[0] = ptr_cstr(r[1], arena);
        break;
    case UAPI_SYS_AUDIT_SYNC:
    case UAPI_SYS_GETPID:
    case UAPI_SYS_GETTID:
    case UAPI_SYS_YIELD:
    case UAPI_SYS_GETUID:
    case UAPI_SYS_GETGID:
    case UAPI_SYS_GETPPID:
    case UAPI_SYS_LOCKDOWN_GET:
        break;
    case UAPI_SYS_ATTEST_QUOTE:
        op->args[0] = ptr_any(r[1], arena);
        op->args[1] = len_small(r[2]);
        op->args[2] = (r[3] & 1u) != 0u ? 0ull : r[3] & 0xffffffffull;
        op->args[3] = ptr_any(r[4], arena);
        op->args[4] = len_small(r[5]);
        op->args[5] = (r[6] & 1u) != 0u ? 0ull : 0xffffffffull;
        break;
    case UAPI_SYS_ATTEST_LOG:
        op->args[0] = int_arg(r[1]);
        op->args[1] = (r[2] & 1u) != 0u ? 0ull : r[2] % 4096u;
        op->args[2] = ptr_any(r[3], arena);
        op->args[3] = len_small(r[4]);
        op->args[4] = (r[5] & 1u) != 0u ? 0ull : 0xffffffffull;
        break;
    case UAPI_SYS_REVOCATION_APPLY:
        op->args[0] = ptr_cstr(r[1], arena);
        op->args[1] = ptr_any(r[2], arena);
        op->args[2] = (r[3] & 1u) != 0u ? 0ull : len_small(r[3]);
        break;
    case UAPI_SYS_SPEC_CONTROL:
        op->args[0] = (r[1] & 1u) != 0u ? 0ull : r[1] % 4u;
        break;
    default:
        /* Unknown or out-of-range syscall: leave the raw draws in place. */
        break;
    }
}
