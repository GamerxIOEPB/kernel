#include <stdint.h>

#include <uapi/kmod.h>

#include "module_info.h"
#include "module_api.h"

extern void kmod_missing_export(void);

M12_MODULE_INFO(kmod_info, "m12undef", "1.0",
                "M12 module with an unresolved kernel import");

int kmod_init(void)
{
    kmod_missing_export();
    return 0;
}
