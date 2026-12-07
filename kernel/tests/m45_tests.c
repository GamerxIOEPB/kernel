#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/revocation.h>
#include <uapi/spec.h>
#include <uapi/syscall.h>

#include <kernel/audit.h>
#include <kernel/block.h>
#include <kernel/keyseal.h>
#include <kernel/kfs.h>
#include <kernel/ktest.h>
#include <kernel/log.h>
#include <kernel/m45_tests.h>
#include <kernel/module_keyring.h>
#include <kernel/module_loader.h>
#include <kernel/revocation.h>
#include <kernel/speculation.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/user.h>
#include <kernel/vfs.h>

#include "m45_revocation_fixtures.h"

#define M45_STORE_DIR "/m45"
#define M45_BUNDLE_PATH "/m45/revocations.bundle"
#define M45_SEALED_PATH "/m45/keys.sealed"
#define M45_PLAINTEXT_PATH "/m45/keys.store"
#define M45_TOOL_PATH "/bin/revocationctl"
#define M45_MODULE_PATH "/bin/m45module"
#define M45_TOOL_BYTES (64u * 1024u)
#define M45_MODULE_BYTES (64u * 1024u)

static uint8_t m45_tool_elf[M45_TOOL_BYTES];
static uint8_t m45_module_elf[M45_MODULE_BYTES];
static bool m45_store_mounted;
static bool m45_module_read;
static size_t m45_module_size;

static struct vfs_cred m45_root_cred(void)
{
    struct vfs_cred cred = {0u, 0u};

    return cred;
}

static uint64_t m45_audit_count(uint64_t since, uint32_t type, int32_t status)
{
    uint64_t latest = audit_sequence();
    uint64_t count = 0u;

    for (uint64_t sequence = since + 1u; sequence <= latest; sequence++) {
        struct audit_record record;

        if (audit_read(sequence, &record) && record.type == type &&
            record.status == status) {
            count++;
        }
    }
    return count;
}

static bool m45_provision_fixture_keys(void)
{
    const char *error = NULL;

    if (module_keyring_provision(M45_TEST_KEY_A_ID, m45_test_key_a_modulus,
                                 sizeof(m45_test_key_a_modulus),
                                 m45_test_key_a_fingerprint, &error) != 0) {
        pr_error("m45: key A provision failed: %s",
                 error != NULL ? error : "unknown error");
        return false;
    }
    error = NULL;
    if (module_keyring_provision(M45_TEST_KEY_B_ID, m45_test_key_b_modulus,
                                 sizeof(m45_test_key_b_modulus),
                                 m45_test_key_b_fingerprint, &error) != 0) {
        pr_error("m45: key B provision failed: %s",
                 error != NULL ? error : "unknown error");
        return false;
    }
    return true;
}

static void m45_setup(void)
{
    module_keyring_test_reset();
    revocation_test_reset();
    KTEST_ASSERT(m45_provision_fixture_keys());
    KTEST_ASSERT(module_keyring_revocation_serial() == 0u);
}

static int m45_apply(const uint8_t *bundle, size_t size, bool persist,
                     const char **error)
{
    return revocation_apply_buffer(bundle, size, persist, error);
}

static int m45_acquire(uint32_t id)
{
    struct module_key_material material;
    const char *error = NULL;

    return module_keyring_acquire(id, &material, &error);
}

static bool m45_mount_store(void)
{
    struct block_device *device;
    struct uapi_stat status;

    if (m45_store_mounted) {
        return true;
    }
    device = block_find("ram1");
    if (device == NULL) {
        return false;
    }
    if (!kfs_is_formatted(device) && !kfs_format(device)) {
        return false;
    }
    if (vfs_mkdir(M45_STORE_DIR, 0755u, m45_root_cred()) != 0 &&
        vfs_stat(M45_STORE_DIR, &status, m45_root_cred()) != 0) {
        return false;
    }
    if (!vfs_mount_kfs(M45_STORE_DIR, device)) {
        return false;
    }
    m45_store_mounted = true;
    return true;
}

