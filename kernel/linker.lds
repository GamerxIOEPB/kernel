/* Freestanding x86-64 kernel linker script for the Limine boot protocol. */

OUTPUT_FORMAT(elf64-x86-64)
ENTRY(_start)

PHDRS
{
    limine_requests PT_LOAD FLAGS(0x06); /* Read, write: Limine stores responses here. */
    text            PT_LOAD FLAGS(0x05); /* Read, execute. */
    rodata          PT_LOAD FLAGS(0x04); /* Read only. */
    data            PT_LOAD FLAGS(0x06); /* Read, write. */
    dynamic         PT_DYNAMIC FLAGS(0x06);
}

SECTIONS
{
    /*
     * Link at address 0 so every absolute reference can be expressed as a
     * relative relocation. Limine applies the PT_DYNAMIC/.rela.dyn entries and
     * loads the image at a page-aligned base in the topmost 2 GiB, as the
     * Limine protocol requires.
     */
    . = 0;
    __kernel_start = .;

    .limine_requests : {
        __limine_requests_start = .;
        KEEP(*(.limine_requests_start))
        KEEP(*(.limine_requests))
        KEEP(*(.limine_requests_end))
        __limine_requests_end = .;
    } :limine_requests

    . = ALIGN(CONSTANT(MAXPAGESIZE));

    __text_start = .;
    .text : {
        /*
         * Entry assembly runs while the process (user) page tables are active
         * and must therefore live in one contiguous, page-aligned window that
         * KPTI maps into every user address space. Keeping it first also makes
         * __entry_text_start equal to __text_start.
         */
        __entry_text_start = .;
        KEEP(*(.entry.text .entry.text.*))
        /* End on a page boundary so no ordinary kernel text shares a
         * supervisor page that KPTI exposes in every process root. */
        . = ALIGN(CONSTANT(MAXPAGESIZE));
        __entry_text_end = .;
        *(.text .text.*)
    } :text
    __text_end = .;

    . = ALIGN(CONSTANT(MAXPAGESIZE));

    __rodata_start = .;
    .rodata : {
        *(.rodata .rodata.*)
    } :rodata

    /* The build may or may not add a build-id; keep it in the read-only segment. */
    .note.gnu.build-id : {
        *(.note.gnu.build-id)
    } :rodata
    __rodata_end = .;

    . = ALIGN(CONSTANT(MAXPAGESIZE));

    __data_start = .;
    .dynamic : {
        *(.dynamic)
    } :data :dynamic

    .data : {
        *(.data .data.*)
        *(.got .got.*)
    } :data
    __data_end = .;

    /*
     * .bss must be the final mapped allocation. It contains the kernel stack
     * and all zero-initialized state. NOBITS keeps the on-disk image small.
     */
    __bss_start = .;
    .bss : {
        *(.bss .bss.*)
        *(COMMON)
    } :data
    __bss_end = .;

    /*
     * Runtime C-function table for entry instrumentation. The first-pass link
     * reserves the full region; tools/gen-functions.py fills it from the
     * first-pass nm output, so no address moves on the second link. The fixed
     * size is a build-time contract with INSTRUMENTATION_MAX_FUNCTIONS.
     */
    . = ALIGN(16);
    .kfncov : {
        __kfncov_start = .;
        KEEP(*(.kfncov))
        . = __kfncov_start + 0x12000;
        __kfncov_end = .;
    } :data

    /*
     * Runtime address-to-symbol table. The first-pass link reserves the full
     * region before __kernel_end; tools/gen-symbols.py then fills it from the
     * first-pass nm output, so no code or data address moves on the second
     * link. The fixed size is a build-time contract.
     */
    . = ALIGN(16);
    .ksymtab : {
        __ksymtab_start = .;
        KEEP(*(.ksymtab))
        . = __ksymtab_start + 0x70000;
        __ksymtab_end = .;
    } :data

    . = ALIGN(16);
    __kernel_end = .;

    /DISCARD/ : {
        *(.eh_frame*)
        *(.note .note.*)
    }
}
