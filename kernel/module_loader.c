#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <uapi/kmod.h>
#include <uapi/syscall.h>

#include <kernel/audit.h>
#include <kernel/boot.h>
#include <kernel/cfi.h>
#include <kernel/compiler.h>
#include <kernel/coverage.h>
#include <kernel/cpu.h>
#include <kernel/exceptions.h>
#include <kernel/heap.h>
#include <kernel/instrumentation.h>
#include <kernel/lockdown.h>
#include <kernel/log.h>
#include <kernel/mm.h>
#include <kernel/module.h>
#include <kernel/module_keyring.h>
#include <kernel/module_loader.h>
#include <kernel/module_signature.h>
#include <kernel/nospec.h>
#include <kernel/paging.h>
#include <kernel/pmm.h>
#include <kernel/percpu.h>
#include <kernel/spinlock.h>
#include <kernel/stack_protector.h>
#include <kernel/string.h>
#include <kernel/syscall.h>
#include <kernel/timer.h>
#include <kernel/trace.h>

#define KMOD_SLOT_SIZE (4ull * 1024ull * 1024ull)
#define KMOD_REGION_OFFSET (512ull * 1024ull * 1024ull)
#define KMOD_REGION_SIZE (KMOD_MAX_MODULES * KMOD_SLOT_SIZE)
#define KMOD_MAX_IMAGE_SIZE (KMOD_MAX_PAGES * KERNEL_PAGE_SIZE)

#define KMOD_ELF_HEADER_SIZE 64u
#define KMOD_ELF_SECTION_SIZE 64u
#define KMOD_ELF_SYMBOL_SIZE 24u
#define KMOD_ELF_RELA_SIZE 24u
#define KMOD_ELF_MAX_SECTIONS 64u
#define KMOD_ELF_MAX_SYMBOLS 512u
#define KMOD_ELF_MAX_RELOCATIONS 16384u

#define KMOD_ET_REL 1u
#define KMOD_EM_X86_64 62u
#define KMOD_SHT_PROGBITS 1u
#define KMOD_SHT_SYMTAB 2u
#define KMOD_SHT_STRTAB 3u
#define KMOD_SHT_RELA 4u
#define KMOD_SHT_NOBITS 8u
#define KMOD_SHT_REL 9u
#define KMOD_SHT_NOTE 7u
#define KMOD_SHF_WRITE 0x1u
#define KMOD_SHF_ALLOC 0x2u
#define KMOD_SHF_EXECINSTR 0x4u
#define KMOD_SHN_UNDEF 0u
#define KMOD_SHN_ABS 0xfff1u
#define KMOD_SHN_COMMON 0xfff2u
#define KMOD_STB_LOCAL 0u
#define KMOD_STB_GLOBAL 1u
#define KMOD_STB_WEAK 2u
#define KMOD_STT_NOTYPE 0u
#define KMOD_STT_FUNC 2u
#define KMOD_STT_SECTION 3u
#define KMOD_STT_FILE 4u

#define KMOD_R_X86_64_NONE 0u
#define KMOD_R_X86_64_64 1u
#define KMOD_R_X86_64_PC32 2u
#define KMOD_R_X86_64_PLT32 4u
#define KMOD_R_X86_64_32 10u
#define KMOD_R_X86_64_32S 11u
#define KMOD_R_X86_64_16 12u
#define KMOD_R_X86_64_PC16 13u
#define KMOD_R_X86_64_8 14u
#define KMOD_R_X86_64_PC8 15u
#define KMOD_R_X86_64_PC64 24u

#define KMOD_EXPORT_NAME_MAX 48u

struct kmod_elf_header {
    uint8_t ident[16];
    uint16_t type;
    uint16_t machine;
    uint32_t version;
    uint64_t entry;
    uint64_t program_header_offset;
    uint64_t section_header_offset;
    uint32_t flags;
    uint16_t header_size;
    uint16_t program_header_size;
    uint16_t program_header_count;
    uint16_t section_header_size;
    uint16_t section_header_count;
    uint16_t section_name_index;
} KERNEL_PACKED;

struct kmod_elf_section {
    uint32_t name;
    uint32_t type;
    uint64_t flags;
    uint64_t address;
    uint64_t offset;
    uint64_t size;
    uint32_t link;
    uint32_t info;
    uint64_t alignment;
    uint64_t entry_size;
} KERNEL_PACKED;

struct kmod_elf_symbol {
    uint32_t name;
    uint8_t info;
    uint8_t other;
    uint16_t section;
    uint64_t value;
    uint64_t size;
} KERNEL_PACKED;

struct kmod_elf_rela {
    uint64_t offset;
    uint64_t info;
    int64_t addend;
} KERNEL_PACKED;

_Static_assert(sizeof(struct kmod_info) == 124,
               "kmod_info layout must match the shared ABI");
_Static_assert(sizeof(struct kmod_elf_header) == KMOD_ELF_HEADER_SIZE,
               "ELF64 header size mismatch");
_Static_assert(sizeof(struct kmod_elf_section) == KMOD_ELF_SECTION_SIZE,
               "ELF64 section header size mismatch");
_Static_assert(sizeof(struct kmod_elf_symbol) == KMOD_ELF_SYMBOL_SIZE,
               "ELF64 symbol size mismatch");
_Static_assert(sizeof(struct kmod_elf_rela) == KMOD_ELF_RELA_SIZE,
               "ELF64 RELA size mismatch");
_Static_assert(offsetof(struct kmod_recovery, active) == 64,
               "kmod_recovery assembly offsets changed");

struct kmod_layout {
    uint16_t section_index;
    uint16_t reserved;
    uint32_t type;
    uint64_t flags;
    uint64_t offset;
    uint64_t address;
    uint64_t size;
    uint64_t file_offset;
    uint64_t alignment;
};

struct kmod_image {
    const uint8_t *data;
    size_t size;
    const struct kmod_elf_section *sections;
    uint16_t section_count;
    const char *section_names;
    uint64_t section_names_size;
    const struct kmod_elf_symbol *symbols;
    uint32_t symbol_count;
    uint16_t symtab_index;
    const char *symbol_names;
    uint64_t symbol_names_size;
    const struct kmod_info *info;
    uint16_t info_section;
    uint16_t init_symbol;
    uint16_t exit_symbol;
    bool has_exit;
    uint32_t layout_count;
    struct kmod_layout layout[KMOD_MAX_SECTIONS];
    uint32_t export_symbols[KMOD_MAX_EXPORTS];
    uint32_t export_count;
    uint64_t span_size;
    uint64_t relocation_count;
};

struct kmod_exported_symbol {
    char name[KMOD_EXPORT_NAME_MAX];
    uint64_t address;
};

struct kmod_loaded {
    bool used;
    char name[KMOD_NAME_MAX];
    char version[KMOD_VERSION_MAX];
    uint64_t base;
    uint64_t page_count;
    uint64_t text_start;
    uint64_t text_end;
    uint64_t data_start;
    uint64_t data_end;
    uint64_t info_address;
    uint64_t init_address;
    uint64_t exit_address;
    uint32_t refcount;
    uint32_t fault_count;
    uint32_t export_count;
    bool cfi_registered;
    struct kmod_exported_symbol exports[KMOD_MAX_EXPORTS];
};

struct kmod_kernel_export {
    const char *name;
    uint64_t address;
    uint32_t version;
};

static struct kmod_loaded loaded_modules[KMOD_MAX_MODULES];
static struct kmod_stats loader_stats;
static uint64_t nospec_masks;
static struct spinlock loader_lock = SPINLOCK_INITIALIZER;
static struct kmod_recovery recovery;
static bool loader_initialized;

void kmod_print(const char *message)
{
    if (message != NULL) {
        pr_info("kmod: %s", message);
    }
}

void *kmod_alloc(uint64_t size)
{
    if (size == 0 || size > (uint64_t)(size_t)-1) {
        return NULL;
    }
    return heap_alloc((size_t)size);
}

void kmod_free(void *pointer)
{
    if (pointer != NULL) {
        heap_free(pointer);
    }
}

