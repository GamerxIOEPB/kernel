#ifndef M12_MODULE_INFO_H
#define M12_MODULE_INFO_H

#include <uapi/kmod.h>

#define M12_MODULE_INFO(symbol, module_name, module_version, module_description) \
    const struct kmod_info symbol                                           \
        __attribute__((section(KMOD_INFO_SECTION), used)) = {               \
            .magic = KMOD_INFO_MAGIC,                                       \
            .abi_version = KMOD_ABI_VERSION,                                \
            .export_version = KMOD_EXPORT_VERSION,                          \
            .flags = 0,                                                     \
            .name = module_name,                                            \
            .version = module_version,                                      \
            .description = module_description,                              \
    }

#endif /* M12_MODULE_INFO_H */