static bool m45_write_file(const char *path, const void *data, size_t size)
{
    struct vfs_file *file = NULL;
    int status;

    status = vfs_open(path, UAPI_O_CREAT | UAPI_O_TRUNC | UAPI_O_WRONLY,
                      0600u, m45_root_cred(), &file);
    if (status != 0) {
        return false;
    }
    if (vfs_write(file, 0, data, size) != (long)size) {
        vfs_file_put(file);
        return false;
    }
    status = vfs_fsync(file);
    vfs_file_put(file);
    return status == 0;
}

static bool m45_file_exists(const char *path)
{
    struct uapi_stat status;

    return vfs_stat(path, &status, m45_root_cred()) == 0;
}

static long m45_read_elf(const char *path, uint8_t *buffer, size_t capacity)
{
    struct vfs_file *file = NULL;
    long length;

    if (vfs_open(path, UAPI_O_RDONLY, 0u, m45_root_cred(), &file) != 0) {
        return -1;
    }
    length = vfs_read(file, 0, buffer, capacity);
    vfs_file_put(file);
    if (length <= 0 || (size_t)length >= capacity) {
        return -1;
    }
    return length;
}

static bool m45_run_tool(const char *command, int expected_status)
{
    static struct user_process process;
    const char *error = NULL;
    long length;

    length = m45_read_elf(M45_TOOL_PATH, m45_tool_elf, sizeof(m45_tool_elf));
    if (length <= 0) {
        pr_error("m45: revocationctl read failed");
        return false;
    }
    memset(&process, 0, sizeof(process));
    if (!user_process_load(&process, m45_tool_elf, (size_t)length, command,
                           &error)) {
        pr_error("m45: revocationctl load failed: %s",
                 error != NULL ? error : "unknown error");
        return false;
    }
    if (!user_process_start(&process)) {
        user_process_destroy(&process);
        return false;
    }
    if (!user_process_wait(&process, 60u)) {
        user_process_destroy(&process);
        return false;
    }
    pr_info("m45: revocationctl command=\"%s\" status=%d", command,
            process.exit_status);
    if (process.exit_status != expected_status) {
        user_process_destroy(&process);
        return false;
    }
    user_process_destroy(&process);
    return true;
}

static bool m45_load_module_fixture(void)
{
    long length;

    if (m45_module_read) {
        return true;
    }
    length = m45_read_elf(M45_MODULE_PATH, m45_module_elf,
                          sizeof(m45_module_elf));
    if (length <= 0) {
        return false;
    }
    m45_module_size = (size_t)length;
    m45_module_read = true;
    return true;
}

static bool m45_module_load_succeeds(void)
{
    const char *error = NULL;
    int status;

    if (!m45_load_module_fixture()) {
        return false;
    }
    status = kmod_load_selftest_verified("m45sample", m45_module_elf,
                                         m45_module_size, &error);
    if (status != 0) {
        pr_info("m45: module load denied: %s",
                error != NULL ? error : "unknown error");
        return false;
    }
    if (!kmod_is_loaded("m45sample") || kmod_unload("m45sample") != 0) {
        return false;
    }
    return true;
}

static bool m45_module_load_denied(void)
{
    const char *error = NULL;
    int status;

    if (!m45_load_module_fixture()) {
        return false;
    }
    error = NULL;
    status = kmod_load_selftest_verified("m45sample", m45_module_elf,
                                         m45_module_size, &error);
    pr_info("m45: revoked module load status=%d error=%s", status,
            error != NULL ? error : "none");
    return status != 0 && !kmod_is_loaded("m45sample");
}

void m45_test_import(void)
{
    uint64_t audit_start;
    const char *error = NULL;
    struct module_keyring_stats stats;

    m45_setup();
    audit_start = audit_sequence();

    KTEST_ASSERT(m45_apply(m45_bundle_valid_a, sizeof(m45_bundle_valid_a),
                           false, &error) == 0);
    KTEST_ASSERT(module_keyring_revocation_serial() == 1u);
    KTEST_ASSERT(m45_acquire(M45_TEST_KEY_A_ID) ==
                 -UAPI_EACCES);
    KTEST_ASSERT(m45_acquire(M45_TEST_KEY_B_ID) == 0);

    error = NULL;
    KTEST_ASSERT(m45_apply(m45_bundle_valid_b, sizeof(m45_bundle_valid_b),
                           false, &error) == 0);
    KTEST_ASSERT(module_keyring_revocation_serial() == 2u);
    KTEST_ASSERT(m45_acquire(M45_TEST_KEY_A_ID) ==
                 -UAPI_EACCES);
    KTEST_ASSERT(m45_acquire(M45_TEST_KEY_B_ID) ==
                 -UAPI_EACCES);

    module_keyring_snapshot(&stats);
    KTEST_ASSERT(stats.revoked == 2u);
    KTEST_ASSERT(stats.revocation_serial == 2u);
    KTEST_ASSERT(stats.revocation_applies == 2u);
    KTEST_ASSERT(m45_audit_count(audit_start, AUDIT_TYPE_REVOCATION_APPLIED,
                                 0) >= 2u);

    pr_info("m45: import serial=%llu revoked=%u applies=%llu",
            (unsigned long long)module_keyring_revocation_serial(),
            stats.revoked,
            (unsigned long long)stats.revocation_applies);
}