uint64_t kmod_ticks(void)
{
    return timer_ticks();
}

uint64_t kmod_syscalls(void)
{
    return syscall_get_stats()->calls;
}

extern char cyg_enter_entry[] __asm__("__cyg_profile_func_enter");
extern char cyg_exit_entry[] __asm__("__cyg_profile_func_exit");

/*
 * The kernel export table is an explicit, auditable whitelist. Modules cannot
 * reach arbitrary kernel symbols, and every export carries the ABI version
 * the module metadata must request.
 */
static const struct kmod_kernel_export kernel_exports[] = {
    {"kmod_print", (uint64_t)(uintptr_t)kmod_print, KMOD_EXPORT_VERSION},
    {"kmod_alloc", (uint64_t)(uintptr_t)kmod_alloc, KMOD_EXPORT_VERSION},
    {"kmod_free", (uint64_t)(uintptr_t)kmod_free, KMOD_EXPORT_VERSION},
    {"kmod_ticks", (uint64_t)(uintptr_t)kmod_ticks, KMOD_EXPORT_VERSION},
    {"kmod_syscalls", (uint64_t)(uintptr_t)kmod_syscalls,
     KMOD_EXPORT_VERSION},
    /*
     * Modules are compiled with the same stack-protector flags as the kernel
     * (-fstack-protector-all). These two symbols let an instrumented module
     * install and verify the guard and route corruption to the kernel's panic
     * path.
     */
    {"__stack_chk_guard", (uint64_t)(uintptr_t)&__stack_chk_guard,
     KMOD_EXPORT_VERSION},
    {"__stack_chk_fail", (uint64_t)(uintptr_t)__stack_chk_fail,
     KMOD_EXPORT_VERSION},
    /*
     * Modules are compiled with the same -finstrument-functions policy as the
     * kernel. These hooks attribute module entries to the caller's registered
     * text range without giving the module access to kernel internals.
     */
    {"__cyg_profile_func_enter",
     (uint64_t)(uintptr_t)cyg_enter_entry, KMOD_EXPORT_VERSION},
    {"__cyg_profile_func_exit",
     (uint64_t)(uintptr_t)cyg_exit_entry, KMOD_EXPORT_VERSION},
#if CONFIG_COVERAGE
    /*
     * COVERAGE=1 modules carry the same trace-pc instrumentation. The module
     * loader resolves this hook through the explicit export whitelist.
     */
    {"__sanitizer_cov_trace_pc",
     (uint64_t)(uintptr_t)__sanitizer_cov_trace_pc, KMOD_EXPORT_VERSION},
#endif
};

#define KMOD_KERNEL_EXPORT_COUNT \
    (sizeof(kernel_exports) / sizeof(kernel_exports[0]))

static int kmod_error(const char **error, const char *message, int status)
{
    if (error != NULL) {
        *error = message;
    }
    return status;
}

static uint64_t kmod_region_base;

static uint64_t kmod_slot_base(uint32_t slot)
{
    return kmod_region_base + (uint64_t)slot * KMOD_SLOT_SIZE;
}

static uint64_t kmod_slot_first_page(uint32_t slot)
{
    return kmod_slot_base(slot) + KERNEL_PAGE_SIZE;
}

static const struct kmod_layout *kmod_layout_for_section(
    const struct kmod_image *image, uint16_t section_index)
{
    for (uint32_t i = 0; i < image->layout_count; i++) {
        if (image->layout[i].section_index == section_index) {
            return &image->layout[i];
        }
    }
    return NULL;
}

static bool kmod_section_name_valid(const struct kmod_image *image,
                                    uint32_t name_offset, const char **name)
{
    size_t length;

    if (name_offset >= image->section_names_size) {
        return false;
    }
    length = strnlen(image->section_names + name_offset,
                     (size_t)(image->section_names_size - name_offset));
    if (length == (size_t)(image->section_names_size - name_offset)) {
        return false;
    }
    if (name != NULL) {
        *name = image->section_names + name_offset;
    }
    return true;
}

static bool kmod_symbol_name_valid(const struct kmod_image *image,
                                   uint32_t name_offset, const char **name)
{
    size_t length;

    if (name_offset >= image->symbol_names_size) {
        return false;
    }
    length = strnlen(image->symbol_names + name_offset,
                     (size_t)(image->symbol_names_size - name_offset));
    if (length == (size_t)(image->symbol_names_size - name_offset)) {
        return false;
    }
    if (name != NULL) {
        *name = image->symbol_names + name_offset;
    }
    return true;
}

static bool kmod_name_is_safe(const char *name)
{
    if (name == NULL || name[0] == '\0') {
        return false;
    }

    for (size_t i = 0; name[i] != '\0'; i++) {
        char c = name[i];

        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.')) {
            return false;
        }
    }
    return true;
}

static bool kmod_range_in_file(uint64_t offset, uint64_t length,
                               uint64_t size)
{
    return offset <= size && length <= size - offset;
}

