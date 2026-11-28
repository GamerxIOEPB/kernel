#include <stddef.h>
#include <stdint.h>

#include <uapi/kmod.h>

#include "module_info.h"
#include "module_api.h"

/*
 * M45 revocation fixture. It is signed by the per-build M45 module key and is
 * only loaded by self-tests to prove that a revoked key can no longer verify a
 * module image.
 */
static volatile uint64_t init_called;

uint64_t kmod_m45_init_called(void);

M12_MODULE_INFO(kmod_info, "m45sample", "1.0",
                "M45 revocation module-verification fixture");

int kmod_init(void)
{
    init_called = 1u;
    return 0;
}

void kmod_exit(void)
{
    init_called = 0u;
}

uint64_t kmod_m45_init_called(void)
{
    return init_called;
}
