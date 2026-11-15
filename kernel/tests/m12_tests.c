#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/kmod.h>
#include <uapi/syscall.h>

#include <kernel/heap.h>
#include <kernel/ktest.h>
#include <kernel/lockdown.h>
#include <kernel/log.h>
#include <kernel/m12_tests.h>
#include <kernel/mm.h>
#include <kernel/module.h>
#include <kernel/module_loader.h>
#include <kernel/paging.h>
#include <kernel/printf.h>
#include <kernel/string.h>

#define M12_SAMPLE_PATH "/boot/m12sample.elf"
#define M12_INFO_MAGIC_BYTES 0x4bu, 0x4du, 0x4fu, 0x44u
#define M12_INFO_NAME_OFFSET 12u

static bool m12_find_info(const uint8_t *data, size_t size, size_t *offset)
{
    static const uint8_t magic[] = {M12_INFO_MAGIC_BYTES};

    if (data == NULL || offset == NULL || size < sizeof(magic)) {
        return false;
    }
    for (size_t i = 0; i + sizeof(magic) <= size; i++) {
        if (memcmp(data + i, magic, sizeof(magic)) == 0) {
            *offset = i;
            return true;
        }
    }
    return false;
}

static uint8_t *m12_copy_module(const struct kernel_module *module,
                                size_t *size)
{
    uint8_t *copy;

    if (module == NULL || module->data == NULL || module->size == 0) {
        return NULL;
    }
    copy = heap_alloc(module->size);
    if (copy == NULL) {
        return NULL;
    }
    memcpy(copy, module->data, module->size);
    *size = module->size;
    return copy;
}

static const struct kernel_module *m12_module(const char *path)
{
    return module_find(path);
}

/*
 * Active Secure Boot raises lockdown to integrity, which forbids module
 * loading.  The loader tests still need to exercise parsing, relocation, W^X,
 * and unload, so use the selftest-only entry point that bypasses lockdown
 * while retaining signature verification.  Lockdown denial itself is covered
 * by the M19/M20 policy tests using the production kmod_load_boot() path.
 */
static int m12_load_path(const char *path, const char **error)
{
    if (!lockdown_module_load_permitted()) {
        return kmod_load_boot_selftest(path, error);
    }
    return kmod_load_boot(path, error);
}

static int m12_load_sample(void)
{
    const char *error = NULL;
    int status = m12_load_path(M12_SAMPLE_PATH, &error);

    return status == 0 && error == NULL ? 0 : -1;
}

static void m12_unload_sample(void)
{
    if (kmod_is_loaded("m12sample")) {
        (void)kmod_unload("m12sample");
    }
}

void m12_test_parse(void)
{
    const struct kernel_module *module = m12_module(M12_SAMPLE_PATH);
    const char *error = NULL;
    size_t size = 0;
    size_t info_offset = 0;
    uint8_t *copy;
    uint16_t version;
    uint32_t failures;
    int status;

    KTEST_ASSERT(module != NULL);
    KTEST_ASSERT(module->size > 64);
    copy = m12_copy_module(module, &size);
    KTEST_ASSERT(copy != NULL);
    KTEST_ASSERT(m12_find_info(copy, size, &info_offset));
    KTEST_ASSERT(strcmp((const char *)copy + info_offset + M12_INFO_NAME_OFFSET,
                        "m12sample") == 0);

    failures = (uint32_t)kmod_get_stats()->failures;

    copy[0] = 0;
    status = kmod_load_selftest_unchecked("bad-magic", copy, size, &error);
    KTEST_ASSERT(status == -UAPI_EINVAL);
    KTEST_ASSERT(error != NULL);
    copy[0] = 0x7fu;

    status = kmod_load_selftest_unchecked("truncated", copy, 32, &error);
    KTEST_ASSERT(status == -UAPI_EINVAL);
    KTEST_ASSERT(error != NULL);

    version = 2;
    memcpy(copy + info_offset + 4, &version, sizeof(version));
    status = kmod_load_selftest_unchecked("bad-abi", copy, size, &error);
    KTEST_ASSERT(status == -UAPI_EINVAL);
    KTEST_ASSERT(error != NULL);
    version = KMOD_ABI_VERSION;
    memcpy(copy + info_offset + 4, &version, sizeof(version));

    version = KMOD_EXPORT_VERSION + 1u;
    memcpy(copy + info_offset + 6, &version, sizeof(version));
    status = kmod_load_selftest_unchecked("bad-export", copy, size, &error);
    KTEST_ASSERT(status == -UAPI_EINVAL);
    KTEST_ASSERT(error != NULL);
    version = KMOD_EXPORT_VERSION;
    memcpy(copy + info_offset + 6, &version, sizeof(version));

    KTEST_ASSERT(kmod_loaded_count() == 0);
    KTEST_ASSERT(kmod_get_stats()->failures >= failures + 4u);
    heap_free(copy);
}