void m45_test_replay(void)
{
    uint64_t audit_start;
    const char *error = NULL;

    m45_setup();
    KTEST_ASSERT(m45_apply(m45_bundle_valid_a, sizeof(m45_bundle_valid_a),
                           false, &error) == 0);
    KTEST_ASSERT(module_keyring_revocation_serial() == 1u);

    audit_start = audit_sequence();
    error = NULL;
    KTEST_ASSERT(m45_apply(m45_bundle_valid_a, sizeof(m45_bundle_valid_a),
                           false, &error) == -UAPI_EACCES);
    KTEST_ASSERT(module_keyring_revocation_serial() == 1u);
    KTEST_ASSERT(m45_acquire(M45_TEST_KEY_B_ID) == 0);

    error = NULL;
    KTEST_ASSERT(m45_apply(m45_bundle_valid_b, sizeof(m45_bundle_valid_b),
                           false, &error) == 0);
    KTEST_ASSERT(module_keyring_revocation_serial() == 2u);

    error = NULL;
    KTEST_ASSERT(m45_apply(m45_bundle_valid_a, sizeof(m45_bundle_valid_a),
                           false, &error) == -UAPI_EACCES);
    error = NULL;
    KTEST_ASSERT(m45_apply(m45_bundle_valid_b, sizeof(m45_bundle_valid_b),
                           false, &error) == -UAPI_EACCES);
    error = NULL;
    KTEST_ASSERT(m45_apply(m45_bundle_zero_serial,
                           sizeof(m45_bundle_zero_serial), false,
                           &error) == -UAPI_EINVAL);
    KTEST_ASSERT(module_keyring_revocation_serial() == 2u);
    KTEST_ASSERT(m45_audit_count(audit_start, AUDIT_TYPE_REVOCATION_DENIED,
                                 -UAPI_EACCES) >= 3u);
    KTEST_ASSERT(m45_audit_count(audit_start, AUDIT_TYPE_REVOCATION_DENIED,
                                 -UAPI_EINVAL) >= 1u);

    pr_info("m45: replay serial=%llu stale_denials=3",
            (unsigned long long)module_keyring_revocation_serial());
}

