/*
 * fuzzsys - deterministic black-box syscall fuzzer for the x86-64 kernel.
 *
 * Runs as PID 1 (the kernel launches the first Limine module as init) and
 * forks one short-lived runner child per batch of operations. The supervisor
 * never issues a fuzzed syscall, so a user-mode crash in the runner costs one
 * batch, not the campaign. Kernel panics still take the machine down, which is
 * what the host orchestrator looks for.
 *
 * Every operation is generated from (seed, index) only (see fuzzops.c), so the
 * host can re-run any [start, start+count) window to bisect a crash down to a
 * single syscall invocation.
 *
 * Configuration travels in argv[0], which the kernel sets to the Limine module
 * path, in the form:
 *
 *   boot():/boot/f_<seed:16hex>_<start:8hex>_<count:8hex>[_a].elf
 *
 * When the name does not match (for example a plain `init.elf`), the defaults
 * below are used and the boot line reports that.
 */

#include <stddef.h>
#include <stdint.h>

#include <app.h>
#include <userlib.h>

#include "fuzzproto.h"

/*
 * The kernel's ELF loader rejects a PT_LOAD segment with a zero file size, and
 * a fully read-only image leaves .data empty. One live initialised global keeps
 * the data segment non-empty without affecting the campaign.
 */
static volatile uint64_t fuzz_data_marker = 0x46555a5a5a5a5a5aull;

/* Catch-all handler: returning lets the kernel restorer run sigreturn. */
void fuzz_signal_handler(int signal)
{
    (void)signal;
}

/*
 * Harness failures never exit non-zero: the kernel turns a non-zero init status
 * into a panic, which would be indistinguishable from a real finding. Every
 * failure prints an explicit ABORT line and returns 0 instead.
 */

struct out {
    char buffer[768];
    size_t length;
};

static void out_reset(struct out *out)
{
    out->length = 0;
}

static void out_char(struct out *out, char value)
{
    if (out->length + 1u >= sizeof(out->buffer)) {
        return;
    }
    out->buffer[out->length++] = value;
}

static void out_text(struct out *out, const char *text)
{
    while (*text != '\0') {
        out_char(out, *text);
        text++;
    }
}

static void out_u64(struct out *out, uint64_t value)
{
    char digits[21];
    size_t count = 0;

    if (value == 0) {
        out_char(out, '0');
        return;
    }
    while (value != 0 && count < sizeof(digits)) {
        digits[count++] = (char)('0' + (value % 10u));
        value /= 10u;
    }
    while (count > 0) {
        out_char(out, digits[--count]);
    }
}

static void out_i64(struct out *out, int64_t value)
{
    if (value < 0) {
        out_char(out, '-');
        out_u64(out, (uint64_t)(-(value + 1)) + 1u);
        return;
    }
    out_u64(out, (uint64_t)value);
}

static void out_hex(struct out *out, uint64_t value, uint32_t digits)
{
    static const char hex[] = "0123456789abcdef";

    out_text(out, "0x");
    for (uint32_t i = digits; i > 0; i--) {
        out_char(out, hex[(value >> ((i - 1u) * 4u)) & 0xfu]);
    }
}

static void out_flush(const struct out *out)
{
    if (out->length == 0) {
        return;
    }
    (void)user_write(UAPI_STDOUT_FILENO, out->buffer, out->length);
}

/* ------------------------------------------------------------------ config */

static const char *path_basename(const char *path)
{
    const char *base = path;

    for (const char *cursor = path; *cursor != '\0'; cursor++) {
        if (*cursor == '/') {
            base = cursor + 1;
        }
    }
    return base;
}

static int parse_hex_field(const char **cursor, uint32_t digits, uint64_t *out)
{
    uint64_t value = 0;

    for (uint32_t i = 0; i < digits; i++) {
        char c = **cursor;
        uint32_t nibble;

        if (c >= '0' && c <= '9') {
            nibble = (uint32_t)(c - '0');
        } else if (c >= 'a' && c <= 'f') {
            nibble = (uint32_t)(c - 'a') + 10u;
        } else {
            return 0;
        }
        value = (value << 4) | nibble;
        (*cursor)++;
    }
    *out = value;
    return 1;
}

