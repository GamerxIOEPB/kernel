#ifndef UAPI_REVOCATION_H
#define UAPI_REVOCATION_H

#include <stdint.h>

/*
 * M45 signed revocation distribution.
 *
 * A bundle is a bounded binary file: an 80-byte header, 40-byte entries, and a
 * 256-byte RSA-2048/SHA-256 signature over everything before it. The kernel
 * accepts a bundle only when its serial is greater than the last applied
 * serial, its issuer fingerprint matches the compiled-in revocation key, and
 * every entry matches a provisioned module-signing key.
 */
#define UAPI_REVOCATION_FORMAT_VERSION 1u
#define UAPI_REVOCATION_BUNDLE_MAX 2048u
#define UAPI_REVOCATION_ENTRY_MAX 32u
#define UAPI_REVOCATION_STATUS_SIZE 72u

struct uapi_revocation_status {
    uint64_t serial;
    uint64_t applied;
    uint64_t denied;
    uint64_t entries;
    uint32_t format_version;
    int32_t last_error;
    uint8_t key_fingerprint[32];
};

_Static_assert(sizeof(struct uapi_revocation_status) ==
                   UAPI_REVOCATION_STATUS_SIZE,
               "revocation status layout changed");

#endif /* UAPI_REVOCATION_H */
