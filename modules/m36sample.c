#include <stddef.h>
#include <stdint.h>

#include <uapi/kmod.h>

#include "module_info.h"
#include "module_api.h"

#define M36_MARKER 0x364b45594c494645ull

static volatile uint64_t marker = M36_MARKER;

M12_MODULE_INFO(kmod_info, "m36sample", "1.0",
                "M36 certificate-chain leaf module fixture");

uint64_t kmod_marker(void);

int kmod_init(void)
{
    kmod_print("m36 sample init");
    return marker == M36_MARKER ? 0 : -1;
}

void kmod_exit(void)
{
}

uint64_t kmod_marker(void)
{
    return marker;
}

uint64_t kmod_add(uint64_t left, uint64_t right)
{
    return left + right + marker;
}
