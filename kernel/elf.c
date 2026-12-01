#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <kernel/compiler.h>
#include <kernel/elf.h>
#include <kernel/mm.h>
#include <kernel/string.h>

#define ELF_EI_NIDENT 16u
#define ELF_EI_MAG0 0u
#define ELF_EI_MAG1 1u
#define ELF_EI_MAG2 2u
#define ELF_EI_MAG3 3u
#define ELF_EI_CLASS 4u
#define ELF_EI_DATA 5u
#define ELF_EI_VERSION 6u
#define ELF_CLASS64 2u
#define ELF_DATA_LSB 1u
#define ELF_VERSION_CURRENT 1u
#define ELF_ET_EXEC 2u
#define ELF_EM_X86_64 62u
#define ELF_PT_LOAD 1u
#define ELF_PT_INTERP 3u
#define ELF_HEADER_SIZE 64u
#define ELF_PROGRAM_HEADER_SIZE 56u
#define ELF_MAX_PROGRAM_HEADERS 64u

struct elf64_header {
    uint8_t ident[ELF_EI_NIDENT];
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

struct elf64_program_header {
    uint32_t type;
    uint32_t flags;
    uint64_t offset;
    uint64_t virtual_address;
    uint64_t physical_address;
    uint64_t file_size;
    uint64_t memory_size;
    uint64_t alignment;
} KERNEL_PACKED;

_Static_assert(sizeof(struct elf64_header) == ELF_HEADER_SIZE,
               "ELF64 header size mismatch");
_Static_assert(sizeof(struct elf64_program_header) == ELF_PROGRAM_HEADER_SIZE,
               "ELF64 program header size mismatch");

static bool elf_fail(const char **error, const char *message)
{
    if (error != NULL) {
        *error = message;
    }
    return false;
}

static bool elf_segment_overlaps(const struct elf_image *image,
                                 uint64_t page_start, uint64_t page_end)
{
    for (uint32_t i = 0; i < image->segment_count; i++) {
        const struct elf_segment *segment = &image->segments[i];
        uint64_t start = mm_align_down(segment->virtual_address,
                                      ELF_PAGE_SIZE);
        uint64_t end = mm_align_up(segment->virtual_address +
                                   segment->memory_size, ELF_PAGE_SIZE);

        if (page_start < end && start < page_end) {
            return true;
        }
    }
    return false;
}

bool elf_validate(const void *data, size_t size, struct elf_image *image,
                  const char **error)
{
    const struct elf64_header *header;
    uint64_t program_header_end;
    uint32_t load_count = 0;

    if (error != NULL) {
        *error = NULL;
    }
    if (image == NULL) {
        return elf_fail(error, "no image output");
    }
    memset(image, 0, sizeof(*image));

    if (data == NULL || size < ELF_HEADER_SIZE) {
        return elf_fail(error, "image is smaller than an ELF64 header");
    }

    header = (const struct elf64_header *)data;
    if (header->ident[ELF_EI_MAG0] != 0x7Fu ||
        header->ident[ELF_EI_MAG1] != 'E' ||
        header->ident[ELF_EI_MAG2] != 'L' ||
        header->ident[ELF_EI_MAG3] != 'F') {
        return elf_fail(error, "missing ELF magic");
    }
    if (header->ident[ELF_EI_CLASS] != ELF_CLASS64) {
        return elf_fail(error, "not an ELF64 image");
    }
    if (header->ident[ELF_EI_DATA] != ELF_DATA_LSB) {
        return elf_fail(error, "not a little-endian image");
    }
    if (header->ident[ELF_EI_VERSION] != ELF_VERSION_CURRENT ||
        header->version != ELF_VERSION_CURRENT) {
        return elf_fail(error, "unsupported ELF version");
    }
    if (header->type != ELF_ET_EXEC) {
        return elf_fail(error, "only ET_EXEC images are supported");
    }
    if (header->machine != ELF_EM_X86_64) {
        return elf_fail(error, "wrong ELF machine");
    }
    if (header->header_size != ELF_HEADER_SIZE ||
        header->program_header_size != ELF_PROGRAM_HEADER_SIZE) {
        return elf_fail(error, "unexpected ELF header sizes");
    }
    if (header->program_header_count == 0 ||
        header->program_header_count > ELF_MAX_PROGRAM_HEADERS) {
        return elf_fail(error, "invalid program-header count");
    }
    if (header->program_header_offset >
        UINT64_MAX - (uint64_t)header->program_header_count *
                         ELF_PROGRAM_HEADER_SIZE) {
        return elf_fail(error, "program-header table overflows");
    }
    program_header_end =
        header->program_header_offset +
        (uint64_t)header->program_header_count * ELF_PROGRAM_HEADER_SIZE;
    if (program_header_end > size) {
        return elf_fail(error, "program-header table is outside the image");
    }

    const uint8_t *bytes = data;
    for (uint32_t i = 0; i < header->program_header_count; i++) {
        const struct elf64_program_header *program =
            (const struct elf64_program_header *)(bytes +
                header->program_header_offset +
                (uint64_t)i * ELF_PROGRAM_HEADER_SIZE);
        struct elf_segment segment;
        uint64_t page_start;
        uint64_t page_end;

        /*
         * M47 is a static ET_EXEC-only exec. A PT_INTERP request would recurse
         * through a dynamic linker we do not provide, so reject it explicitly
         * instead of silently ignoring the segment.
         */
        if (program->type == ELF_PT_INTERP) {
            return elf_fail(error,
                            "dynamic interpreters are not supported");
        }
        if (program->type != ELF_PT_LOAD) {
            continue;
        }
        if (load_count >= ELF_MAX_LOAD_SEGMENTS) {
            return elf_fail(error, "too many PT_LOAD segments");
        }
        if (program->memory_size == 0) {
            return elf_fail(error, "empty PT_LOAD segment");
        }
        if (program->file_size > program->memory_size) {
            return elf_fail(error, "PT_LOAD file size exceeds memory size");
        }
        if (program->file_size > size ||
            (program->file_size != 0 &&
             program->offset > (uint64_t)size - program->file_size)) {
            return elf_fail(error, "PT_LOAD file range is outside the image");
        }
        if (program->virtual_address >
            UINT64_MAX - program->memory_size) {
            return elf_fail(error, "PT_LOAD virtual range overflows");
        }
        if ((program->flags & ~(ELF_PF_R | ELF_PF_W | ELF_PF_X)) != 0) {
            return elf_fail(error, "PT_LOAD has unsupported permission bits");
        }
        if ((program->flags & ELF_PF_W) != 0 &&
            (program->flags & ELF_PF_X) != 0) {
            return elf_fail(error, "writable-executable segment violates W^X");
        }
        if (program->alignment > 1) {
            if (!mm_is_power_of_two(program->alignment) ||
                (program->virtual_address % program->alignment) !=
                (program->offset % program->alignment)) {
                return elf_fail(error, "PT_LOAD alignment is inconsistent");
            }
        }

        memset(&segment, 0, sizeof(segment));
        segment.offset = program->offset;
        segment.virtual_address = program->virtual_address;
        segment.file_size = program->file_size;
        segment.memory_size = program->memory_size;
        segment.flags = program->flags;
        segment.writable = (program->flags & ELF_PF_W) != 0;
        segment.executable = (program->flags & ELF_PF_X) != 0;

        page_start = mm_align_down(segment.virtual_address, ELF_PAGE_SIZE);
        page_end = mm_align_up(segment.virtual_address + segment.memory_size,
                               ELF_PAGE_SIZE);
        if (page_end <= page_start) {
            return elf_fail(error, "PT_LOAD page range overflows");
        }
        if (elf_segment_overlaps(image, page_start, page_end)) {
            return elf_fail(error, "PT_LOAD segments share a page");
        }

        image->segments[load_count] = segment;
        load_count++;
    }

    if (load_count == 0) {
        return elf_fail(error, "image has no PT_LOAD segments");
    }
    image->entry = header->entry;
    image->segment_count = load_count;

    for (uint32_t i = 0; i < image->segment_count; i++) {
        const struct elf_segment *segment = &image->segments[i];

        if (!segment->executable) {
            continue;
        }
        if (image->entry >= segment->virtual_address &&
            image->entry < segment->virtual_address + segment->memory_size) {
            return true;
        }
    }

    return elf_fail(error, "entry point is not in an executable segment");
}
