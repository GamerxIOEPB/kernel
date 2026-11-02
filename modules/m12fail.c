#include <stdint.h>

#include <uapi/kmod.h>

#include "module_info.h"
#include "module_api.h"

M12_MODULE_INFO(kmod_info, "m12fail", "1.0",
                "M12 module whose kmod_init reports a clean failure");

int kmod_init(void)
{
    return -5;
}
