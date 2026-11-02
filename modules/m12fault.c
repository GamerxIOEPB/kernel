#include <stdint.h>

#include <uapi/kmod.h>

#include "module_info.h"
#include "module_api.h"

M12_MODULE_INFO(kmod_info, "m12fault", "1.0",
                "M12 module that faults during kmod_init");

int kmod_init(void)
{
    volatile uint64_t *bad = (volatile uint64_t *)(uintptr_t)0xffffffffdead0000ull;

    *bad = 0x123456789abcdef0ull;
    return 0;
}