void m45_test_signature(void)
{
    uint8_t modified[sizeof(m45_bundle_valid_a)];
    uint64_t audit_start;
    const char *error = NULL;

    m45_setup();
    audit_start = audit_sequence();

    KTEST_ASSERT(m45_apply(m45_bundle_wrong_key,
                           sizeof(m45_bundle_wrong_key), false,
                           &error) == -UAPI_EACCES);
    error = NULL;
    KTEST_ASSERT(m45_apply(m45_bundle_bad_issuer,
                           sizeof(m45_bundle_bad_issuer), false,
                           &error) == -UAPI_EACCES);
    error = NULL;
    KTEST_ASSERT(m45_apply(m45_bundle_self, sizeof(m45_bundle_self), false,
                           &error) == -UAPI_EACCES);

    memcpy(modified, m45_bundle_valid_a, sizeof(modified));
    modified[sizeof(modified) - 1u] ^= 0x01u;
    error = NULL;
    KTEST_ASSERT(m45_apply(modified, sizeof(modified), false, &error) ==
                 -UAPI_EACCES);
    error = NULL;
    KTEST_ASSERT(m45_apply(m45_bundle_valid_a,
                           sizeof(m45_bundle_valid_a) - 1u, false,
                           &error) == -UAPI_EINVAL);
    error = NULL;
    KTEST_ASSERT(m45_apply(m45_bundle_bad_version,
                           sizeof(m45_bundle_bad_version), false,
                           &error) == -UAPI_EINVAL);
    error = NULL;
    KTEST_ASSERT(m45_apply(m45_bundle_bad_entry_flags,
                           sizeof(m45_bundle_bad_entry_flags), false,
                           &error) == -UAPI_EINVAL);
    error = NULL;
    KTEST_ASSERT(m45_apply(m45_bundle_duplicate,
                           sizeof(m45_bundle_duplicate), false,
                           &error) == -UAPI_EINVAL);
    error = NULL;
    KTEST_ASSERT(m45_apply(m45_bundle_conflict,
                           sizeof(m45_bundle_conflict), false,
                           &error) == -UAPI_EINVAL);
    error = NULL;
    KTEST_ASSERT(m45_apply(m45_bundle_unknown_key,
                           sizeof(m45_bundle_unknown_key), false,
                           &error) == -UAPI_EINVAL);
    error = NULL;
    KTEST_ASSERT(m45_apply(m45_bundle_mismatch,
                           sizeof(m45_bundle_mismatch), false,
                           &error) == -UAPI_EINVAL);

    KTEST_ASSERT(module_keyring_revocation_serial() == 0u);
    KTEST_ASSERT(m45_acquire(M45_TEST_KEY_A_ID) == 0);
    KTEST_ASSERT(m45_acquire(M45_TEST_KEY_B_ID) == 0);
    KTEST_ASSERT(m45_audit_count(audit_start, AUDIT_TYPE_REVOCATION_DENIED,
                                 -UAPI_EACCES) >= 4u);
    KTEST_ASSERT(m45_audit_count(audit_start, AUDIT_TYPE_REVOCATION_DENIED,
                                 -UAPI_EINVAL) >= 7u);

    error = NULL;
    KTEST_ASSERT(m45_apply(m45_bundle_valid_a, sizeof(m45_bundle_valid_a),
                           false, &error) == 0);
    KTEST_ASSERT(module_keyring_revocation_serial() == 1u);

    pr_info("m45: signature denials=11 tampered=1 truncated=1 serial=%llu",
            (unsigned long long)module_keyring_revocation_serial());
}