void m12_test_load(void)
{
    const struct kmod_loaded_info *info;
    uint64_t value = 0;
    int status;

    KTEST_ASSERT(kmod_loaded_count() == 0);
    status = m12_load_path(M12_SAMPLE_PATH, NULL);
    KTEST_ASSERT(status == 0);
    KTEST_ASSERT(kmod_loaded_count() == 1);
    KTEST_ASSERT(kmod_is_loaded("m12sample"));

    info = kmod_get_info(0);
    KTEST_ASSERT(info != NULL);
    KTEST_ASSERT(strcmp(info->name, "m12sample") == 0);
    KTEST_ASSERT(strcmp(info->version, "1.0") == 0);
    KTEST_ASSERT(info->page_count != 0);
    KTEST_ASSERT(info->text_start != 0);
    KTEST_ASSERT(info->text_end > info->text_start);
    KTEST_ASSERT(info->data_start != 0);
    KTEST_ASSERT(info->data_end > info->data_start);
    KTEST_ASSERT(info->info_address != 0);
    KTEST_ASSERT(info->refcount == 0);

    KTEST_ASSERT(kmod_call("m12sample", "kmod_init_ticks", 0, 0, 0,
                           &value) == 0);
    KTEST_ASSERT(value != 0);
    KTEST_ASSERT(kmod_call("m12sample", "kmod_init_syscalls", 0, 0, 0,
                           &value) == 0);
    KTEST_ASSERT(kmod_call("m12sample", "kmod_exit_called", 0, 0, 0,
                           &value) == 0);
    KTEST_ASSERT(value == 0);
    KTEST_ASSERT(kmod_call("m12sample", "kmod_alloc_roundtrip", 0, 0, 0,
                           &value) == 0);
    KTEST_ASSERT(value == 0x128u);
    KTEST_ASSERT(kmod_call("m12sample", "not_exported", 0, 0, 0,
                           &value) == -UAPI_ENOENT);

    KTEST_ASSERT(kmod_unload("m12sample") == 0);
    KTEST_ASSERT(kmod_loaded_count() == 0);
}

void m12_test_reloc(void)
{
    const uint64_t expected_globals =
        0x1122334455667788ull ^ (0x12345678ull << 32) ^
        (0xabcdu << 16) ^ 0x5au;
    uint64_t value = 0;
    const char *text;

    KTEST_ASSERT(m12_load_sample() == 0);
    KTEST_ASSERT(kmod_call("m12sample", "kmod_add", 1, 2, 2, &value) == 0);
    KTEST_ASSERT(value == 0x112233445566778bull);
    KTEST_ASSERT(kmod_call("m12sample", "kmod_globals", 0, 0, 0,
                           &value) == 0);
    KTEST_ASSERT(value == expected_globals);
    KTEST_ASSERT(kmod_call("m12sample", "kmod_greeting", 0, 0, 0,
                           &value) == 0);
    KTEST_ASSERT(value != 0);
    text = (const char *)(uintptr_t)value;
    KTEST_ASSERT(strcmp(text, "m12 sample init") == 0);
    KTEST_ASSERT(kmod_call("m12sample", "kmod_alloc_roundtrip", 0, 0, 0,
                           &value) == 0);
    KTEST_ASSERT(value == 0x128u);
    m12_unload_sample();
    KTEST_ASSERT(kmod_loaded_count() == 0);
}

