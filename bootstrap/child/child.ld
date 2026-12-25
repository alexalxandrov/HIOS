OUTPUT_FORMAT(elf64-x86-64)
OUTPUT_ARCH(i386:x86-64)
ENTRY(hios_child_entry)

PHDRS
{
    text PT_LOAD FLAGS(5);
    text_more PT_LOAD FLAGS(5);
    rodata PT_LOAD FLAGS(4);
    data PT_LOAD FLAGS(6);
    stack PT_GNU_STACK FLAGS(6);
}

SECTIONS
{
    . = 0x00600000;

    /* Keep the externally entered function and the guard probe in page 0. */
    .text : ALIGN(0x1000)
    {
        KEEP(*(.text.entry))
        . = 0x880;
        KEEP(*(.text.guard_probe))
        __hios_guard_probe_end = .;
    } :text

    ASSERT(__hios_guard_probe_end <= 0x00600900,
           "guard-page probe exceeds its reserved 0x600880-0x600900 window")
    ASSERT(SIZEOF(.text) <= 0x1000,
           "child entry/guard text exceeds its first mapped RX page")

    /* All remaining child routines occupy a second, separate RX page. */
    . = 0x00601000;
    .text.more :
    {
        *(.text .text.*)
    } :text_more
    ASSERT(SIZEOF(.text.more) <= 0x1000,
           "child routine text exceeds its second mapped RX page")

    . = 0x00602000;
    .rodata :
    {
        /* Keep the RO canary even in fault-injection links using --gc-sections. */
        KEEP(*(.rodata .rodata.*))
    } :rodata
    ASSERT(SIZEOF(.rodata) > 0,
           "child read-only verification data must remain mapped")

    . = ALIGN(0x1000);
    .data :
    {
        /* Retain the private-state canary used by the child isolation probe. */
        KEEP(*(.data .data.*))
    } :data
    ASSERT(SIZEOF(.data) > 0,
           "child writable verification data must remain mapped")

    .bss :
    {
        *(.bss .bss.*)
        *(COMMON)
    } :data

    /DISCARD/ :
    {
        *(.comment)
        *(.note*)
        *(.eh_frame*)
        *(.gcc_except_table*)
        *(.tdata*)
        *(.tbss*)
        *(.dynamic)
        *(.interp)
        *(.got*)
        *(.plt*)
        *(.rela*)
        *(.rel*)
    }
}
