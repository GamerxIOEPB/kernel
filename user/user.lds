OUTPUT_FORMAT(elf64-x86-64)
ENTRY(_start)

PHDRS {
    text PT_LOAD FLAGS(5); /* R-X */
    data PT_LOAD FLAGS(6); /* RW-, NX is supplied by the kernel mapping */
}

SECTIONS {
    . = 0x400000;

    .text : ALIGN(0x1000) {
        *(.text.start)
        *(.text .text.*)
    } :text

    .rodata : ALIGN(0x1000) {
        *(.rodata .rodata.*)
    } :text

    . = ALIGN(0x1000);

    .data : {
        *(.data .data.*)
    } :data

    .bss : {
        *(.bss .bss.*)
        *(COMMON)
    } :data

    /*
     * M24 userland stack guard. Keep this in sync with
     * UAPI_USER_STACK_GUARD_ADDRESS in uapi/syscall.h; the kernel seeds this
     * read-only page with a per-process canary before entering ring 3.
     */
    __stack_chk_guard = 0x600000;
    ASSERT(__stack_chk_guard == 0x600000,
           "user stack guard must match UAPI_USER_STACK_GUARD_ADDRESS")

    /DISCARD/ : {
        *(.eh_frame*)
        *(.comment)
        *(.note*)
    }
}