void m12_test_wx(void)
{
    const struct kmod_loaded_info *info;
    struct paging_query query;
    uint64_t base;
    uint64_t page_count;
    uint64_t text_start;
    uint64_t data_start;
    uint64_t info_address;

    KTEST_ASSERT(m12_load_sample() == 0);
    info = kmod_get_info(0);
    KTEST_ASSERT(info != NULL);
    base = info->base;
    page_count = info->page_count;
    text_start = info->text_start;
    data_start = info->data_start;
    info_address = info->info_address;

    KTEST_ASSERT(paging_query(text_start, &query));
    KTEST_ASSERT(query.present);
    KTEST_ASSERT(query.executable);
    KTEST_ASSERT(!query.writable);

    KTEST_ASSERT(paging_query(data_start, &query));
    KTEST_ASSERT(query.present);
    KTEST_ASSERT(query.writable);
    KTEST_ASSERT(!query.executable);

    KTEST_ASSERT(paging_query(info_address, &query));
    KTEST_ASSERT(query.present);
    KTEST_ASSERT(!query.writable);
    KTEST_ASSERT(!query.executable);

    KTEST_ASSERT(!paging_query(base - KERNEL_PAGE_SIZE, &query));
    KTEST_ASSERT(page_count < KMOD_MAX_PAGES);
    KTEST_ASSERT(!paging_query(base + page_count * KERNEL_PAGE_SIZE,
                               &query));

    m12_unload_sample();
    KTEST_ASSERT(kmod_loaded_count() == 0);
}

void m12_test_unload(void)
{
    const struct kmod_loaded_info *info;
    struct paging_query query;
    uint64_t text_start;
    uint64_t base;
    uint64_t page_count;

    KTEST_ASSERT(m12_load_sample() == 0);
    info = kmod_get_info(0);
    KTEST_ASSERT(info != NULL);
    text_start = info->text_start;
    base = info->base;
    page_count = info->page_count;

    KTEST_ASSERT(kmod_get_ref("m12sample") == 0);
    KTEST_ASSERT(kmod_get_info(0)->refcount == 1);
    KTEST_ASSERT(kmod_unload("m12sample") == -UAPI_EBUSY);
    KTEST_ASSERT(kmod_put_ref("m12sample") == 0);
    KTEST_ASSERT(kmod_unload("m12sample") == 0);
    KTEST_ASSERT(kmod_loaded_count() == 0);
    KTEST_ASSERT(!kmod_is_loaded("m12sample"));
    KTEST_ASSERT(!paging_query(text_start, &query));
    KTEST_ASSERT(!paging_query(base, &query));
    KTEST_ASSERT(!paging_query(base + (page_count - 1u) * KERNEL_PAGE_SIZE,
                               &query));
    KTEST_ASSERT(kmod_unload("m12sample") == -UAPI_ENOENT);
    KTEST_ASSERT(kmod_put_ref("m12sample") == -UAPI_EINVAL);

    KTEST_ASSERT(m12_load_sample() == 0);
    KTEST_ASSERT(kmod_unload("m12sample") == 0);
}

void m12_test_symbol(void)
{
    const struct kernel_module *module = m12_module(M12_SAMPLE_PATH);
    const char *error = NULL;
    size_t size = 0;
    size_t info_offset = 0;
    uint8_t *copy;
    int status;

    status = m12_load_path("/boot/m12undef.elf", &error);
    KTEST_ASSERT(status == -UAPI_ENOENT);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(kmod_loaded_count() == 0);

    KTEST_ASSERT(module != NULL);
    copy = m12_copy_module(module, &size);
    KTEST_ASSERT(copy != NULL);
    KTEST_ASSERT(m12_find_info(copy, size, &info_offset));

    memset(copy + info_offset + M12_INFO_NAME_OFFSET, 0, KMOD_NAME_MAX);
    strlcpy((char *)copy + info_offset + M12_INFO_NAME_OFFSET,
            "bad name", KMOD_NAME_MAX);
    status = kmod_load_selftest_unchecked("bad-name", copy, size, &error);
    KTEST_ASSERT(status == -UAPI_EINVAL);
    KTEST_ASSERT(error != NULL);

    memset(copy + info_offset + M12_INFO_NAME_OFFSET, 0, KMOD_NAME_MAX);
    strlcpy((char *)copy + info_offset + M12_INFO_NAME_OFFSET,
            "m12sample", KMOD_NAME_MAX);
    KTEST_ASSERT(m12_load_sample() == 0);
    status = kmod_load_selftest_unchecked("duplicate", copy, size, &error);
    KTEST_ASSERT(status == -UAPI_EEXIST);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(kmod_loaded_count() == 1);
    m12_unload_sample();
    KTEST_ASSERT(kmod_loaded_count() == 0);
    heap_free(copy);
}