static int parse_config(const char *argv0, struct fuzz_config *config)
{
    const char *cursor = path_basename(argv0 != NULL ? argv0 : "");
    uint64_t seed, start, count;

    config->seed = FZ_SEED_DEFAULT;
    config->start = 0;
    config->count = FZ_COUNT_DEFAULT;
    config->batch = FZ_BATCH_MAX;
    config->aggressive = 0;

    if (cursor[0] != 'f' || cursor[1] != '_') {
        return 0;
    }
    cursor += 2;
    if (!parse_hex_field(&cursor, 16u, &seed) || *cursor++ != '_') {
        return 0;
    }
    if (!parse_hex_field(&cursor, 8u, &start) || *cursor++ != '_') {
        return 0;
    }
    if (!parse_hex_field(&cursor, 8u, &count)) {
        return 0;
    }
    if (*cursor == '_') {
        cursor++;
        if (*cursor == 'a') {
            config->aggressive = 1;
            cursor++;
        }
    }
    config->seed = seed;
    config->start = start;
    config->count = count;
    return 1;
}

/* ------------------------------------------------------------------ runner */

static inline uint64_t read_tsc(void)
{
    uint32_t low, high;

    __asm__ volatile("rdtsc" : "=a"(low), "=d"(high));
    return ((uint64_t)high << 32) | low;
}

/*
 * clone() resumes the new thread on the supplied stack, so none of this
 * function's stack locals (loop index, shaped operation) are valid there.
 * Decide in assembly and make the child exit before it can read any stack
 * slot; only the parent returns to C.
 */
static long clone_with_child_exit(uint64_t flags, uint64_t child_stack,
                                  uint64_t child_tid, uint64_t tls)
{
    long result;
    register long arg4 __asm__("r10") = (long)tls;

    _Static_assert(UAPI_SYS_EXIT == 2, "child exit trampoline uses syscall 2");
    __asm__ volatile(
        "syscall\n\t"
        "testq %%rax, %%rax\n\t"
        "jnz 1f\n\t"
        "movq $2, %%rax\n\t" /* UAPI_SYS_EXIT */
        "xorl %%edi, %%edi\n\t"
        "syscall\n\t"
        "ud2\n"
        "1:\n\t"
        : "=a"(result)
        : "a"((long)UAPI_SYS_CLONE), "D"((long)flags),
          "S"((long)child_stack), "d"((long)child_tid), "r"(arg4)
        : "rcx", "r11", "memory");

    return result;
}

/*
 * Blocking-syscall guard.
 *
 * A few socket operations block in the kernel for NET_SOCKET_TIMEOUT_MS (5 s)
 * or NET_ACCEPT_TIMEOUT_MS when no peer is ready. On the BSP that consumes the
 * init process's 30 s budget and turns a valid campaign into a fake "init did
 * not exit" panic. Track the fds the runner created and redirect the blocking
 * shapes to an invalid fd; the operation still exercises argument validation
 * and the kernel's error paths, but cannot stall the batch.
 *
 * This state is per runner process. Every batch starts with a fresh fd table
 * (the supervisor only holds fds 0..2), so replaying a window reproduces the
 * same effective arguments.
 */
#define FZ_FD_SLOTS 64u
#define FZ_BAD_FD 0x7fffffffull

struct fz_fd_state {
    uint8_t socket[FZ_FD_SLOTS];
    uint8_t stream[FZ_FD_SLOTS];
    uint8_t listening[FZ_FD_SLOTS];
    uint8_t file[FZ_FD_SLOTS];
};

static void fd_state_clear(struct fz_fd_state *fds, uint64_t fd)
{
    if (fd >= FZ_FD_SLOTS) {
        return;
    }
    fds->socket[fd] = 0;
    fds->stream[fd] = 0;
    fds->listening[fd] = 0;
    fds->file[fd] = 0;
}

