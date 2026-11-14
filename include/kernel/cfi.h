#ifndef KERNEL_CFI_H
#define KERNEL_CFI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * M33 forward-edge control-flow integrity.
 *
 * CET IBT answers only "does this target begin with ENDBR64?". It cannot tell
 * a syscall handler from a module export or a random marked function. This
 * registry adds the missing type dimension: every legitimate indirect target
 * is registered with a 32-bit interface type, and the call site must ask for
 * the same type. A target that is unregistered, mistyped, outside registered
 * text, or no longer starts with ENDBR64 is denied before the indirect branch.
 *
 * The registry is intentionally small and static. It is populated by the
 * syscall table, module loader, live-patch layer, and self-tests; there is no
 * userspace provisioning path.
 */
#define CFI_NAME_MAX 48u
#define CFI_REGISTRY_CAPACITY 512u
#define CFI_TEXT_RANGES 32u

#define CFI_TYPE_NONE          0u
#define CFI_TYPE_SYSCALL       0x53595343u /* "SYSC" */
#define CFI_TYPE_MODULE_ENTRY  0x4d4f4445u /* "MODE" */
#define CFI_TYPE_MODULE_EXPORT 0x4d4f4458u /* "MODX" */
#define CFI_TYPE_LIVEPATCH     0x4c495650u /* "LIVP" */
#define CFI_TYPE_TEST          0x54455354u /* "TEST" */
#define CFI_TYPE_TEST_OTHER    0x54455355u /* "TESU" */

enum cfi_denial {
    CFI_OK = 0,
    CFI_DENY_ARGUMENT = 1,
    CFI_DENY_UNREGISTERED = 2,
    CFI_DENY_TYPE = 3,
    CFI_DENY_RANGE = 4,
    CFI_DENY_ENDBR = 5,
    CFI_DENY_FULL = 6,
};

struct cfi_stats {
    uint64_t registrations;
    uint64_t checks;
    uint64_t allowed;
    uint64_t denied;
    uint64_t denials[CFI_DENY_FULL + 1u];
    uint32_t targets;
    uint32_t ranges;
    uint32_t reserved;
};

struct cfi_target_info {
    uint64_t address;
    uint32_t type;
    uint16_t flags;
    uint16_t reserved;
    char name[CFI_NAME_MAX];
};

/* Initialize the registry and register the permanent kernel text range. */
bool cfi_init(void);

/*
 * Register/remove an executable range. The kernel text range is permanent;
 * module loaders add their mapped text and remove it before unmapping.
 */
bool cfi_register_range(uint64_t start, uint64_t end);
bool cfi_unregister_range(uint64_t start, uint64_t end);

/*
 * Register a typed indirect target. Registration is idempotent for the same
 * address and type. A zero type, NULL address, out-of-range target, missing
 * ENDBR64, or full registry is rejected.
 */
int cfi_register(uint64_t target, uint32_t type, const char *name);

/*
 * Validate an indirect target. On failure the reason is written to *reason
 * and a denial is counted and audited. Returns 0 when the branch is allowed.
 */
int cfi_check(uint64_t target, uint32_t type, enum cfi_denial *reason);

/* Remove every registration in [start, end). */
uint32_t cfi_unregister_targets(uint64_t start, uint64_t end);

bool cfi_is_registered(uint64_t target, uint32_t type);
uint32_t cfi_target_type(uint64_t target);
const char *cfi_denial_name(enum cfi_denial reason);
void cfi_snapshot(struct cfi_stats *stats);
bool cfi_get_target(uint32_t index, struct cfi_target_info *info);
void cfi_report(void);

#endif /* KERNEL_CFI_H */
