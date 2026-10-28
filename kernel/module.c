#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <limine.h>

#include <kernel/compiler.h>
#include <kernel/log.h>
#include <kernel/module.h>
#include <kernel/string.h>

#define MODULE_ARENA_ALIGNMENT 16u

static volatile struct limine_module_request module_request
    KERNEL_SECTION(".limine_requests") = {
        .id = LIMINE_MODULE_REQUEST_ID,
        .revision = 0,
};

static struct kernel_module modules[KERNEL_MODULE_MAX];
static uint8_t module_arena[KERNEL_MODULE_ARENA_SIZE] KERNEL_ALIGNED(4096);
static size_t module_arena_used;
static uint32_t modules_loaded;
static bool modules_initialized;

static uint8_t *module_arena_alloc(size_t size)
{
    size_t aligned = (size + (MODULE_ARENA_ALIGNMENT - 1u)) &
                     ~(size_t)(MODULE_ARENA_ALIGNMENT - 1u);
    uint8_t *result;

    if (aligned < size || module_arena_used > KERNEL_MODULE_ARENA_SIZE ||
        aligned > KERNEL_MODULE_ARENA_SIZE - module_arena_used) {
        return NULL;
    }

    result = &module_arena[module_arena_used];
    module_arena_used += aligned;
    return result;
}

bool module_init(void)
{
    struct limine_module_response *response;

    if (modules_initialized) {
        return true;
    }

    modules_loaded = 0;
    module_arena_used = 0;

    response = module_request.response;
    if (response == NULL) {
        pr_error("module: Limine did not return a module response");
        return false;
    }
    if (response->module_count > KERNEL_MODULE_MAX) {
        pr_error("module: %llu modules exceed the limit of %u",
                 (unsigned long long)response->module_count,
                 KERNEL_MODULE_MAX);
        return false;
    }

    for (uint32_t i = 0; i < (uint32_t)response->module_count; i++) {
        struct limine_file *file = response->modules[i];
        struct kernel_module *module = &modules[i];

        if (file == NULL || file->address == NULL) {
            pr_error("module: entry %u is invalid", i);
            return false;
        }
        if (file->size == 0 || file->size > KERNEL_MODULE_MAX_SIZE) {
            pr_error("module: entry %u has unsupported size %llu", i,
                     (unsigned long long)file->size);
            return false;
        }

        module->data = module_arena_alloc((size_t)file->size);
        if (module->data == NULL) {
            pr_error("module: no arena space for entry %u (%llu bytes)", i,
                     (unsigned long long)file->size);
            return false;
        }

        memcpy(module->data, file->address, (size_t)file->size);
        module->size = (size_t)file->size;
        module->path[0] = '\0';
        if (file->path != NULL) {
            strlcpy(module->path, file->path, sizeof(module->path));
        }
        modules_loaded++;
    }

    modules_initialized = true;
    return true;
}

void module_report(void)
{
    pr_info("module: copied=%u capacity=%u arena=%u/%u bytes",
            (unsigned int)modules_loaded, KERNEL_MODULE_MAX,
            (unsigned int)module_arena_used,
            (unsigned int)KERNEL_MODULE_ARENA_SIZE);
    for (uint32_t i = 0; i < modules_loaded; i++) {
        pr_info("module: [%u] path=\"%s\" size=%llu", i, modules[i].path,
                (unsigned long long)modules[i].size);
    }
}

uint32_t module_count(void)
{
    return modules_loaded;
}

const struct kernel_module *module_get(uint32_t index)
{
    if (index >= modules_loaded) {
        return NULL;
    }
    return &modules[index];
}

const struct kernel_module *module_find(const char *path)
{
    if (path == NULL) {
        return NULL;
    }

    for (uint32_t i = 0; i < modules_loaded; i++) {
        if (strcmp(modules[i].path, path) == 0) {
            return &modules[i];
        }
    }
    return NULL;
}