static int kmod_parse(const void *data, size_t size, struct kmod_image *image,
                      const char **error)
{
    const struct kmod_elf_header *header;
    uint64_t section_table_size;

    if (error != NULL) {
        *error = NULL;
    }
    if (data == NULL || image == NULL) {
        return kmod_error(error, "module data is NULL", -UAPI_EINVAL);
    }
    memset(image, 0, sizeof(*image));
    image->data = data;
    image->size = size;
    image->init_symbol = UINT16_MAX;
    image->exit_symbol = UINT16_MAX;
    image->info_section = UINT16_MAX;

    if (size < KMOD_ELF_HEADER_SIZE) {
        return kmod_error(error, "module is smaller than an ELF64 header",
                          -UAPI_EINVAL);
    }

    header = (const struct kmod_elf_header *)data;
    if (header->ident[0] != 0x7Fu || header->ident[1] != 'E' ||
        header->ident[2] != 'L' || header->ident[3] != 'F') {
        return kmod_error(error, "module is missing the ELF magic",
                          -UAPI_EINVAL);
    }
    if (header->ident[4] != 2u || header->ident[5] != 1u ||
        header->ident[6] != 1u) {
        return kmod_error(error, "module is not a little-endian ELF64 object",
                          -UAPI_EINVAL);
    }
    if (header->type != KMOD_ET_REL) {
        return kmod_error(error, "module is not an ET_REL object",
                          -UAPI_EINVAL);
    }
    if (header->machine != KMOD_EM_X86_64) {
        return kmod_error(error, "module has the wrong ELF machine",
                          -UAPI_EINVAL);
    }
    if (header->version != 1u || header->header_size != KMOD_ELF_HEADER_SIZE ||
        header->section_header_size != KMOD_ELF_SECTION_SIZE) {
        return kmod_error(error, "module has an unsupported ELF header",
                          -UAPI_EINVAL);
    }
    if (header->section_header_count == 0 ||
        header->section_header_count > KMOD_ELF_MAX_SECTIONS) {
        return kmod_error(error, "module has an invalid section count",
                          -UAPI_EINVAL);
    }
    if (header->section_name_index >= header->section_header_count) {
        return kmod_error(error, "module section-name table is invalid",
                          -UAPI_EINVAL);
    }

    section_table_size = (uint64_t)header->section_header_count *
                         KMOD_ELF_SECTION_SIZE;
    if (!kmod_range_in_file(header->section_header_offset,
                            section_table_size, size)) {
        return kmod_error(error, "module section table is outside the image",
                          -UAPI_EINVAL);
    }

    image->sections = (const struct kmod_elf_section *)(
        (const uint8_t *)data + header->section_header_offset);
    image->section_count = header->section_header_count;

    {
        const struct kmod_elf_section *names =
            &image->sections[header->section_name_index];

        if (names->type != KMOD_SHT_STRTAB ||
            !kmod_range_in_file(names->offset, names->size, size)) {
            return kmod_error(error, "module section-name table is invalid",
                              -UAPI_EINVAL);
        }
        image->section_names = (const char *)data + names->offset;
        image->section_names_size = names->size;
    }

    for (uint16_t i = 0; i < image->section_count; i++) {
        const struct kmod_elf_section *section = &image->sections[i];
        const char *name = NULL;

        if (!kmod_section_name_valid(image, section->name, &name)) {
            return kmod_error(error, "module has an invalid section name",
                              -UAPI_EINVAL);
        }

        if (section->type == KMOD_SHT_SYMTAB) {
            if (image->symbols != NULL) {
                return kmod_error(error, "module has more than one symbol table",
                                  -UAPI_EINVAL);
            }
            if (section->entry_size != KMOD_ELF_SYMBOL_SIZE ||
                section->size % KMOD_ELF_SYMBOL_SIZE != 0 ||
                section->size / KMOD_ELF_SYMBOL_SIZE > KMOD_ELF_MAX_SYMBOLS ||
                !kmod_range_in_file(section->offset, section->size, size) ||
                section->link >= image->section_count ||
                image->sections[section->link].type != KMOD_SHT_STRTAB ||
                !kmod_range_in_file(image->sections[section->link].offset,
                                    image->sections[section->link].size,
                                    size)) {
                return kmod_error(error, "module symbol table is invalid",
                                  -UAPI_EINVAL);
            }
            image->symbols = (const struct kmod_elf_symbol *)(
                (const uint8_t *)data + section->offset);
            image->symbol_count =
                (uint32_t)(section->size / KMOD_ELF_SYMBOL_SIZE);
            image->symtab_index = i;
            image->symbol_names = (const char *)data +
                                  image->sections[section->link].offset;
            image->symbol_names_size =
                image->sections[section->link].size;
        } else if (section->type == KMOD_SHT_RELA) {
            if (section->entry_size != KMOD_ELF_RELA_SIZE ||
                section->size % KMOD_ELF_RELA_SIZE != 0 ||
                !kmod_range_in_file(section->offset, section->size, size)) {
                return kmod_error(error, "module relocation table is invalid",
                                  -UAPI_EINVAL);
            }
        } else if (section->type == KMOD_SHT_REL) {
            return kmod_error(error, "module uses unsupported REL relocations",
                              -UAPI_EINVAL);
        }

        if (strcmp(name, KMOD_INFO_SECTION) == 0) {
            if (image->info_section != UINT16_MAX ||
                section->type != KMOD_SHT_PROGBITS ||
                (section->flags & KMOD_SHF_ALLOC) == 0 ||
                section->size != sizeof(struct kmod_info) ||
                !kmod_range_in_file(section->offset, section->size, size)) {
                return kmod_error(error, "module metadata section is invalid",
                                  -UAPI_EINVAL);
            }
            image->info_section = i;
            image->info = (const struct kmod_info *)(
                (const uint8_t *)data + section->offset);
        }

        if ((section->flags & KMOD_SHF_ALLOC) == 0) {
            continue;
        }
        /*
         * Allocated note sections carry toolchain metadata (for example
         * .note.gnu.property). They do not need to be mapped to run the
         * module and are ignored.
         */
        if (section->type == KMOD_SHT_NOTE) {
            continue;
        }
        if (section->type != KMOD_SHT_PROGBITS &&
            section->type != KMOD_SHT_NOBITS) {
            return kmod_error(error, "module has an unsupported allocated section",
                              -UAPI_EINVAL);
        }
        if (section->size == 0) {
            continue;
        }
        if ((section->flags & KMOD_SHF_WRITE) != 0 &&
            (section->flags & KMOD_SHF_EXECINSTR) != 0) {
            return kmod_error(error, "module section is writable and executable",
                              -UAPI_EINVAL);
        }
        if (section->type == KMOD_SHT_PROGBITS &&
            !kmod_range_in_file(section->offset, section->size, size)) {
            return kmod_error(error, "module section data is outside the image",
                              -UAPI_EINVAL);
        }
        if (section->alignment > KERNEL_PAGE_SIZE ||
            (section->alignment != 0 &&
             !mm_is_power_of_two(section->alignment))) {
            return kmod_error(error, "module section alignment is unsupported",
                              -UAPI_EINVAL);
        }
        if (image->layout_count >= KMOD_MAX_SECTIONS) {
            return kmod_error(error, "module has too many allocated sections",
                              -UAPI_EINVAL);
        }

        struct kmod_layout *layout = &image->layout[image->layout_count++];

        memset(layout, 0, sizeof(*layout));
        layout->section_index = i;
        layout->type = section->type;
        layout->flags = section->flags;
        layout->size = section->size;
        layout->file_offset = section->offset;
        layout->alignment = section->alignment;
    }

    if (image->symbols == NULL) {
        return kmod_error(error, "module has no symbol table", -UAPI_EINVAL);
    }
    if (image->info == NULL) {
        return kmod_error(error, "module has no .kmod_info section",
                          -UAPI_EINVAL);
    }
    if (image->info->magic != KMOD_INFO_MAGIC) {
        return kmod_error(error, "module metadata magic is invalid",
                          -UAPI_EINVAL);
    }
    if (image->info->abi_version != KMOD_ABI_VERSION) {
        return kmod_error(error, "module ABI version is not supported",
                          -UAPI_EINVAL);
    }
    if (image->info->export_version != KMOD_EXPORT_VERSION) {
        return kmod_error(error, "module export version is not supported",
                          -UAPI_EINVAL);
    }
    if (image->info->flags != 0) {
        return kmod_error(error, "module metadata flags are not zero",
                          -UAPI_EINVAL);
    }
    if (strnlen(image->info->name, KMOD_NAME_MAX) >= KMOD_NAME_MAX ||
        !kmod_name_is_safe(image->info->name)) {
        return kmod_error(error, "module name is invalid", -UAPI_EINVAL);
    }
    if (strnlen(image->info->version, KMOD_VERSION_MAX) >=
            KMOD_VERSION_MAX ||
        image->info->version[0] == '\0') {
        return kmod_error(error, "module version is invalid", -UAPI_EINVAL);
    }
    if (strnlen(image->info->description, KMOD_DESCRIPTION_MAX) >=
        KMOD_DESCRIPTION_MAX) {
        return kmod_error(error, "module description is invalid",
                          -UAPI_EINVAL);
    }

    {
        uint64_t span = 0;

        for (uint32_t i = 0; i < image->layout_count; i++) {
            struct kmod_layout *layout = &image->layout[i];
            uint64_t alignment = layout->alignment;

            if (alignment < KERNEL_PAGE_SIZE) {
                alignment = KERNEL_PAGE_SIZE;
            }
            layout->offset = mm_align_up(span, alignment);
            if (layout->offset > KMOD_MAX_IMAGE_SIZE ||
                layout->size > KMOD_MAX_IMAGE_SIZE - layout->offset) {
                return kmod_error(error, "module image is too large",
                                  -UAPI_ENOMEM);
            }
            span = layout->offset + mm_align_up(layout->size,
                                                KERNEL_PAGE_SIZE);
            if (span > KMOD_MAX_IMAGE_SIZE) {
                return kmod_error(error, "module image is too large",
                                  -UAPI_ENOMEM);
            }
        }
        image->span_size = mm_align_up(span, KERNEL_PAGE_SIZE);
        if (image->span_size == 0) {
            return kmod_error(error, "module has no allocated data",
                              -UAPI_EINVAL);
        }
    }

    for (uint32_t i = 0; i < image->symbol_count; i++) {
        const struct kmod_elf_symbol *symbol = &image->symbols[i];
        const char *name = NULL;
        uint8_t binding = (uint8_t)(symbol->info >> 4);
        uint8_t type = (uint8_t)(symbol->info & 0x0Fu);

        if (symbol->name == 0) {
            continue;
        }
        if (!kmod_symbol_name_valid(image, symbol->name, &name)) {
            return kmod_error(error, "module has an invalid symbol name",
                              -UAPI_EINVAL);
        }
        if (symbol->section == KMOD_SHN_UNDEF ||
            type == KMOD_STT_FILE || type == KMOD_STT_SECTION ||
            name[0] == '\0') {
            continue;
        }
        if (symbol->section == KMOD_SHN_ABS) {
            continue;
        }
        if (symbol->section == KMOD_SHN_COMMON) {
            return kmod_error(error, "module uses common symbols",
                              -UAPI_EINVAL);
        }
        if (symbol->section >= image->section_count) {
            return kmod_error(error, "module symbol section is invalid",
                              -UAPI_EINVAL);
        }
        if (binding != KMOD_STB_GLOBAL && binding != KMOD_STB_WEAK) {
            continue;
        }

        const struct kmod_layout *layout =
            kmod_layout_for_section(image, symbol->section);
        if (layout == NULL) {
            return kmod_error(error, "module symbol points at a non-allocated section",
                              -UAPI_EINVAL);
        }
        if (symbol->value > layout->size ||
            (symbol->size != 0 && symbol->size > layout->size - symbol->value)) {
            return kmod_error(error, "module symbol is outside its section",
                              -UAPI_EINVAL);
        }

        if (strcmp(name, "kmod_init") == 0) {
            if (image->init_symbol != UINT16_MAX ||
                (type != KMOD_STT_FUNC && type != KMOD_STT_NOTYPE) ||
                (layout->flags & KMOD_SHF_EXECINSTR) == 0) {
                return kmod_error(error, "module kmod_init is invalid",
                                  -UAPI_EINVAL);
            }
            image->init_symbol = (uint16_t)i;
        } else if (strcmp(name, "kmod_exit") == 0) {
            if (image->has_exit ||
                (type != KMOD_STT_FUNC && type != KMOD_STT_NOTYPE) ||
                (layout->flags & KMOD_SHF_EXECINSTR) == 0) {
                return kmod_error(error, "module kmod_exit is invalid",
                                  -UAPI_EINVAL);
            }
            image->has_exit = true;
            image->exit_symbol = (uint16_t)i;
        } else if (type == KMOD_STT_FUNC) {
            if (image->export_count >= KMOD_MAX_EXPORTS) {
                return kmod_error(error, "module exports too many functions",
                                  -UAPI_EINVAL);
            }
            image->export_symbols[image->export_count++] = i;
        }
    }

    if (image->init_symbol == UINT16_MAX) {
        return kmod_error(error, "module does not define kmod_init",
                          -UAPI_ENOENT);
    }

    return 0;
}