static void fd_state_guard(struct fuzz_op *op, const struct fz_fd_state *fds)
{
    uint64_t fd = op->args[0];

    if (fd >= FZ_FD_SLOTS) {
        return;
    }
    switch (op->nr) {
    case UAPI_SYS_ACCEPT:
        /* accept() waits for a connection on a listening stream socket. */
        if (fds->listening[fd]) {
            op->args[0] = FZ_BAD_FD;
        }
        break;
    case UAPI_SYS_CONNECT:
        /* A TCP connect can wait for the 5 s network timeout. */
        if (fds->stream[fd]) {
            op->args[0] = FZ_BAD_FD;
        }
        break;
    case UAPI_SYS_SEND:
    case UAPI_SYS_SENDTO:
    case UAPI_SYS_RECV:
    case UAPI_SYS_RECVFROM:
        /*
         * send/recv carry a flags argument (arg 3). MSG_DONTWAIT keeps the
         * socket path but turns a would-block into -EAGAIN immediately
         * instead of spinning for NET_SOCKET_TIMEOUT_MS.
         */
        if (fds->socket[fd]) {
            op->args[3] |= UAPI_MSG_DONTWAIT;
        }
        break;
    case UAPI_SYS_READ:
        /*
         * read() has no flags: a socket read or a console read waits for
         * input. Regular files (and unknown fds, which fail immediately) are
         * safe.
         */
        if (fds->socket[fd] || fd <= 2u) {
            op->args[0] = FZ_BAD_FD;
        }
        break;
    case UAPI_SYS_WRITE:
        /* Console and file writes are bounded; a TCP write is not. */
        if (fds->stream[fd]) {
            op->args[0] = FZ_BAD_FD;
        }
        break;
    default:
        break;
    }
}

static void fd_state_update(struct fz_fd_state *fds, const struct fuzz_op *op,
                            long result)
{
    uint64_t fd = op->args[0];
    uint64_t newfd = (uint64_t)result;

    if (op->nr == UAPI_SYS_CLOSE) {
        if (result == 0) {
            fd_state_clear(fds, fd);
        }
        return;
    }
    if (result < 0) {
        return;
    }
    switch (op->nr) {
    case UAPI_SYS_SOCKET:
        if (newfd < FZ_FD_SLOTS) {
            fd_state_clear(fds, newfd);
            fds->socket[newfd] = 1;
            fds->stream[newfd] = op->args[1] == UAPI_SOCK_STREAM;
        }
        break;
    case UAPI_SYS_ACCEPT:
        if (newfd < FZ_FD_SLOTS) {
            fd_state_clear(fds, newfd);
            fds->socket[newfd] = 1;
            fds->stream[newfd] = 1;
        }
        break;
    case UAPI_SYS_OPEN:
    case UAPI_SYS_MEMFD_CREATE:
        if (newfd < FZ_FD_SLOTS) {
            fd_state_clear(fds, newfd);
            fds->file[newfd] = 1;
        }
        break;
    case UAPI_SYS_LISTEN:
        if (fd < FZ_FD_SLOTS && fds->stream[fd]) {
            fds->listening[fd] = 1;
        }
        break;
    default:
        break;
    }
}