void m45_test_persist(void)
{
    const char *error = NULL;

    m45_setup();
    KTEST_ASSERT(m45_mount_store());
    KTEST_ASSERT(m45_module_load_succeeds());

    keyseal_test_reset();
    KTEST_ASSERT(keyseal_test_apply_paths(M45_SEALED_PATH, M45_PLAINTEXT_PATH,
                                          KEYSEAL_MODE_OFF,
                                          TPM_SEAL_POLICY_PCR7_10) == 0);
    KTEST_ASSERT(m45_write_file(M45_BUNDLE_PATH, m45_bundle_valid_a,
                                sizeof(m45_bundle_valid_a)));
    KTEST_ASSERT(m45_run_tool("apply " M45_BUNDLE_PATH, 0));
    KTEST_ASSERT(module_keyring_revocation_serial() == 1u);
    KTEST_ASSERT(m45_acquire(M45_TEST_KEY_A_ID) ==
                 -UAPI_EACCES);
    KTEST_ASSERT(m45_file_exists(M45_PLAINTEXT_PATH));

    /* A failed persistence step must roll back the serial and every slot. */
    keyseal_test_reset();
    KTEST_ASSERT(keyseal_test_apply_paths("/m45/missing/keys.sealed",
                                          "/m45/missing/keys.store",
                                          KEYSEAL_MODE_OFF,
                                          TPM_SEAL_POLICY_PCR7_10) == 0);
    error = NULL;
    KTEST_ASSERT(m45_apply(m45_bundle_valid_c, sizeof(m45_bundle_valid_c),
                           true, &error) != 0);
    KTEST_ASSERT(module_keyring_revocation_serial() == 1u);
    KTEST_ASSERT(m45_acquire(M45_TEST_KEY_B_ID) == 0);

    /* Simulate a reboot: reset the live keyring and reload the saved store. */
    module_keyring_test_reset();
    revocation_test_reset();
    keyseal_test_reset();
    KTEST_ASSERT(keyseal_test_apply_paths(M45_SEALED_PATH, M45_PLAINTEXT_PATH,
                                          KEYSEAL_MODE_OFF,
                                          TPM_SEAL_POLICY_PCR7_10) == 0);
    error = NULL;
    KTEST_ASSERT(module_keyring_store_load(M45_PLAINTEXT_PATH, &error) == 0);
    KTEST_ASSERT(module_keyring_revocation_serial() == 1u);
    KTEST_ASSERT(m45_acquire(M45_TEST_KEY_A_ID) ==
                 -UAPI_EACCES);
    KTEST_ASSERT(m45_acquire(M45_TEST_KEY_B_ID) == 0);
    error = NULL;
    KTEST_ASSERT(module_keyring_provision(M45_TEST_KEY_A_ID,
                                          m45_test_key_a_modulus,
                                          sizeof(m45_test_key_a_modulus),
                                          m45_test_key_a_fingerprint,
                                          &error) == -UAPI_EEXIST);
    error = NULL;
    KTEST_ASSERT(module_keyring_provision(M45_TEST_KEY_A_ID + 2u,
                                          m45_test_key_a_modulus,
                                          sizeof(m45_test_key_a_modulus),
                                          m45_test_key_a_fingerprint,
                                          &error) == -UAPI_EEXIST);
    KTEST_ASSERT(m45_module_load_denied());

    KTEST_ASSERT(m45_run_tool("status", 0));

    /* A newer bundle advances the persisted serial and tombstones. */
    KTEST_ASSERT(m45_write_file(M45_BUNDLE_PATH, m45_bundle_valid_b,
                                sizeof(m45_bundle_valid_b)));
    KTEST_ASSERT(m45_run_tool("apply " M45_BUNDLE_PATH, 0));
    KTEST_ASSERT(module_keyring_revocation_serial() == 2u);

    module_keyring_test_reset();
    revocation_test_reset();
    keyseal_test_reset();
    KTEST_ASSERT(keyseal_test_apply_paths(M45_SEALED_PATH, M45_PLAINTEXT_PATH,
                                          KEYSEAL_MODE_OFF,
                                          TPM_SEAL_POLICY_PCR7_10) == 0);
    error = NULL;
    KTEST_ASSERT(module_keyring_store_load(M45_PLAINTEXT_PATH, &error) == 0);
    KTEST_ASSERT(module_keyring_revocation_serial() == 2u);
    KTEST_ASSERT(m45_acquire(M45_TEST_KEY_A_ID) ==
                 -UAPI_EACCES);
    KTEST_ASSERT(m45_acquire(M45_TEST_KEY_B_ID) ==
                 -UAPI_EACCES);
    KTEST_ASSERT(m45_module_load_denied());

    keyseal_test_reset();
    pr_info("m45: persist serial=%llu tombstones=2 plaintext=%u reboot=ok",
            (unsigned long long)module_keyring_revocation_serial(),
            m45_file_exists(M45_PLAINTEXT_PATH) ? 1u : 0u);
}