static int kmod_symbol_value(const struct kmod_image *image,
                             uint32_t symbol_index, uint64_t *value)
{
    const struct kmod_elf_symbol *symbol;
    const char *name = NULL;

    if (symbol_index >= image->symbol_count) {
        return -UAPI_EINVAL;
    }
    symbol = &image->symbols[symbol_index];

    if (symbol->section == KMOD_SHN_UNDEF) {
        if (!kmod_symbol_name_valid(image, symbol->name, &name) ||
            name[0] == '\0') {
            return -UAPI_EINVAL;
        }
        for (size_t i = 0; i < KMOD_KERNEL_EXPORT_COUNT; i++) {
            if (strcmp(name, kernel_exports[i].name) == 0) {
                if (kernel_exports[i].version != KMOD_EXPORT_VERSION) {
                    return -UAPI_EINVAL;
                }
                *value = kernel_exports[i].address;
                return 0;
            }
        }
        return -UAPI_ENOENT;
    }

    if (symbol->section == KMOD_SHN_ABS) {
        *value = symbol->value;
        return 0;
    }
    if (symbol->section == KMOD_SHN_COMMON ||
        symbol->section >= image->section_count) {
        return -UAPI_EINVAL;
    }

    const struct kmod_layout *layout =
        kmod_layout_for_section(image, symbol->section);
    if (layout == NULL || symbol->value > layout->size) {
        return -UAPI_EINVAL;
    }
    *value = layout->address + symbol->value;
    return 0;
}

static int kmod_apply_relocations(struct kmod_image *image,
                                  const char **error)
{
    for (uint16_t i = 0; i < image->section_count; i++) {
        const struct kmod_elf_section *section = &image->sections[i];
        const struct kmod_layout *layout;

        if (section->type != KMOD_SHT_RELA) {
            continue;
        }
        if (section->link != image->symtab_index) {
            return kmod_error(error, "module relocation symbol table is invalid",
                              -UAPI_EINVAL);
        }
        if (section->info >= image->section_count) {
            return kmod_error(error, "module relocation target is invalid",
                              -UAPI_EINVAL);
        }
        /*
         * Relocations against non-allocated sections (debug information and
         * toolchain notes) have no runtime effect. Only allocated sections
         * are mapped, so skip them instead of rejecting the module.
         */
        if ((image->sections[section->info].flags & KMOD_SHF_ALLOC) == 0) {
            continue;
        }
        layout = kmod_layout_for_section(image, (uint16_t)section->info);
        if (layout == NULL) {
            return kmod_error(error, "module relocation target is not allocated",
                              -UAPI_EINVAL);
        }
        if (section->size / KMOD_ELF_RELA_SIZE >
            KMOD_ELF_MAX_RELOCATIONS - image->relocation_count) {
            return kmod_error(error, "module has too many relocations",
                              -UAPI_EINVAL);
        }

        const struct kmod_elf_rela *relocations =
            (const struct kmod_elf_rela *)(image->data + section->offset);
        uint32_t count = (uint32_t)(section->size / KMOD_ELF_RELA_SIZE);

        for (uint32_t j = 0; j < count; j++) {
            const struct kmod_elf_rela *relocation = &relocations[j];
            uint32_t type = (uint32_t)(relocation->info & 0xFFFFFFFFu);
            uint32_t symbol_index = (uint32_t)(relocation->info >> 32);
            uint64_t symbol_value;
            uint64_t place;
            uint64_t width;
            int64_t signed_value;
            int64_t difference;

            if (type == KMOD_R_X86_64_NONE) {
                continue;
            }
            if (symbol_index >= image->symbol_count) {
                return kmod_error(error, "module relocation symbol is invalid",
                                  -UAPI_EINVAL);
            }
            if (kmod_symbol_value(image, symbol_index, &symbol_value) != 0) {
                return kmod_error(error, "module relocation symbol is undefined",
                                  -UAPI_ENOENT);
            }

            switch (type) {
            case KMOD_R_X86_64_64:
            case KMOD_R_X86_64_PC64:
                width = 8;
                break;
            case KMOD_R_X86_64_PC32:
            case KMOD_R_X86_64_PLT32:
            case KMOD_R_X86_64_32:
            case KMOD_R_X86_64_32S:
                width = 4;
                break;
            case KMOD_R_X86_64_16:
            case KMOD_R_X86_64_PC16:
                width = 2;
                break;
            case KMOD_R_X86_64_8:
            case KMOD_R_X86_64_PC8:
                width = 1;
                break;
            default:
                return kmod_error(error, "module uses an unsupported relocation",
                                  -UAPI_EINVAL);
            }

            if (relocation->offset > layout->size ||
                width > layout->size - relocation->offset) {
                return kmod_error(error, "module relocation is outside its section",
                                  -UAPI_EINVAL);
            }
            place = layout->address + relocation->offset;
            signed_value = (int64_t)symbol_value + relocation->addend;
            difference = signed_value - (int64_t)place;

            switch (type) {
            case KMOD_R_X86_64_64: {
                uint64_t result = symbol_value +
                                  (uint64_t)relocation->addend;
                memcpy((void *)(uintptr_t)place, &result, 8);
                break;
            }
            case KMOD_R_X86_64_PC64: {
                uint64_t result = (uint64_t)difference;
                memcpy((void *)(uintptr_t)place, &result, 8);
                break;
            }
            case KMOD_R_X86_64_PC32:
            case KMOD_R_X86_64_PLT32: {
                int32_t result;

                if (difference < INT32_MIN || difference > INT32_MAX) {
                    return kmod_error(error, "module PC32 relocation overflows",
                                      -UAPI_EINVAL);
                }
                result = (int32_t)difference;
                memcpy((void *)(uintptr_t)place, &result, 4);
                break;
            }
            case KMOD_R_X86_64_32: {
                uint32_t result = (uint32_t)signed_value;

                if (signed_value < 0 ||
                    (uint64_t)signed_value > UINT32_MAX) {
                    return kmod_error(error, "module 32-bit relocation overflows",
                                      -UAPI_EINVAL);
                }
                memcpy((void *)(uintptr_t)place, &result, 4);
                break;
            }
            case KMOD_R_X86_64_32S: {
                int32_t result;

                if (signed_value < INT32_MIN || signed_value > INT32_MAX) {
                    return kmod_error(error, "module 32S relocation overflows",
                                      -UAPI_EINVAL);
                }
                result = (int32_t)signed_value;
                memcpy((void *)(uintptr_t)place, &result, 4);
                break;
            }
            case KMOD_R_X86_64_16: {
                uint16_t result = (uint16_t)signed_value;

                if (signed_value < 0 ||
                    (uint64_t)signed_value > UINT16_MAX) {
                    return kmod_error(error, "module 16-bit relocation overflows",
                                      -UAPI_EINVAL);
                }
                memcpy((void *)(uintptr_t)place, &result, 2);
                break;
            }
            case KMOD_R_X86_64_PC16: {
                int16_t result;

                if (difference < INT16_MIN || difference > INT16_MAX) {
                    return kmod_error(error, "module PC16 relocation overflows",
                                      -UAPI_EINVAL);
                }
                result = (int16_t)difference;
                memcpy((void *)(uintptr_t)place, &result, 2);
                break;
            }
            case KMOD_R_X86_64_8: {
                uint8_t result = (uint8_t)signed_value;

                if (signed_value < 0 ||
                    (uint64_t)signed_value > UINT8_MAX) {
                    return kmod_error(error, "module 8-bit relocation overflows",
                                      -UAPI_EINVAL);
                }
                memcpy((void *)(uintptr_t)place, &result, 1);
                break;
            }
            case KMOD_R_X86_64_PC8: {
                int8_t result;

                if (difference < INT8_MIN || difference > INT8_MAX) {
                    return kmod_error(error, "module PC8 relocation overflows",
                                      -UAPI_EINVAL);
                }
                result = (int8_t)difference;
                memcpy((void *)(uintptr_t)place, &result, 1);
                break;
            }
            default:
                return kmod_error(error, "module uses an unsupported relocation",
                                  -UAPI_EINVAL);
            }
            image->relocation_count++;
        }
    }
    return 0;
}

