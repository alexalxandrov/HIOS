OUTPUT_FORMAT(elf64-x86-64)
OUTPUT_ARCH(i386:x86-64)
ENTRY(hios_child_entry)

PHDRS
{
    text PT_LOAD FLAGS(5);
    rodata PT_LOAD FLAGS(4);
    data PT_LOAD FLAGS(6);
    stack PT_GNU_STACK FLAGS(6);
}

SECTIONS
{
    . = 0x00600000;

    /* Keep the externally entered function and guard probe at fixed
     * offsets in page 0. Reserve 0x600900 as the first byte available to
     * ordinary child routines; the probe must end before that boundary.
     */
    .text : ALIGN(0x1000)
    {
        KEEP(*(.text.entry))
        . = 0x880;
        KEEP(*(.text.guard_probe))
        __hios_guard_probe_end = .;
    } :text

    ASSERT(__hios_guard_probe_end <= 0x00600900,
           "guard-page probe exceeds its reserved 0x600880-0x600900 window")
    ASSERT(SIZEOF(.text) <= 0x900,
           "child entry/guard text exceeds its reserved first-page window")

    /* Pack ordinary routines after the guard probe in the unused tail of
     * page 0, then continue contiguously through the remaining RX pages.
     * This reclaims 0x700 bytes without changing the 27-page mapping window.
     */
    . = 0x00600900;
    .text.more :
    {
        *(.text .text.*)
    } :text
    ASSERT(SIZEOF(.text.more) <= 0x1a700,
           "child routine text exceeds the fixed twenty-seven RX pages")

    /* RO/RW follow the expanded RX window on distinct pages. */
    . = 0x0061b000;
    .rodata :
    {
        /* Keep the RO canary even in fault-injection links using --gc-sections. */
        KEEP(*(.rodata .rodata.*))
    } :rodata
    ASSERT(SIZEOF(.rodata) > 0,
           "child read-only verification data must remain mapped")
    ASSERT(SIZEOF(.rodata) <= 0x1000,
           "child read-only data exceeds its single R/NX page")

    . = 0x0061c000;
    .data :
    {
        /* Retain the private-state canary used by the child isolation probe. */
        KEEP(*(.data .data.*))
    } :data
    ASSERT(SIZEOF(.data) > 0,
           "child writable verification data must remain mapped")
    ASSERT(SIZEOF(.data) + SIZEOF(.bss) <= 0x1000,
           "child writable data exceeds its single RW/NX page")

    .bss :
    {
        *(.bss .bss.*)
        *(COMMON)
    } :data

    /* seL4's IPC-buffer accessor uses one x86-64 local-exec TLS pointer.
     * Place it at the end of the child RW/NX data page; FS_BASE points just
     * past the TLS block, so the pointer is addressed at FS_BASE-8. */
    . = 0x0061cff8;
    .tbss (NOLOAD) :
    {
        *(.tbss .tbss.*)
    } :data
    ASSERT(SIZEOF(.tbss) == 8,
           "child TLS must contain exactly the seL4 IPC-buffer pointer")
    ASSERT(SIZEOF(.data) + SIZEOF(.bss) <= 0xff8,
           "child RW/NX data collides with the TLS pointer")

    /DISCARD/ :
    {
        *(.comment)
        *(.note*)
        *(.eh_frame*)
        *(.gcc_except_table*)
        *(.dynamic)
        *(.interp)
        *(.got*)
        *(.plt*)
        *(.rela*)
        *(.rel*)
    }
}