void m12_test_fault(void)
{
    uint64_t faults;
    const char *error = NULL;
    struct paging_query query;
    int status;

    /*
     * The module writes this canonical address during kmod_init. Confirm it is
     * unmapped so the test is exercising the loader's recovery path rather
     * than an accidental writable mapping.
     */
    KTEST_ASSERT(!paging_query(0xffffffff7ffff000ull, &query));
    faults = kmod_get_stats()->faults;
    status = m12_load_path("/boot/m12fault.elf", &error);
    KTEST_ASSERT(status == -UAPI_EFAULT);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(kmod_loaded_count() == 0);
    KTEST_ASSERT(kmod_get_stats()->faults == faults + 1u);
    KTEST_ASSERT(kmod_get_stats()->last_fault_cr2 ==
                 0xffffffff7ffff000ull);
    KTEST_ASSERT(kmod_get_stats()->last_fault_rip != 0);

    KTEST_ASSERT(m12_load_sample() == 0);
    KTEST_ASSERT(kmod_unload("m12sample") == 0);
}

void m12_test_limit(void)
{
    const struct kernel_module *module = m12_module(M12_SAMPLE_PATH);
    uint8_t *copies[KMOD_MAX_MODULES];
    char names[KMOD_MAX_MODULES][KMOD_NAME_MAX];
    const char *error = NULL;
    size_t info_offset = 0;
    int status;

    KTEST_ASSERT(module != NULL);
    for (uint32_t i = 0; i < KMOD_MAX_MODULES; i++) {
        size_t size = 0;

        copies[i] = m12_copy_module(module, &size);
        KTEST_ASSERT(copies[i] != NULL);
        KTEST_ASSERT(m12_find_info(copies[i], size, &info_offset));
        memset(copies[i] + info_offset + M12_INFO_NAME_OFFSET, 0,
               KMOD_NAME_MAX);
        ksnprintf(names[i], KMOD_NAME_MAX, "m12copy%u", i);
        strlcpy((char *)copies[i] + info_offset + M12_INFO_NAME_OFFSET,
                names[i], KMOD_NAME_MAX);
        status = kmod_load_selftest_unchecked("copy", copies[i], size, &error);
        KTEST_ASSERT(status == 0);
        KTEST_ASSERT(kmod_is_loaded(names[i]));
    }
    KTEST_ASSERT(kmod_loaded_count() == KMOD_MAX_MODULES);

    {
        size_t size = 0;
        uint8_t *extra = m12_copy_module(module, &size);

        KTEST_ASSERT(extra != NULL);
        KTEST_ASSERT(m12_find_info(extra, size, &info_offset));
        memset(extra + info_offset + M12_INFO_NAME_OFFSET, 0, KMOD_NAME_MAX);
        strlcpy((char *)extra + info_offset + M12_INFO_NAME_OFFSET,
                "m12copy9", KMOD_NAME_MAX);
        status = kmod_load_selftest_unchecked("limit", extra, size, &error);
        KTEST_ASSERT(status == -UAPI_ENOSPC);
        KTEST_ASSERT(error != NULL);
        heap_free(extra);
    }

    for (uint32_t i = 0; i < KMOD_MAX_MODULES; i++) {
        KTEST_ASSERT(kmod_unload(names[i]) == 0);
        heap_free(copies[i]);
    }
    KTEST_ASSERT(kmod_loaded_count() == 0);
}

void m12_test_init_fail(void)
{
    uint64_t init_failures;
    const char *error = NULL;
    int status;

    init_failures = kmod_get_stats()->init_failures;
    status = m12_load_path("/boot/m12fail.elf", &error);
    KTEST_ASSERT(status == -UAPI_EINVAL);
    KTEST_ASSERT(error != NULL);
    KTEST_ASSERT(kmod_loaded_count() == 0);
    KTEST_ASSERT(kmod_get_stats()->init_failures == init_failures + 1u);

    KTEST_ASSERT(m12_load_sample() == 0);
    KTEST_ASSERT(kmod_unload("m12sample") == 0);
    KTEST_ASSERT(kmod_loaded_count() == 0);
}
