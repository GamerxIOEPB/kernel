#include <kernel/build_info.h>
#include <kernel/config.h>

/*
 * KERNEL_BUILD_DATE is supplied by the build system when this translation unit
 * is compiled. Keeping the metadata in one place ensures the boot banner and
 * panic reports agree even if other objects were compiled earlier.
 */

const char *kernel_build_id(void)
{
    return KERNEL_BUILD_ID;
}

const char *kernel_build_date(void)
{
    return KERNEL_BUILD_DATE;
}
