#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <app.h>
#include <userlib.h>

static int m20_failures;
static volatile uint32_t m20_overflow_index = 32u;

__attribute__((noinline)) static void m20_canary_overflow(void)
{
    volatile uint8_t buffer[32];

    for (uint32_t i = 0; i < 32; i++) {
        buffer[i] = (uint8_t)i;
    }
    /* The saved canary sits immediately above this 32-byte frame object. */
    for (uint32_t i = 0; i < 32; i++) {
        buffer[m20_overflow_index + i] = 0;
    }
    buffer[1] = buffer[0];
}

static size_t m20_strlen(const char *text)
{
    size_t length = 0;

    while (text[length] != '\0') {
        length++;
    }
    return length;
}

static void m20_print(const char *text)
{
    (void)user_write(1, text, m20_strlen(text));
}

static void m20_check(bool condition, const char *name)
{
    if (!condition) {
        m20_print("m20: FAIL ");
        m20_print(name);
        m20_print("\n");
        m20_failures++;
    }
}

static bool m20_find_recent(uint32_t type, struct uapi_audit_record *result)
{
    struct uapi_audit_info info;

    if (user_audit_info(&info) != 0 || info.latest == 0 ||
        info.oldest == 0) {
        return false;
    }
    for (uint64_t sequence = info.latest; sequence >= info.oldest;
         sequence--) {
        struct uapi_audit_record record;

        if (user_audit_read(sequence, &record) == 1 &&
            record.type == type) {
            *result = record;
            return true;
        }
        if (sequence == info.oldest) {
            break;
        }
    }
    return false;
}

int user_main(long argc, char **argv)
{
    struct uapi_audit_info info;
    struct uapi_audit_record record;
    struct uapi_audit_record denied;
    struct uapi_audit_entry streamed;
    uint64_t checked = 0;
    long streamed_result;
    long level;
    long child;
    int status = 0;

    (void)argc;
    (void)argv;

    m20_check(user_audit_info(NULL) == -UAPI_EFAULT,
              "audit_info rejects NULL");
    m20_check(user_audit_info(&info) == 0, "audit_info succeeds");
    m20_check(info.capacity == UAPI_AUDIT_RING_CAPACITY,
              "audit capacity");
    m20_check(info.latest >= 1, "audit has records");
    m20_check(info.oldest >= 1, "audit oldest");
    m20_check(info.latest - info.oldest + 1u <= info.capacity,
              "audit window bounded");

    m20_check(user_audit_read(0, &record) == 0, "audit rejects zero");
    m20_check(user_audit_read(info.latest + 1u, &record) == 0,
              "audit rejects future");
    m20_check(user_audit_read(info.oldest, NULL) == -UAPI_EFAULT,
              "audit rejects NULL record");
    m20_check(user_audit_stream(0, NULL) == -UAPI_EFAULT,
              "audit_stream rejects NULL entry");
    streamed_result = user_audit_stream(0, &streamed);
    m20_check(streamed_result == 0 || streamed_result == 1,
              "audit_stream reports retained state");
    if (streamed_result == 1) {
        m20_check(streamed.boot_id >= 1, "audit_stream boot id");
        m20_check(streamed.sequence >= 1, "audit_stream sequence");
    }
    m20_check(user_audit_stream(UINT64_MAX, &streamed) == 0,
              "audit_stream stops past the retained end");

    for (uint64_t sequence = info.oldest; sequence <= info.latest;
         sequence++) {
        m20_check(user_audit_read(sequence, &record) == 1,
                  "audit record readable");
        m20_check(record.sequence == sequence, "audit sequence matches");
        checked++;
    }
    m20_check(checked == info.latest - info.oldest + 1u,
              "audit window complete");
    m20_check(m20_find_recent(UAPI_AUDIT_TYPE_LOCKDOWN_SET, &record),
              "lockdown set record visible");
    m20_check(record.status == 0, "lockdown set status");
    m20_check(record.subject <= UAPI_LOCKDOWN_MAX, "lockdown set subject");

    level = user_lockdown_get();
    m20_check(level >= (long)UAPI_LOCKDOWN_NONE &&
              level <= (long)UAPI_LOCKDOWN_MAX, "lockdown level range");
    m20_check(user_lockdown_set((unsigned int)level) == 0,
              "lockdown idempotent set");
    m20_check(user_lockdown_set(UAPI_LOCKDOWN_MAX + 1u) == -UAPI_EINVAL,
              "lockdown rejects invalid level");

    if (level > (long)UAPI_LOCKDOWN_NONE) {
        m20_check(user_lockdown_set((unsigned int)(level - 1)) ==
                  -UAPI_EPERM, "lockdown rejects downgrade");
        m20_check(m20_find_recent(UAPI_AUDIT_TYPE_LOCKDOWN_DENIED,
                                  &denied), "downgrade denial audited");
        m20_check(denied.status == -UAPI_EPERM,
                  "downgrade denial status");
        m20_check(denied.subject == (uint64_t)(level - 1),
                  "downgrade denial subject");
        m20_check(denied.detail == (uint64_t)level,
                  "downgrade denial detail");
    }

    child = user_fork();
    if (child == 0) {
        struct uapi_audit_info child_info;
        struct uapi_audit_record child_record;
        struct uapi_audit_entry child_entry;

        if (user_unshare(UAPI_CLONE_NEWUSER) != 0) {
            user_exit(101);
        }
        if (user_lockdown_get() != level) {
            user_exit(102);
        }
        if (user_audit_info(&child_info) != -UAPI_EPERM) {
            user_exit(103);
        }
        if (user_audit_read(1, &child_record) != -UAPI_EPERM) {
            user_exit(104);
        }
        if (user_lockdown_set((unsigned int)level) != -UAPI_EPERM) {
            user_exit(105);
        }
        if (user_audit_sync() != -UAPI_EPERM) {
            user_exit(106);
        }
        if (user_audit_stream(0, &child_entry) != -UAPI_EPERM) {
            user_exit(107);
        }
        user_exit(0);
    }
    m20_check(child > 0, "fork privilege probe");
    if (child > 0) {
        m20_check(user_waitpid(child, &status, 0) == child,
                  "wait privilege probe");
        m20_check(status == 0, "privilege probe checks");
    }

    m20_check(m20_find_recent(UAPI_AUDIT_TYPE_LOCKDOWN_PRIVILEGE,
                              &denied), "privilege denial audited");
    m20_check(denied.status == -UAPI_EPERM, "privilege denial status");
    m20_check(denied.subject == (uint64_t)level,
              "privilege denial subject");
    m20_check(denied.detail == (uint64_t)level,
              "privilege denial detail");

    child = user_fork();
    if (child == 0) {
        m20_canary_overflow();
        /* A working canary must never let this path run. */
        user_exit(120);
    }
    m20_check(child > 0, "fork canary probe");
    if (child > 0) {
        status = -1;
        m20_check(user_waitpid(child, &status, 0) == child,
                  "wait canary probe");
        m20_check(status == UAPI_USER_STACK_GUARD_FAILURE,
                  "user stack canary fail status");
    }

    if (m20_failures == 0) {
        m20_print("m20: ring-3 audit/lockdown checks passed\n");
        m20_print("m20: user stack canary check passed\n");
    }
    return m20_failures == 0 ? 0 : 1;
}