static void kmod_unmap_slot(uint32_t slot, uint64_t page_count)
{
    uint64_t base = kmod_slot_first_page(slot);

    for (uint64_t i = 0; i < page_count; i++) {
        struct paging_query query;

        if (paging_query(base + i * KERNEL_PAGE_SIZE, &query) &&
            query.present) {
            uint64_t physical = query.physical;

            if (paging_unmap_page(base + i * KERNEL_PAGE_SIZE)) {
                pmm_free_frame(physical);
            }
        }
    }
}

static int kmod_map_image(struct kmod_image *image, uint32_t slot,
                          struct kmod_loaded *module, const char **error)
{
    uint64_t base = kmod_slot_first_page(slot);
    uint64_t pages = image->span_size / KERNEL_PAGE_SIZE;

    if (pages == 0 || pages > KMOD_MAX_PAGES) {
        return kmod_error(error, "module page count is invalid",
                          -UAPI_ENOMEM);
    }

    for (uint32_t i = 0; i < image->layout_count; i++) {
        image->layout[i].address = base + image->layout[i].offset;
    }

    module->base = base;
    module->page_count = 0;

    for (uint64_t i = 0; i < pages; i++) {
        uint64_t address = base + i * KERNEL_PAGE_SIZE;
        uint64_t physical = pmm_alloc_frame();

        if (physical == 0) {
            kmod_unmap_slot(slot, module->page_count);
            module->page_count = 0;
            return kmod_error(error, "module ran out of physical frames",
                              -UAPI_ENOMEM);
        }
        if (!paging_map_page(address, physical,
                             PAGE_WRITE | PAGE_NX)) {
            pmm_free_frame(physical);
            kmod_unmap_slot(slot, module->page_count);
            module->page_count = 0;
            return kmod_error(error, "module page mapping failed",
                              -UAPI_ENOMEM);
        }
        module->page_count++;
        memset((void *)(uintptr_t)address, 0, KERNEL_PAGE_SIZE);
    }

    for (uint32_t i = 0; i < image->layout_count; i++) {
        const struct kmod_layout *layout = &image->layout[i];

        if (layout->type == KMOD_SHT_PROGBITS) {
            memcpy((void *)(uintptr_t)layout->address,
                   image->data + layout->file_offset, layout->size);
        }
    }
    return 0;
}

static void kmod_protect_image(const struct kmod_image *image)
{
    for (uint32_t i = 0; i < image->layout_count; i++) {
        const struct kmod_layout *layout = &image->layout[i];
        uint64_t flags;
        uint64_t start = mm_align_down(layout->address, KERNEL_PAGE_SIZE);
        uint64_t end = mm_align_up(layout->address + layout->size,
                                   KERNEL_PAGE_SIZE);

        if ((layout->flags & KMOD_SHF_EXECINSTR) != 0) {
            flags = 0;
        } else if ((layout->flags & KMOD_SHF_WRITE) != 0) {
            flags = PAGE_WRITE | PAGE_NX;
        } else {
            flags = PAGE_NX;
        }
        for (uint64_t page = start; page < end; page += KERNEL_PAGE_SIZE) {
            (void)paging_protect_page(page, flags);
        }
    }
}

static int kmod_fill_exports(struct kmod_image *image,
                             struct kmod_loaded *module)
{
    uint64_t text_start = UINT64_MAX;
    uint64_t text_end = 0;
    uint64_t data_start = UINT64_MAX;
    uint64_t data_end = 0;

    module->export_count = 0;
    for (uint32_t i = 0; i < image->export_count; i++) {
        const struct kmod_elf_symbol *symbol =
            &image->symbols[image->export_symbols[i]];
        const char *name = NULL;
        uint64_t address;

        if (!kmod_symbol_name_valid(image, symbol->name, &name) ||
            kmod_symbol_value(image, image->export_symbols[i], &address) != 0) {
            return -UAPI_EINVAL;
        }
        strlcpy(module->exports[module->export_count].name, name,
                KMOD_EXPORT_NAME_MAX);
        module->exports[module->export_count].address = address;
        module->export_count++;
    }

    for (uint32_t i = 0; i < image->layout_count; i++) {
        const struct kmod_layout *layout = &image->layout[i];

        if ((layout->flags & KMOD_SHF_EXECINSTR) != 0) {
            if (layout->address < text_start) {
                text_start = layout->address;
            }
            if (layout->address + layout->size > text_end) {
                text_end = layout->address + layout->size;
            }
        } else if ((layout->flags & KMOD_SHF_WRITE) != 0) {
            if (layout->address < data_start) {
                data_start = layout->address;
            }
            if (layout->address + layout->size > data_end) {
                data_end = layout->address + layout->size;
            }
        }
    }

    module->text_start = text_start == UINT64_MAX ? 0 : text_start;
    module->text_end = text_end;
    module->data_start = data_start == UINT64_MAX ? 0 : data_start;
    module->data_end = data_end;

    for (uint32_t i = 0; i < image->layout_count; i++) {
        if (image->layout[i].section_index == image->info_section) {
            module->info_address = image->layout[i].address;
            break;
        }
    }
    return 0;
}

static struct kmod_loaded *kmod_find_loaded(const char *name)
{
    if (name == NULL) {
        return NULL;
    }
    for (uint32_t i = 0; i < KMOD_MAX_MODULES; i++) {
        if (loaded_modules[i].used &&
            strcmp(loaded_modules[i].name, name) == 0) {
            return &loaded_modules[i];
        }
    }
    return NULL;
}

