#ifndef UAPI_KMOD_H
#define UAPI_KMOD_H

#include <stdint.h>

/*
 * Stable loadable-kernel-module ABI.
 *
 * Modules are ET_REL ELF64 objects built separately from the kernel. The
 * kernel loader validates this metadata, lays out SHF_ALLOC sections, applies
 * x86-64 relocations, resolves imports against the versioned kernel export
 * table, and calls the module's kmod_init/kmod_exit symbols.
 *
 * This header is the only contract shared by the kernel and modules. It is
 * deliberately small and is not a Linux module ABI.
 */

#define KMOD_INFO_MAGIC 0x444f4d4bu /* "KMOD" in little-endian byte order */
#define KMOD_ABI_VERSION 1u
#define KMOD_EXPORT_VERSION 1u
#define KMOD_INFO_SECTION ".kmod_info"
#define KMOD_NAME_MAX 32u
#define KMOD_VERSION_MAX 16u
#define KMOD_DESCRIPTION_MAX 64u

struct kmod_info {
    uint32_t magic;
    uint16_t abi_version;
    uint16_t export_version;
    uint32_t flags;
    char name[KMOD_NAME_MAX];
    char version[KMOD_VERSION_MAX];
    char description[KMOD_DESCRIPTION_MAX];
} __attribute__((packed));

/* Kernel exports available to modules at ABI/export version 1. */
void kmod_print(const char *message);
void *kmod_alloc(uint64_t size);
void kmod_free(void *pointer);
uint64_t kmod_ticks(void);
uint64_t kmod_syscalls(void);

#endif /* UAPI_KMOD_H */
