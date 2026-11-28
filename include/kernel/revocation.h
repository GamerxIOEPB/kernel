#ifndef KERNEL_REVOCATION_H
#define KERNEL_REVOCATION_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/compiler.h>
#include <kernel/rsa.h>

#include <uapi/revocation.h>

#define REVOCATION_BUNDLE_PATH "/mnt/revocations.bundle"
#define REVOCATION_BUNDLE_SEED_PATH "/etc/revocations.bundle"
#define REVOCATION_BUNDLE_BOOT_TOKEN "revocation=seed"

#define REVOCATION_BUNDLE_VERSION 1u
#define REVOCATION_BUNDLE_SIGNATURE_ALGORITHM 1u
#define REVOCATION_BUNDLE_HEADER_SIZE 80u
#define REVOCATION_BUNDLE_ENTRY_SIZE 40u
#define REVOCATION_BUNDLE_SIGNATURE_SIZE RSA2048_BYTES
#define REVOCATION_BUNDLE_MAX_ENTRIES UAPI_REVOCATION_ENTRY_MAX
#define REVOCATION_BUNDLE_MAX_BYTES \
    (REVOCATION_BUNDLE_HEADER_SIZE + \
     REVOCATION_BUNDLE_MAX_ENTRIES * REVOCATION_BUNDLE_ENTRY_SIZE + \
     REVOCATION_BUNDLE_SIGNATURE_SIZE)

_Static_assert(REVOCATION_BUNDLE_MAX_BYTES <= UAPI_REVOCATION_BUNDLE_MAX,
               "revocation bundle ABI bound is too small");

struct revocation_bundle_header {
    uint8_t magic[8];
    uint32_t version;
    uint32_t header_size;
    uint32_t signature_algorithm;
    uint32_t entry_count;
    uint64_t serial;
    uint64_t issued_at;
    uint32_t issuer_id;
    uint32_t flags;
    uint8_t issuer_fingerprint[32];
};

struct revocation_bundle_entry {
    uint32_t key_id;
    uint32_t flags;
    uint8_t fingerprint[32];
};

_Static_assert(sizeof(struct revocation_bundle_header) ==
                   REVOCATION_BUNDLE_HEADER_SIZE,
               "revocation bundle header layout changed");
_Static_assert(sizeof(struct revocation_bundle_entry) ==
                   REVOCATION_BUNDLE_ENTRY_SIZE,
               "revocation bundle entry layout changed");

enum revocation_denial_reason {
    REVOCATION_REASON_NONE = 0u,
    REVOCATION_REASON_PRIVILEGE = 1u,
    REVOCATION_REASON_FORMAT = 2u,
    REVOCATION_REASON_SIGNATURE = 3u,
    REVOCATION_REASON_SERIAL = 4u,
    REVOCATION_REASON_ENTRY = 5u,
    REVOCATION_REASON_ISSUER = 6u,
    REVOCATION_REASON_PERSIST = 7u,
    REVOCATION_REASON_IO = 8u,
};

struct revocation_stats {
    uint64_t applied;
    uint64_t denied;
    uint64_t entries;
    uint64_t seeds;
    int32_t last_error;
};

/*
 * Validate, authenticate, and (when persist is true) durably apply a bundle.
 * On any failure the keyring and stored serial are unchanged. Audit records
 * are emitted for both the successful apply and every denial.
 */
int revocation_apply_buffer(const void *bundle, size_t size, bool persist,
                            const char **error);

/* Read and apply a bundle from path; used by syscall 76 and explicit tools. */
int revocation_apply_path(const char *path, bool persist, const char **error);

/*
 * Release boot path. Optionally seeds /mnt/revocations.bundle from the
 * initramfs /etc copy when the "revocation=seed" token is present, then
 * applies /mnt/revocations.bundle if it exists. Missing bundles are not an
 * error; malformed or stale bundles are logged and reported to the caller.
 */
int revocation_boot(const char *cmdline);

void revocation_status_get(struct uapi_revocation_status *status);
void revocation_report(void);
const uint8_t *revocation_key_fingerprint(void);
uint64_t revocation_serial(void);

#if CONFIG_SELFTEST
void revocation_test_reset(void);
#endif

#endif /* KERNEL_REVOCATION_H */