static struct kmod_loaded *kmod_find_free_slot(uint32_t *slot)
{
    for (uint32_t i = 0; i < KMOD_MAX_MODULES; i++) {
        if (!loaded_modules[i].used) {
            *slot = i;
            return &loaded_modules[i];
        }
    }
    return NULL;
}

static int kmod_register_cfi(struct kmod_loaded *module)
{
    uint64_t start = module->base;
    uint64_t end = module->base + module->page_count * KERNEL_PAGE_SIZE;

    if (!cfi_register_range(start, end)) {
        return -UAPI_ENOMEM;
    }
    if (cfi_register(module->init_address, CFI_TYPE_MODULE_ENTRY,
                     "kmod_init") != 0 ||
        (module->exit_address != 0 &&
         cfi_register(module->exit_address, CFI_TYPE_MODULE_ENTRY,
                      "kmod_exit") != 0)) {
        (void)cfi_unregister_targets(start, end);
        (void)cfi_unregister_range(start, end);
        return -UAPI_EFAULT;
    }
    for (uint32_t i = 0; i < module->export_count; i++) {
        if (cfi_register(module->exports[i].address, CFI_TYPE_MODULE_EXPORT,
                         module->exports[i].name) != 0) {
            (void)cfi_unregister_targets(start, end);
            (void)cfi_unregister_range(start, end);
            return -UAPI_EFAULT;
        }
    }
    module->cfi_registered = true;
    return 0;
}

static void kmod_unregister_cfi(struct kmod_loaded *module)
{
    uint64_t start;
    uint64_t end;

    if (!module->cfi_registered) {
        return;
    }
    start = module->base;
    end = module->base + module->page_count * KERNEL_PAGE_SIZE;
    (void)cfi_unregister_targets(start, end);
    (void)cfi_unregister_range(start, end);
    module->cfi_registered = false;
}

static bool kmod_guard_invoke(uint64_t function, uint64_t arg0, uint64_t arg1,
                              uint32_t argc, uint32_t cfi_type,
                              uint64_t *result)
{
    uint64_t value = 0;
    enum cfi_denial reason = CFI_OK;

    if (cfi_check(function, cfi_type, &reason) != 0) {
        loader_stats.cfi_denials++;
        pr_warn("kmod: CFI denied target=0x%llx type=0x%x reason=%s",
                (unsigned long long)function, cfi_type,
                cfi_denial_name(reason));
        return false;
    }

    recovery.faulted = false;
    recovery.fault_rip = 0;
    recovery.fault_cr2 = 0;
    recovery.fault_vector = 0;
    recovery.fault_error = 0;
    recovery.cpu_index = percpu_index();
    recovery.active = true;

    if (kmod_recovery_enter(&recovery) == 0) {
        if (argc == 0) {
            value = ((uint64_t (*)(void))(uintptr_t)function)();
        } else if (argc == 1) {
            value = ((uint64_t (*)(uint64_t))(uintptr_t)function)(arg0);
        } else {
            value = ((uint64_t (*)(uint64_t, uint64_t))(uintptr_t)function)(
                arg0, arg1);
        }
        recovery.active = false;
        if (result != NULL) {
            *result = value;
        }
        return true;
    }

    recovery.active = false;
    return false;
}

static void kmod_unload_slot(struct kmod_loaded *module, bool call_exit)
{
    if (call_exit && module->exit_address != 0) {
        uint64_t ignored = 0;

        if (!kmod_guard_invoke(module->exit_address, 0, 0, 0,
                               CFI_TYPE_MODULE_ENTRY, &ignored)) {
            loader_stats.faults++;
            module->fault_count++;
            pr_warn("kmod: exit fault in module \"%s\" rip=0x%llx cr2=0x%llx",
                    module->name,
                    (unsigned long long)loader_stats.last_fault_rip,
                    (unsigned long long)loader_stats.last_fault_cr2);
        }
    }

    uint32_t slot = (uint32_t)((module - loaded_modules));
    instrumentation_unregister_module(module->name);
    coverage_unregister_module(module->name);
    kmod_unregister_cfi(module);
    kmod_unmap_slot(slot, module->page_count);
    memset(module, 0, sizeof(*module));
    if (loader_stats.active > 0) {
        loader_stats.active--;
    }
    loader_stats.unloads++;
}

static int kmod_load_internal(const char *source, const void *data, size_t size,
                              const char **error, bool enforce_lockdown,
                              bool enforce_signature)
{
    struct kmod_image image;
    struct kmod_loaded *module;
    uint32_t slot = 0;
    uint64_t flags;
    uint64_t init_result = 0;
    int status;

    if (error != NULL) {
        *error = NULL;
    }
    if (enforce_lockdown && !lockdown_module_load_permitted()) {
        (void)audit_emit(AUDIT_TYPE_MODULE_DENIED, -UAPI_EPERM, 0, size);
        return kmod_error(error, "lockdown denies module loading",
                          -UAPI_EPERM);
    }
    if (!loader_initialized) {
        return kmod_error(error, "module loader is not initialized",
                          -UAPI_EINVAL);
    }
    if (data == NULL || size == 0) {
        return kmod_error(error, "module image is empty", -UAPI_EINVAL);
    }
    if (size > KMOD_MAX_IMAGE_SIZE) {
        return kmod_error(error, "module image is too large", -UAPI_ENOMEM);
    }

    if (enforce_signature) {
        const char *signature_error = NULL;

        status = kmod_signature_verify(data, size, NULL, &signature_error);
        if (status != 0) {
            flags = spinlock_lock_irqsave(&loader_lock);
            loader_stats.failures++;
            loader_stats.signature_failures++;
            spinlock_unlock_irqrestore(&loader_lock, flags);
            (void)audit_emit(AUDIT_TYPE_MODULE_SIGNATURE, status, size,
                             kmod_signature_peek_key_id(data, size));
            return kmod_error(error,
                              signature_error != NULL
                                  ? signature_error
                                  : "module signature verification failed",
                              status);
        }
        flags = spinlock_lock_irqsave(&loader_lock);
        loader_stats.signatures_verified++;
        spinlock_unlock_irqrestore(&loader_lock, flags);
    }

    flags = spinlock_lock_irqsave(&loader_lock);
    status = kmod_parse(data, size, &image, error);
    if (status != 0) {
        loader_stats.failures++;
        spinlock_unlock_irqrestore(&loader_lock, flags);
        return status;
    }
    if (kmod_find_loaded(image.info->name) != NULL) {
        loader_stats.failures++;
        status = kmod_error(error, "module name is already loaded",
                            -UAPI_EEXIST);
        spinlock_unlock_irqrestore(&loader_lock, flags);
        return status;
    }
    module = kmod_find_free_slot(&slot);
    if (module == NULL) {
        loader_stats.failures++;
        status = kmod_error(error, "no free module slot", -UAPI_ENOSPC);
        spinlock_unlock_irqrestore(&loader_lock, flags);
        return status;
    }

    memset(module, 0, sizeof(*module));
    module->base = kmod_slot_first_page(slot);
    status = kmod_map_image(&image, slot, module, error);
    if (status != 0) {
        loader_stats.failures++;
        memset(module, 0, sizeof(*module));
        spinlock_unlock_irqrestore(&loader_lock, flags);
        return status;
    }

    status = kmod_apply_relocations(&image, error);
    if (status != 0) {
        loader_stats.failures++;
        kmod_unmap_slot(slot, module->page_count);
        memset(module, 0, sizeof(*module));
        spinlock_unlock_irqrestore(&loader_lock, flags);
        return status;
    }

    if (kmod_symbol_value(&image, image.init_symbol,
                          &module->init_address) != 0) {
        loader_stats.failures++;
        kmod_unmap_slot(slot, module->page_count);
        memset(module, 0, sizeof(*module));
        spinlock_unlock_irqrestore(&loader_lock, flags);
        return kmod_error(error, "module kmod_init address is invalid",
                          -UAPI_EINVAL);
    }
    if (image.has_exit) {
        if (kmod_symbol_value(&image, image.exit_symbol,
                              &module->exit_address) != 0) {
            loader_stats.failures++;
            kmod_unmap_slot(slot, module->page_count);
            memset(module, 0, sizeof(*module));
            spinlock_unlock_irqrestore(&loader_lock, flags);
            return kmod_error(error, "module kmod_exit address is invalid",
                              -UAPI_EINVAL);
        }
    }
    if (kmod_fill_exports(&image, module) != 0) {
        loader_stats.failures++;
        kmod_unmap_slot(slot, module->page_count);
        memset(module, 0, sizeof(*module));
        spinlock_unlock_irqrestore(&loader_lock, flags);
        return kmod_error(error, "module exports could not be resolved",
                          -UAPI_EINVAL);
    }

    strlcpy(module->name, image.info->name, sizeof(module->name));
    strlcpy(module->version, image.info->version, sizeof(module->version));
    module->refcount = 0;
    module->used = true;
    loader_stats.active++;

    kmod_protect_image(&image);
    status = kmod_register_cfi(module);
    if (status != 0) {
        loader_stats.failures++;
        kmod_unmap_slot(slot, module->page_count);
        memset(module, 0, sizeof(*module));
        loader_stats.active--;
        spinlock_unlock_irqrestore(&loader_lock, flags);
        return kmod_error(error, "module CFI registration failed", status);
    }
    loader_stats.cfi_registrations += module->export_count + 1u +
        (module->exit_address != 0 ? 1u : 0u);
    instrumentation_register_module(module->name, module->text_start,
                                    module->text_end);
    coverage_register_module(module->name, module->text_start,
                             module->text_end);

    if (!kmod_guard_invoke(module->init_address, 0, 0, 0,
                           CFI_TYPE_MODULE_ENTRY, &init_result)) {
        loader_stats.faults++;
        module->fault_count++;
        pr_warn("kmod: init fault in module \"%s\" rip=0x%llx cr2=0x%llx",
                module->name,
                (unsigned long long)loader_stats.last_fault_rip,
                (unsigned long long)loader_stats.last_fault_cr2);
        instrumentation_unregister_module(module->name);
        coverage_unregister_module(module->name);
        kmod_unregister_cfi(module);
        kmod_unmap_slot(slot, module->page_count);
        memset(module, 0, sizeof(*module));
        loader_stats.active--;
        loader_stats.failures++;
        spinlock_unlock_irqrestore(&loader_lock, flags);
        return kmod_error(error, "module kmod_init faulted", -UAPI_EFAULT);
    }
    if ((int64_t)init_result != 0) {
        loader_stats.init_failures++;
        loader_stats.failures++;
        instrumentation_unregister_module(module->name);
        coverage_unregister_module(module->name);
        kmod_unregister_cfi(module);
        kmod_unmap_slot(slot, module->page_count);
        memset(module, 0, sizeof(*module));
        loader_stats.active--;
        spinlock_unlock_irqrestore(&loader_lock, flags);
        return kmod_error(error, "module kmod_init returned an error",
                          -UAPI_EINVAL);
    }

    loader_stats.loads++;
    loader_stats.symbols_resolved += image.export_count;
    loader_stats.relocations += image.relocation_count;
    pr_info("kmod: loaded \"%s\" version=%s source=%s pages=%llu relocations=%llu exports=%u",
            module->name, module->version,
            source != NULL ? source : "(memory)",
            (unsigned long long)module->page_count,
            (unsigned long long)image.relocation_count,
            (unsigned int)module->export_count);
    trace_record(UAPI_TRACE_CAT_KMOD, UAPI_TRACE_KMOD_LOAD,
                 module->page_count, image.relocation_count);
    (void)audit_emit(AUDIT_TYPE_MODULE_LOAD, 0, module->page_count,
                     image.relocation_count);
    spinlock_unlock_irqrestore(&loader_lock, flags);
    return 0;
}