void m45_test_syscall_table(void)
{
    struct uapi_spec_info info;
    struct uapi_revocation_status status;
    uint64_t audit_start;
    const char *error = NULL;

    module_keyring_test_reset();
    revocation_test_reset();
    KTEST_ASSERT(m45_provision_fixture_keys());

    KTEST_ASSERT(UAPI_SYS_REVOCATION_APPLY == 76u);
    KTEST_ASSERT(UAPI_SYSCALL_MAX == UAPI_SYSCALL_M49_MAX);
    KTEST_ASSERT(UAPI_SYSCALL_M45_MAX == 76u);
    KTEST_ASSERT(UAPI_SYSCALL_M44_MAX == 75u);
    KTEST_ASSERT(UAPI_SYSCALL_M43_MAX == 73u);
    KTEST_ASSERT(UAPI_SYSCALL_M42_MAX == 73u);
    KTEST_ASSERT(UAPI_SYSCALL_M41_MAX == 71u);
    KTEST_ASSERT(UAPI_SYSCALL_M24_MAX == 71u);
    KTEST_ASSERT(UAPI_SYSCALL_M40_MAX == 71u);
    KTEST_ASSERT(UAPI_SYSCALL_M22_MAX == UAPI_SYS_AUDIT_STREAM);
    KTEST_ASSERT(syscall_count() == UAPI_SYSCALL_MAX);
    KTEST_ASSERT(syscall_is_valid(UAPI_SYS_REVOCATION_APPLY));
    KTEST_ASSERT(!syscall_is_valid(UAPI_SYSCALL_MAX + 1u));
    KTEST_ASSERT(strcmp(syscall_name(UAPI_SYS_REVOCATION_APPLY),
                        "revocation_apply") == 0);
    KTEST_ASSERT(syscall_handler_address(UAPI_SYS_REVOCATION_APPLY) != 0u);

    KTEST_ASSERT(UAPI_REVOCATION_FORMAT_VERSION == 1u);
    KTEST_ASSERT(UAPI_REVOCATION_STATUS_SIZE == 72u);
    KTEST_ASSERT(UAPI_REVOCATION_ENTRY_MAX == 32u);
    KTEST_ASSERT(UAPI_REVOCATION_BUNDLE_MAX == 2048u);
    KTEST_ASSERT(AUDIT_TYPE_REVOCATION_APPLIED == 52u);
    KTEST_ASSERT(AUDIT_TYPE_REVOCATION_DENIED == 53u);
    KTEST_ASSERT(REVOCATION_BUNDLE_HEADER_SIZE == 80u);
    KTEST_ASSERT(REVOCATION_BUNDLE_ENTRY_SIZE == 40u);
    KTEST_ASSERT(REVOCATION_BUNDLE_SIGNATURE_SIZE == 256u);
    KTEST_ASSERT(speculation_fill_info(&info, UAPI_SPEC_SSBD_AUTO));
    KTEST_ASSERT(info.abi_max == UAPI_SYSCALL_M49_MAX);

    KTEST_ASSERT(syscall_invoke(UAPI_SYS_REVOCATION_APPLY, 0u, 0u, 0u, 0u,
                                0u, 0u) == 0);
    revocation_status_get(&status);
    KTEST_ASSERT(status.serial == 0u);
    KTEST_ASSERT(status.format_version == UAPI_REVOCATION_FORMAT_VERSION);
    KTEST_ASSERT(memcmp(status.key_fingerprint,
                        revocation_key_fingerprint(), 32u) == 0);
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_REVOCATION_APPLY, 0u, 0u, 0u, 1u,
                                0u, 0u) == -UAPI_EINVAL);
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_REVOCATION_APPLY, 0u, USER_IMAGE_BASE,
                                8u, 0u, 0u, 0u) == -UAPI_EINVAL);
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_REVOCATION_APPLY, USER_IMAGE_BASE, 0u,
                                0u, 0u, 0u, 0u) == -UAPI_EFAULT);

    audit_start = audit_sequence();
    syscall_test_set_admin_denied(true);
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_REVOCATION_APPLY, 0u, 0u, 0u, 0u,
                                0u, 0u) == -UAPI_EPERM);
    syscall_test_set_admin_denied(false);
    KTEST_ASSERT(m45_audit_count(audit_start, AUDIT_TYPE_REVOCATION_DENIED,
                                 -UAPI_EPERM) == 1u);

    for (uint64_t number = 1u; number <= UAPI_SYSCALL_MAX; number++) {
        KTEST_ASSERT(syscall_is_valid(number));
        KTEST_ASSERT(syscall_name(number) != NULL);
        KTEST_ASSERT(strlen(syscall_name(number)) != 0u);
    }

    error = NULL;
    KTEST_ASSERT(m45_apply(m45_bundle_valid_a, sizeof(m45_bundle_valid_a),
                           false, &error) == 0);
    KTEST_ASSERT(syscall_invoke(UAPI_SYS_REVOCATION_APPLY, 0u, 0u, 0u, 0u,
                                0u, 0u) == 0);
    revocation_status_get(&status);
    KTEST_ASSERT(status.serial == 1u);
    KTEST_ASSERT(status.applied >= 1u);

    pr_info("m45: syscall table count=%u abi=%u frozen=%u revocation=%u audit=%u/%u",
            (unsigned int)syscall_count(), (unsigned int)UAPI_SYSCALL_MAX,
            (unsigned int)UAPI_SYSCALL_M41_MAX,
            (unsigned int)UAPI_SYS_REVOCATION_APPLY,
            (unsigned int)AUDIT_TYPE_REVOCATION_APPLIED,
            (unsigned int)AUDIT_TYPE_REVOCATION_DENIED);
}
