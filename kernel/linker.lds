/* Freestanding x86-64 kernel linker script for the Limine boot protocol. */

OUTPUT_FORMAT(elf64-x86-64)
ENTRY(_start)

PHDRS
{
    limine_requests PT_LOAD FLAGS(0x06); /* Read, write: Limine stores responses here. */
    text            PT_LOAD FLAGS(0x05); /* Read, execute. */
    rodata          PT_LOAD FLAGS(0x04); /* Read only. */
    data            PT_LOAD FLAGS(0x06); /* Read, write. */
}

SECTIONS
{
    /*
     * The Limine protocol requires the executable to be in the topmost 2 GiB.
     * 0xffffffff80000000 is the conventional base of that region.
     */
    . = 0xffffffff80000000;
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
    .data : {
        *(.data .data.*)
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
     * Runtime address-to-symbol table. The first-pass link reserves the full
     * region before __kernel_end; tools/gen-symbols.py then fills it from the
     * first-pass nm output, so no code or data address moves on the second
     * link. The fixed size is a build-time contract.
     */
    . = ALIGN(16);
    .ksymtab : {
        __ksymtab_start = .;
        KEEP(*(.ksymtab))
        . = __ksymtab_start + 0x10000;
        __ksymtab_end = .;
    } :data

    . = ALIGN(16);
    __kernel_end = .;

    /DISCARD/ : {
        *(.eh_frame*)
        *(.note .note.*)
        *(.got .got.*)
    }
}
