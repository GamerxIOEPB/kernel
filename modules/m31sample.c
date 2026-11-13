#include <stddef.h>
#include <stdint.h>

#include <uapi/kmod.h>

#include "module_info.h"
#include "module_api.h"

#define M31_MARKER 0x314b45594c494645ull

static volatile uint64_t marker = M31_MARKER;

M12_MODULE_INFO(kmod_info, "m31sample", "1.0",
                "M31 module key lifecycle rotation fixture");

uint64_t kmod_marker(void);

int kmod_init(void)
{
    kmod_print("m31 sample init");
    return marker == M31_MARKER ? 0 : -1;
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
