#ifndef KERNEL_MODULE_LOADER_H
#define KERNEL_MODULE_LOADER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/compiler.h>
#include <kernel/config.h>

#define KMOD_MAX_MODULES 8u
#define KMOD_MAX_SECTIONS 32u
#define KMOD_MAX_EXPORTS 16u
#define KMOD_MAX_PAGES 1022u
#define KMOD_NAME_MAX 32u
#define KMOD_VERSION_MAX 16u

struct exception_frame;

struct kmod_stats {
    uint64_t loads;
    uint64_t unloads;
    uint64_t failures;
    uint64_t init_failures;
    uint64_t faults;
    uint64_t calls;
    uint64_t relocations;
    uint64_t symbols_resolved;
    uint64_t signatures_verified;
    uint64_t signature_failures;
    uint64_t cfi_registrations;
    uint64_t cfi_denials;
    uint64_t last_fault_rip;
    uint64_t last_fault_cr2;
    uint32_t active;
    uint32_t capacity;
};

struct kmod_loaded_info {
    char name[KMOD_NAME_MAX];
    char version[KMOD_VERSION_MAX];
    uint64_t base;
    uint64_t page_count;
    uint64_t text_start;
    uint64_t text_end;
    uint64_t data_start;
    uint64_t data_end;
    uint64_t info_address;
    uint32_t refcount;
    uint32_t fault_count;
};

/*
 * The guarded-call frame. The first eight words are consumed by
 * kernel/arch/x86_64/kmod.asm and must keep this order.
 */
struct kmod_recovery {
    uint64_t rsp;
    uint64_t rbp;
    uint64_t rbx;
    uint64_t r12;
    uint64_t r13;
    uint64_t r14;
    uint64_t r15;
    uint64_t rflags;
    volatile bool active;
    bool faulted;
    uint16_t reserved;
    uint32_t cpu_index;
    uint64_t fault_rip;
    uint64_t fault_cr2;
    uint64_t fault_vector;
    uint64_t fault_error;
};

void kmod_loader_init(void);
void kmod_loader_report(void);

int kmod_load(const char *source, const void *data, size_t size,
              const char **error);
int kmod_load_boot(const char *path, const char **error);

#if CONFIG_SELFTEST
/*
 * Self-test-only boot-image loader. Earlier milestone tests deliberately raise
 * lockdown to confidentiality and never relax it, which correctly blocks the
 * ordinary loader. M24 still needs to exercise a real loaded module's canary,
 * so this variant maps a boot module without consulting lockdown policy.
 * M25 signature verification is still enforced. It is compiled only into
 * self-test kernels and never exported to modules.
 */
int kmod_load_boot_selftest(const char *path, const char **error);

/*
 * Self-test-only loader that skips lockdown but still enforces signatures.
 * The M25 tests run after M19 has raised lockdown to confidentiality, so they
 * use this entry to exercise the real signature path without relaxing the
 * recorded lockdown policy. Never exported to modules and absent from release
 * builds.
 */
int kmod_load_selftest_verified(const char *source, const void *data,
                                size_t size, const char **error);

/*
 * Self-test-only unchecked loader used by the M12 loader-mechanics tests,
 * which deliberately rewrite .kmod_info name bytes in copied module images to
 * test name validation, duplicate detection, and slot exhaustion. Those
 * mutations cannot carry a valid signature. This entry bypasses both lockdown
 * and signature verification, exists only in self-test builds, and is never
 * used by the M25 enforcement tests or by release code.
 */
int kmod_load_selftest_unchecked(const char *source, const void *data,
                                 size_t size, const char **error);
#endif
int kmod_unload(const char *name);
int kmod_get_ref(const char *name);
int kmod_put_ref(const char *name);
int kmod_call(const char *name, const char *symbol, uint64_t arg0,
              uint64_t arg1, uint32_t argc, uint64_t *result);

bool kmod_is_loaded(const char *name);
uint32_t kmod_loaded_count(void);
uint64_t kmod_nospec_masks(void);
const struct kmod_stats *kmod_get_stats(void);
const struct kmod_loaded_info *kmod_get_info(uint32_t index);

/*
 * Lock-free diagnostic lookup for the module whose executable range contains
 * address. Safe to call from the stack-canary panic path.
 */
const char *kmod_name_for_address(uint64_t address);

/* Called by the CPU-exception path before a module fault becomes a panic. */
bool kmod_recovery_handle(struct exception_frame *frame);

int kmod_recovery_enter(struct kmod_recovery *recovery)
    __attribute__((returns_twice));
void kmod_recovery_resume(void);

#endif /* KERNEL_MODULE_LOADER_H */