static void run_batch(const struct fuzz_config *config,
                      volatile struct fuzz_shared *shared,
                      const struct fz_arena *arena)
{
    uint64_t base = shared->base;
    uint64_t count = shared->count;
    struct fz_fd_state fds;

    for (uint32_t i = 0; i < FZ_FD_SLOTS; i++) {
        fds.socket[i] = 0;
        fds.stream[i] = 0;
        fds.listening[i] = 0;
        fds.file[i] = 0;
    }

    for (uint64_t i = 0; i < count; i++) {
        struct fuzz_op op;
        long result;

        fuzz_shape(config->seed, base + i, arena, config->aggressive, &op);

        /*
         * kill() delivery needs the caller's real pid. The generator emits a
         * fixed sentinel so the operation stays a pure function of (seed,
         * index); resolve it here, before publishing the in-flight arguments.
         */
        if (op.nr == UAPI_SYS_KILL && op.args[0] == FZ_KILL_SELF) {
            op.args[0] = (uint64_t)user_getpid();
        }
        fd_state_guard(&op, &fds);

        shared->op_index = base + i;
        shared->op_nr = op.nr;
        for (uint32_t k = 0; k < 6u; k++) {
            shared->op_args[k] = op.args[k];
        }
        shared->progress = i;

        if (op.nr == UAPI_SYS_EXIT) {
            /*
             * exit() is terminal, so exercise it in a grandchild instead of
             * letting it truncate the batch.
             */
            long probe = user_fork();

            if (probe == 0) {
                user_exit((int)op.args[0]);
            }
            if (probe > 0) {
                int ignored = 0;

                (void)user_waitpid(probe, &ignored, 0);
            }
            shared->progress = i + 1u;
            continue;
        }

        {
            uint64_t start_tsc = read_tsc();
            uint64_t magic_before = shared->magic;

            if (op.nr == UAPI_SYS_CLONE) {
                result = clone_with_child_exit(op.args[0], op.args[1],
                                               op.args[2], op.args[3]);
            } else {
                result = user_syscall6((long)op.nr, (long)op.args[0],
                                       (long)op.args[1], (long)op.args[2],
                                       (long)op.args[3], (long)op.args[4],
                                       (long)op.args[5]);
            }

            /*
             * The trampoline already exits the child. This is a safety net
             * in case the kernel ever returns 0 to the original thread.
             */
            if (op.nr == UAPI_SYS_CLONE && result == 0) {
                user_exit(0);
            }
            if (shared->magic != magic_before) {
                struct out note;

                out_reset(&note);
                out_text(&note, "[FUZZ] XORPT op=");
                out_u64(&note, base + i);
                out_text(&note, " nr=");
                out_u64(&note, op.nr);
                out_text(&note, " before=");
                out_hex(&note, magic_before, 16u);
                out_text(&note, " after=");
                out_hex(&note, shared->magic, 16u);
                out_text(&note, " a0=");
                out_hex(&note, op.args[0], 16u);
                out_text(&note, " a1=");
                out_hex(&note, op.args[1], 16u);
                out_text(&note, " a2=");
                out_hex(&note, op.args[2], 16u);
                out_char(&note, '\n');
                out_flush(&note);
                shared->magic = magic_before;
            }
            if (op.nr < FZ_SYS_SLOTS) {
                uint64_t stop_tsc = read_tsc();

                shared->calls[op.nr]++;
                /* The TSC is per-vCPU: a migration can move it backwards, and
                 * the wrapped delta would poison the whole histogram. */
                if (stop_tsc > start_tsc) {
                    shared->cycles[op.nr] += stop_tsc - start_tsc;
                }
            }
        }

        shared->op_ret = result;
        shared->progress = i + 1u;

        /*
         * A fuzzed fork gives the new child a way out before it can interpret
         * any of the remaining batch: only the runner continues. The runner
         * then reaps it immediately, because an unreaped child would hold a
         * process-pool slot and eventually exhaust VM_MAX_PROCESSES.
         */
        if (op.nr == UAPI_SYS_FORK) {
            int ignored = 0;

            if (result == 0) {
                user_exit(0);
            }
            if (result > 0) {
                (void)user_waitpid(result, &ignored, 0);
            }
        }
        fd_state_update(&fds, &op, result);
    }
    user_exit(0);
}

/* -------------------------------------------------------------- supervisor */

static int report_findings(const volatile struct fuzz_shared *shared,
                           uint64_t base, uint64_t count, int status,
                           uint64_t *faults, uint64_t *early_exits)
{
    struct out out;

    if (shared->progress >= count) {
        return 0;
    }

    out_reset(&out);
    if (shared->op_nr == UAPI_SYS_EXIT ||
        status == (int)UAPI_CONTAINER_EXIT_CPU) {
        /*
         * A container CPU quota legitimately terminates the runner with
         * UAPI_CONTAINER_EXIT_CPU (137). That is a fuzzed limit taking effect,
         * not a crash, so report it as an early exit instead of a fault.
         */
        (*early_exits)++;
        out_text(&out, "[FUZZ] EXIT op=");
        out_u64(&out, shared->op_index);
        out_text(&out, " status=");
        out_i64(&out, status);
        out_text(&out, " batch=");
        out_u64(&out, base);
        out_text(&out, " reason=");
        out_text(&out, shared->op_nr == UAPI_SYS_EXIT ? "exit-op"
                                                      : "container-cpu");
        out_char(&out, '\n');
        out_flush(&out);
        return 0;
    }

    (*faults)++;
    out_text(&out, "[FUZZ] FAULT op=");
    out_u64(&out, shared->op_index);
    out_text(&out, " nr=");
    out_u64(&out, shared->op_nr);
    out_text(&out, " args=");
    for (uint32_t i = 0; i < 6u; i++) {
        if (i != 0u) {
            out_char(&out, ',');
        }
        out_hex(&out, shared->op_args[i], 16u);
    }
    out_text(&out, " ret=");
    out_i64(&out, shared->op_ret);
    out_text(&out, " status=");
    out_i64(&out, status);
    out_text(&out, " progress=");
    out_u64(&out, shared->progress);
    out_text(&out, " batch=");
    out_u64(&out, base);
    out_text(&out, " n=");
    out_u64(&out, count);
    out_char(&out, '\n');
    out_flush(&out);
    return 1;
}

