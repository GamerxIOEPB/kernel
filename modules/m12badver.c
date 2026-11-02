#include <stdint.h>

#include <uapi/kmod.h>

#include "module_api.h"

const struct kmod_info kmod_info
    __attribute__((section(KMOD_INFO_SECTION), used)) = {
        .magic = KMOD_INFO_MAGIC,
        .abi_version = KMOD_ABI_VERSION,
        .export_version = KMOD_EXPORT_VERSION + 1u,
        .flags = 0,
        .name = "m12badver",
        .version = "1.0",
        .description = "M12 module with an unsupported export version",
};

int kmod_init(void)
{
    return 0;
}