int kmod_load(const char *source, const void *data, size_t size,
              const char **error)
{
    return kmod_load_internal(source, data, size, error, true, true);
}

int kmod_load_boot(const char *path, const char **error)
{
    const struct kernel_module *module;

    if (error != NULL) {
        *error = NULL;
    }
    if (!lockdown_module_load_permitted()) {
        (void)audit_emit(AUDIT_TYPE_MODULE_DENIED, -UAPI_EPERM, 1, 0);
        return kmod_error(error, "lockdown denies module loading",
                          -UAPI_EPERM);
    }
    module = module_find(path);
    if (module == NULL) {
        return kmod_error(error, "boot module was not found", -UAPI_ENOENT);
    }
    return kmod_load(path, module->data, module->size, error);
}

#if CONFIG_SELFTEST
int kmod_load_boot_selftest(const char *path, const char **error)
{
    const struct kernel_module *module;

    if (error != NULL) {
        *error = NULL;
    }
    module = module_find(path);
    if (module == NULL) {
        return kmod_error(error, "boot module was not found", -UAPI_ENOENT);
    }
    return kmod_load_internal(path, module->data, module->size, error, false,
                              true);
}

int kmod_load_selftest_verified(const char *source, const void *data,
                                size_t size, const char **error)
{
    return kmod_load_internal(source, data, size, error, false, true);
}

int kmod_load_selftest_unchecked(const char *source, const void *data,
                                 size_t size, const char **error)
{
    return kmod_load_internal(source, data, size, error, false, false);
}
#endif

int kmod_unload(const char *name)
{
    struct kmod_loaded *module;
    uint64_t pages;
    uint64_t flags;

    if (name == NULL) {
        return -UAPI_EINVAL;
    }

    flags = spinlock_lock_irqsave(&loader_lock);
    module = kmod_find_loaded(name);
    if (module == NULL) {
        spinlock_unlock_irqrestore(&loader_lock, flags);
        return -UAPI_ENOENT;
    }
    if (module->refcount != 0) {
        spinlock_unlock_irqrestore(&loader_lock, flags);
        return -UAPI_EBUSY;
    }

    pages = module->page_count;
    kmod_unload_slot(module, true);
    trace_record(UAPI_TRACE_CAT_KMOD, UAPI_TRACE_KMOD_UNLOAD, pages,
                 loader_stats.active);
    spinlock_unlock_irqrestore(&loader_lock, flags);
    return 0;
}

int kmod_get_ref(const char *name)
{
    struct kmod_loaded *module;
    uint64_t flags;

    flags = spinlock_lock_irqsave(&loader_lock);
    module = kmod_find_loaded(name);
    if (module == NULL) {
        spinlock_unlock_irqrestore(&loader_lock, flags);
        return -UAPI_ENOENT;
    }
    module->refcount++;
    spinlock_unlock_irqrestore(&loader_lock, flags);
    return 0;
}

int kmod_put_ref(const char *name)
{
    struct kmod_loaded *module;
    uint64_t flags;

    flags = spinlock_lock_irqsave(&loader_lock);
    module = kmod_find_loaded(name);
    if (module == NULL || module->refcount == 0) {
        spinlock_unlock_irqrestore(&loader_lock, flags);
        return -UAPI_EINVAL;
    }
    module->refcount--;
    spinlock_unlock_irqrestore(&loader_lock, flags);
    return 0;
}

int kmod_call(const char *name, const char *symbol, uint64_t arg0,
              uint64_t arg1, uint32_t argc, uint64_t *result)
{
    struct kmod_loaded *module;
    uint64_t function = 0;
    uint64_t flags;
    int status = 0;

    if (name == NULL || symbol == NULL || argc > 2) {
        return -UAPI_EINVAL;
    }

    flags = spinlock_lock_irqsave(&loader_lock);
    module = kmod_find_loaded(name);
    if (module == NULL) {
        spinlock_unlock_irqrestore(&loader_lock, flags);
        return -UAPI_ENOENT;
    }
    for (uint32_t i = 0; i < module->export_count; i++) {
        uint32_t index = (uint32_t)nospec_index(i, module->export_count);

        nospec_masks++;
        if (strcmp(module->exports[index].name, symbol) == 0) {
            function = module->exports[index].address;
            break;
        }
    }
    if (function == 0) {
        spinlock_unlock_irqrestore(&loader_lock, flags);
        return -UAPI_ENOENT;
    }

    loader_stats.calls++;
    if (!kmod_guard_invoke(function, arg0, arg1, argc,
                           CFI_TYPE_MODULE_EXPORT, result)) {
        loader_stats.faults++;
        module->fault_count++;
        pr_warn("kmod: call fault in module \"%s\" symbol=%s rip=0x%llx cr2=0x%llx",
                module->name, symbol,
                (unsigned long long)loader_stats.last_fault_rip,
                (unsigned long long)loader_stats.last_fault_cr2);
        kmod_unload_slot(module, false);
        status = -UAPI_EFAULT;
    }

    spinlock_unlock_irqrestore(&loader_lock, flags);
    return status;
}

