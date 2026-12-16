#ifndef UAPI_FUZZ_H
#define UAPI_FUZZ_H

#include <stdint.h>

/*
 * M53 coverage-guided fuzzing interface.
 *
 * This header describes the shared coverage view and the versioned corpus
 * format. Neither is part of the stable syscall ABI: the view is mapped
 * read-only only in FUZZ=1 builds, and the corpus is consumed by the
 * initramfs-only /bin/fuzz driver. No syscall is added.
 */

#define UAPI_FUZZ_ABI 85u

/* Fixed read-only coverage view, mapped below the image window. */
#define UAPI_FUZZ_VIEW_BASE 0x700000ull
#define UAPI_FUZZ_VIEW_SIZE 4096u
#define UAPI_FUZZ_VIEW_MAGIC 0x4549565A4633354Dull /* "M53FZVIE" */
#define UAPI_FUZZ_VIEW_VERSION 1u
#define UAPI_FUZZ_BITMAP_BYTES 2048u
#define UAPI_FUZZ_BITMAP_BITS (UAPI_FUZZ_BITMAP_BYTES * 8u)
#define UAPI_FUZZ_RESULT_RECORDS 64u

struct uapi_fuzz_edge {
    uint64_t from;
    uint64_t to;
    uint64_t sequence;
};

struct uapi_fuzz_view {
    uint64_t magic;
    uint32_t version;
    uint32_t active;
    /* Incremented once for every first-seen global edge. */
    uint64_t generation;
    uint64_t unique_edges;
    uint64_t bitmap_bits;
    /* Bounded ring of the most recent first-seen edges. */
    uint64_t result_head;
    uint32_t result_records;
    uint32_t abi;
    uint64_t reserved[2];
    uint8_t bitmap[UAPI_FUZZ_BITMAP_BYTES];
    struct uapi_fuzz_edge results[UAPI_FUZZ_RESULT_RECORDS];
};

/* Versioned, length-bounded corpus. All fields are little-endian. */
#define UAPI_FUZZ_CORPUS_MAGIC 0x4633354Du /* "M53F" */
#define UAPI_FUZZ_CORPUS_VERSION 1u
#define UAPI_FUZZ_CORPUS_HEADER_SIZE 56u
#define UAPI_FUZZ_CORPUS_ENTRY_SIZE 8u
#define UAPI_FUZZ_CORPUS_MAX_BYTES (256u * 1024u)
#define UAPI_FUZZ_CORPUS_MAX_ENTRIES 256u
#define UAPI_FUZZ_MAX_INPUT 512u
#define UAPI_FUZZ_MAX_SYSCALL_OPS 16u
#define UAPI_FUZZ_SYSCALL_OP_SIZE 56u

#define UAPI_FUZZ_CORPUS_FLAG_TRACE_ALL 0x00000001u
#define UAPI_FUZZ_CORPUS_FLAG_WATCHDOG_PROBE 0x00000002u
#define UAPI_FUZZ_CORPUS_FLAG_SKIP_SEED_REPLAY 0x00000004u

/*
 * A syscall argument with this bit set names a driver-owned scratch buffer
 * instead of the literal value. The driver substitutes a bounded, mapped
 * address; mutations therefore exercise pointer validation without handing
 * the kernel an arbitrary user pointer.
 */
#define UAPI_FUZZ_ARG_POINTER (1ull << 63)
#define UAPI_FUZZ_OP_ARG_POINTER UAPI_FUZZ_ARG_POINTER

enum uapi_fuzz_entry_kind {
    UAPI_FUZZ_ENTRY_SYSCALL = 0,
    UAPI_FUZZ_ENTRY_PATH = 1,
    UAPI_FUZZ_ENTRY_NET = 2,
    UAPI_FUZZ_ENTRY_ELF = 3,
    UAPI_FUZZ_ENTRY_CPIO = 4,
    UAPI_FUZZ_ENTRY_KFS = 5,
    UAPI_FUZZ_ENTRY_BOUNDARY = 6,
    UAPI_FUZZ_ENTRY_HANG = 7,
};

#define UAPI_FUZZ_ENTRY_EXPECT_ACCEPT 0x0001u
#define UAPI_FUZZ_ENTRY_EXPECT_REJECT 0x0002u
/*
 * NET entries carry either a raw Ethernet frame for the kernel-side parser
 * replay or a sockaddr for the ring-3 driver. ELF entries with EXEC_SAFE may
 * be executed by the driver; all other ELF entries stay on the parser path.
 */
#define UAPI_FUZZ_ENTRY_NET_FRAME    0x0010u
#define UAPI_FUZZ_ENTRY_NET_SOCKADDR 0x0020u
#define UAPI_FUZZ_ENTRY_EXEC_SAFE    0x0040u

struct uapi_fuzz_corpus_header {
    uint32_t magic;
    uint16_t version;
    uint16_t header_size;
    uint32_t entry_count;
    uint32_t flags;
    uint64_t seed;
    uint32_t max_inputs;
    uint32_t max_mutations;
    uint32_t max_input_size;
    uint32_t reserved0;
    uint32_t total_size;
    uint32_t checksum;
    uint64_t reserved1;
} __attribute__((packed));

struct uapi_fuzz_corpus_entry {
    uint16_t kind;
    uint16_t flags;
    uint32_t length;
} __attribute__((packed));

struct uapi_fuzz_syscall_op {
    uint16_t nr;
    uint16_t flags;
    uint32_t argc;
    uint64_t args[6];
} __attribute__((packed));

_Static_assert(sizeof(struct uapi_fuzz_corpus_header) ==
                   UAPI_FUZZ_CORPUS_HEADER_SIZE,
               "fuzz corpus header size mismatch");
_Static_assert(sizeof(struct uapi_fuzz_corpus_entry) ==
                   UAPI_FUZZ_CORPUS_ENTRY_SIZE,
               "fuzz corpus entry size mismatch");
_Static_assert(sizeof(struct uapi_fuzz_syscall_op) ==
                   UAPI_FUZZ_SYSCALL_OP_SIZE,
               "fuzz syscall op size mismatch");
_Static_assert(sizeof(struct uapi_fuzz_view) <= UAPI_FUZZ_VIEW_SIZE,
               "fuzz coverage view does not fit one page");

#endif /* UAPI_FUZZ_H */
