#ifndef KERNEL_ELF_H
#define KERNEL_ELF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ELF_MAX_LOAD_SEGMENTS 8u
#define ELF_PAGE_SIZE 4096ull

#define ELF_PF_X (1u << 0)
#define ELF_PF_W (1u << 1)
#define ELF_PF_R (1u << 2)

struct elf_segment {
    uint64_t offset;
    uint64_t virtual_address;
    uint64_t file_size;
    uint64_t memory_size;
    uint32_t flags;
    bool writable;
    bool executable;
};

struct elf_image {
    uint64_t entry;
    uint32_t segment_count;
    struct elf_segment segments[ELF_MAX_LOAD_SEGMENTS];
};

/*
 * Validate an in-memory ELF64 executable. This is a parser only: it never maps
 * or copies anything. On failure it returns false and, when provided, stores a
 * static diagnostic string in *error.
 */
bool elf_validate(const void *data, size_t size, struct elf_image *image,
                  const char **error);

#endif /* KERNEL_ELF_H */