static void *map_fixed(uint64_t address, uint64_t length)
{
    void *mapped = user_mmap((void *)(uintptr_t)address, (size_t)length,
                             UAPI_PROT_READ | UAPI_PROT_WRITE,
                             UAPI_MAP_PRIVATE | UAPI_MAP_ANONYMOUS |
                                 UAPI_MAP_FIXED,
                             -1, 0);

    if (mapped == UAPI_MAP_FAILED) {
        mapped = user_mmap(NULL, (size_t)length,
                           UAPI_PROT_READ | UAPI_PROT_WRITE,
                           UAPI_MAP_PRIVATE | UAPI_MAP_ANONYMOUS, -1, 0);
    }
    return mapped;
}

int user_main(long argc, char **argv)
{
    const char *argv0 = (argc > 0 && argv != NULL) ? argv[0] : NULL;
    struct fuzz_config config;
    struct fz_arena arena;
    struct out out;
    uint64_t faults = 0;
    uint64_t early_exits = 0;
    uint64_t batches = 0;
    uint64_t ops = 0;
    uint64_t base;
    int parsed;
    long fd;
    void *shared_page;
    void *arena_page;

    if (fuzz_data_marker != 0x46555a5a5a5a5a5aull) {
        return 0;
    }

    parsed = parse_config(argv0, &config);
    config.batch = config.count < (uint64_t)FZ_BATCH_MAX
                       ? (uint32_t)config.count
                       : FZ_BATCH_MAX;

    out_reset(&out);
    out_text(&out, "[FUZZ] boot seed=");
    out_hex(&out, config.seed, 16u);
    out_text(&out, " start=");
    out_u64(&out, config.start);
    out_text(&out, " count=");
    out_u64(&out, config.count);
    out_text(&out, " batch=");
    out_u64(&out, config.batch);
    out_text(&out, " aggressive=");
    out_u64(&out, config.aggressive);
    out_text(&out, " parsed=");
    out_u64(&out, (uint64_t)(parsed != 0));
    out_text(&out, " argv=");
    out_text(&out, argv0 != NULL ? path_basename(argv0) : "(none)");
    out_char(&out, '\n');
    out_flush(&out);

    /* One shared page: the runner publishes the op in flight and its progress
     * so the supervisor can attribute a crash even after the child is gone. */
    fd = user_memfd_create("fuzzsys", FZ_ARENA_SIZE);
    if (fd < 0) {
        out_reset(&out);
        out_text(&out, "[FUZZ] ABORT reason=memfd\n");
        out_flush(&out);
        return 0;
    }
    shared_page = user_mmap(NULL, FZ_ARENA_SIZE,
                            UAPI_PROT_READ | UAPI_PROT_WRITE, UAPI_MAP_SHARED,
                            (int)fd, 0);
    if (shared_page == UAPI_MAP_FAILED) {
        out_reset(&out);
        out_text(&out, "[FUZZ] ABORT reason=shared-mapping\n");
        out_flush(&out);
        return 0;
    }
    /*
     * Drop the handle now that the mapping exists. A fuzzed write(fd=3, ...)
     * would otherwise land in the memfd backing this very page and corrupt the
     * campaign state from user space.
     */
    (void)user_close((int)fd);

    arena_page = map_fixed(FZ_ARENA_BASE, FZ_ARENA_SIZE);
    if (arena_page == UAPI_MAP_FAILED) {
        out_reset(&out);
        out_text(&out, "[FUZZ] ABORT reason=arena\n");
        out_flush(&out);
        return 0;
    }
    arena.arena = (uintptr_t)arena_page;
    {
        void *sandbox = map_fixed(FZ_SANDBOX_BASE, FZ_SANDBOX_SIZE);

        if (sandbox == UAPI_MAP_FAILED) {
            out_reset(&out);
            out_text(&out, "[FUZZ] ABORT reason=sandbox\n");
            out_flush(&out);
            return 0;
        }
        arena.sandbox = (uintptr_t)sandbox;
    }
    fuzz_arena_init(&arena);

    /*
     * Install a harmless handler for every catchable signal before forking
     * runners. Fuzzed kill(self, sig) then exercises delivery and the signal
     * frame/restorer path without ending the batch. SIGKILL and SIGSTOP stay
     * untouched; the generator only aims those at invalid pids.
     */
    for (int sig = 1; sig <= (int)UAPI_SIGNAL_MAX; sig++) {
        struct uapi_sigaction action;

        if (sig == UAPI_SIGKILL || sig == UAPI_SIGSTOP) {
            continue;
        }
        if ((UAPI_SIGNAL_SUPPORTED_MASK & UAPI_SIGNAL_BIT(sig)) == 0ull) {
            continue;
        }
        action.handler = (uint64_t)(uintptr_t)fuzz_signal_handler;
        action.mask = 0ull;
        action.flags = 0ull;
        action.reserved = 0ull;
        (void)user_sigaction(sig, &action, NULL);
    }

    {
        volatile struct fuzz_shared *shared =
            (volatile struct fuzz_shared *)shared_page;

        shared->magic = FZ_SHARED_MAGIC;
        shared->progress = 0;
        shared->op_index = 0;
        shared->op_nr = 0;

        out_reset(&out);
        out_text(&out, "[FUZZ] ready arena=");
        out_hex(&out, (uint64_t)arena.arena, 16u);
        out_text(&out, " sandbox=");
        out_hex(&out, (uint64_t)arena.sandbox, 16u);
        out_text(&out, " shared=");
        out_hex(&out, (uint64_t)(uintptr_t)shared_page, 16u);
        out_text(&out, " pid=");
        out_i64(&out, user_getpid());
        out_char(&out, '\n');
        out_flush(&out);

        for (base = config.start; base < config.start + config.count;) {
            uint64_t remaining = config.start + config.count - base;
            uint64_t count = remaining < config.batch ? remaining
                                                      : config.batch;
            long pid;
            int status = -1;
            long reaped;

            shared->base = base;
            shared->count = count;
            shared->progress = 0;

            out_reset(&out);
            out_text(&out, "[FB] base=");
            out_u64(&out, base);
            out_text(&out, " n=");
            out_u64(&out, count);
            out_char(&out, '\n');
            out_flush(&out);

            pid = user_fork();
            if (pid == 0) {
                run_batch(&config, shared, &arena);
            }
            if (pid < 0) {
                out_reset(&out);
                out_text(&out, "[FUZZ] ABORT reason=fork\n");
                out_flush(&out);
                return 0;
            }
            shared->runner_pid = (uint64_t)pid;

            reaped = user_waitpid(pid, &status, 0);
            if (reaped < 0) {
                out_reset(&out);
                out_text(&out, "[FUZZ] ABORT reason=waitpid\n");
                out_flush(&out);
                return 0;
            }

            if (shared->magic != FZ_SHARED_MAGIC) {
                out_reset(&out);
                out_text(&out, "[FUZZ] CORRUPT batch=");
                out_u64(&out, base);
                out_text(&out, " magic=");
                out_hex(&out, shared->magic, 16u);
                out_char(&out, '\n');
                out_flush(&out);
                shared->magic = FZ_SHARED_MAGIC;
            }
            (void)report_findings(shared, base, count, status, &faults,
                                  &early_exits);
            batches++;
            ops += shared->progress;
            base += count;
        }

        out_reset(&out);
        out_text(&out, "[FUZZ] SUMMARY seed=");
        out_hex(&out, config.seed, 16u);
        out_text(&out, " start=");
        out_u64(&out, config.start);
        out_text(&out, " requested=");
        out_u64(&out, config.count);
        out_text(&out, " ops=");
        out_u64(&out, ops);
        out_text(&out, " batches=");
        out_u64(&out, batches);
        out_text(&out, " faults=");
        out_u64(&out, faults);
        out_text(&out, " exits=");
        out_u64(&out, early_exits);
        out_char(&out, '\n');
        out_flush(&out);

        /* Five most expensive syscall numbers by total cycles. */
        for (uint32_t rank = 0; rank < 5u; rank++) {
            uint32_t best = 0;
            uint64_t best_cycles = 0;

            for (uint32_t nr = 1; nr < FZ_SYS_SLOTS; nr++) {
                if (shared->calls[nr] == 0) {
                    continue;
                }
                if (shared->cycles[nr] > best_cycles) {
                    best_cycles = shared->cycles[nr];
                    best = nr;
                }
            }
            if (best == 0 || best_cycles == 0) {
                break;
            }
            out_reset(&out);
            out_text(&out, "[FUZZ] TOP nr=");
            out_u64(&out, best);
            out_text(&out, " calls=");
            out_u64(&out, shared->calls[best]);
            out_text(&out, " cycles=");
            out_u64(&out, best_cycles);
            out_char(&out, '\n');
            out_flush(&out);
            shared->cycles[best] = 0; /* consume, so each rank picks a new one */
        }

        out_reset(&out);
        out_text(&out, "[FUZZ] done\n");
        out_flush(&out);
    }
    return 0;
}