uint64_t kmod_nospec_masks(void)
{
    return nospec_masks;
}

bool kmod_is_loaded(const char *name)
{
    uint64_t flags = spinlock_lock_irqsave(&loader_lock);
    bool found = kmod_find_loaded(name) != NULL;

    spinlock_unlock_irqrestore(&loader_lock, flags);
    return found;
}

uint32_t kmod_loaded_count(void)
{
    uint32_t count = 0;

    for (uint32_t i = 0; i < KMOD_MAX_MODULES; i++) {
        if (loaded_modules[i].used) {
            count++;
        }
    }
    return count;
}

const struct kmod_stats *kmod_get_stats(void)
{
    return &loader_stats;
}

const char *kmod_name_for_address(uint64_t address)
{
    /*
     * Diagnostics only: a canary failure may occur with the loader lock held
     * or from an interrupt context, so this scan must never take a lock. The
     * name array is static and remains allocated after unload; a racing
     * unload can at worst report a stale name on one panic line.
     */
    for (uint32_t i = 0; i < KMOD_MAX_MODULES; i++) {
        struct kmod_loaded *module = &loaded_modules[i];
        uint64_t start;
        uint64_t end;

        if (!__atomic_load_n(&module->used, __ATOMIC_ACQUIRE)) {
            continue;
        }
        start = __atomic_load_n(&module->text_start, __ATOMIC_RELAXED);
        end = __atomic_load_n(&module->text_end, __ATOMIC_RELAXED);
        /*
         * A call to the noreturn compiler failure stub can be the final
         * instruction of the module's text section; its captured return
         * address is then exactly text_end. Include the end address so a
         * module canary panic still names the module that owns the call site.
         */
        if (address >= start && address <= end) {
            return module->name;
        }
    }
    return NULL;
}

const struct kmod_loaded_info *kmod_get_info(uint32_t index)
{
    static struct kmod_loaded_info info;
    uint32_t seen = 0;

    for (uint32_t i = 0; i < KMOD_MAX_MODULES; i++) {
        if (!loaded_modules[i].used) {
            continue;
        }
        if (seen != index) {
            seen++;
            continue;
        }
        memset(&info, 0, sizeof(info));
        strlcpy(info.name, loaded_modules[i].name, sizeof(info.name));
        strlcpy(info.version, loaded_modules[i].version,
                sizeof(info.version));
        info.base = loaded_modules[i].base;
        info.page_count = loaded_modules[i].page_count;
        info.text_start = loaded_modules[i].text_start;
        info.text_end = loaded_modules[i].text_end;
        info.data_start = loaded_modules[i].data_start;
        info.data_end = loaded_modules[i].data_end;
        info.info_address = loaded_modules[i].info_address;
        info.refcount = loaded_modules[i].refcount;
        info.fault_count = loaded_modules[i].fault_count;
        return &info;
    }
    return NULL;
}

bool kmod_recovery_handle(struct exception_frame *frame)
{
    if (frame == NULL || !recovery.active ||
        recovery.cpu_index != percpu_index()) {
        return false;
    }
    if (frame->vector >= 32 || frame->vector == EXC_NMI ||
        frame->vector == EXC_DOUBLE_FAULT ||
        frame->vector == EXC_MACHINE_CHECK) {
        return false;
    }

    recovery.faulted = true;
    recovery.fault_rip = frame->rip;
    recovery.fault_cr2 = cpu_read_cr2();
    recovery.fault_vector = frame->vector;
    recovery.fault_error = frame->error_code;
    loader_stats.last_fault_rip = frame->rip;
    loader_stats.last_fault_cr2 = cpu_read_cr2();

    /*
     * Resume at the assembly stub with the caller's callee-saved state. The
     * stub switches back to the saved stack and returns 1 from
     * kmod_recovery_enter(), which turns the fault into a normal error path.
     */
    frame->rip = (uint64_t)(uintptr_t)kmod_recovery_resume;
    frame->rbp = recovery.rbp;
    frame->rbx = recovery.rbx;
    frame->r12 = recovery.r12;
    frame->r13 = recovery.r13;
    frame->r14 = recovery.r14;
    frame->r15 = recovery.r15;
    frame->rflags = recovery.rflags;
    return true;
}

void kmod_loader_init(void)
{
    /*
     * Keep the module arena within signed 32-bit reach of the kernel image so
     * PC-relative relocations against kernel exports stay encodable. The
     * kernel may be loaded anywhere in the top 2 GiB, so place the arena above
     * the image when that fits, otherwise below it.
     */
    uint64_t kernel = boot_kernel_virtual_base();
    uint64_t above = kernel + KMOD_REGION_OFFSET;
    if (above > kernel && above + KMOD_REGION_SIZE > above) {
        kmod_region_base = above;
    } else {
        kmod_region_base = kernel - KMOD_REGION_OFFSET;
    }

    memset(loaded_modules, 0, sizeof(loaded_modules));
    memset(&loader_stats, 0, sizeof(loader_stats));
    memset(&recovery, 0, sizeof(recovery));
    loader_stats.capacity = KMOD_MAX_MODULES;
    loader_initialized = true;
    module_keyring_init();

    pr_info("kmod: loader ABI=%u export_version=%u exports=%u slots=%u region=0x%llx",
            KMOD_ABI_VERSION, KMOD_EXPORT_VERSION,
            (unsigned int)KMOD_KERNEL_EXPORT_COUNT,
            KMOD_MAX_MODULES, (unsigned long long)kmod_region_base);
    pr_info("kmod: signature policy=enforce algorithm=rsa2048-pkcs1v15-sha256 key=%u",
            kmod_signature_key_id());
}

void kmod_loader_report(void)
{
    pr_info("kmod: active=%u/%u loads=%llu unloads=%llu failures=%llu init_failures=%llu faults=%llu relocations=%llu calls=%llu signatures_verified=%llu signature_failures=%llu",
            loader_stats.active, loader_stats.capacity,
            (unsigned long long)loader_stats.loads,
            (unsigned long long)loader_stats.unloads,
            (unsigned long long)loader_stats.failures,
            (unsigned long long)loader_stats.init_failures,
            (unsigned long long)loader_stats.faults,
            (unsigned long long)loader_stats.relocations,
            (unsigned long long)loader_stats.calls,
            (unsigned long long)loader_stats.signatures_verified,
            (unsigned long long)loader_stats.signature_failures);

    for (uint32_t i = 0; i < KMOD_MAX_MODULES; i++) {
        if (!loaded_modules[i].used) {
            continue;
        }
        pr_info("kmod: [%u] name=\"%s\" version=\"%s\" base=0x%llx pages=%llu text=0x%llx-0x%llx data=0x%llx-0x%llx refs=%u faults=%u",
                i, loaded_modules[i].name, loaded_modules[i].version,
                (unsigned long long)loaded_modules[i].base,
                (unsigned long long)loaded_modules[i].page_count,
                (unsigned long long)loaded_modules[i].text_start,
                (unsigned long long)loaded_modules[i].text_end,
                (unsigned long long)loaded_modules[i].data_start,
                (unsigned long long)loaded_modules[i].data_end,
                loaded_modules[i].refcount,
                loaded_modules[i].fault_count);
    }

    module_keyring_report();
}
