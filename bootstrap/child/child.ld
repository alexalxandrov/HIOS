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

    /* One contiguous RX PT_LOAD may occupy up to thirteen 4 KiB pages. */
    . = 0x00601000;
    .text.more :
    {
        *(.text .text.*)
    } :text
    ASSERT(SIZEOF(.text.more) <= 0xc000,
           "child routine text exceeds the remaining twelve RX pages")

    /* RX is page-rounded through 0x0060cfff; keep RO/RW on separate pages. */
    . = 0x0060d000;
    .rodata :
    {
        /* Keep the RO canary even in fault-injection links using --gc-sections. */
        KEEP(*(.rodata .rodata.*))
    } :rodata
    ASSERT(SIZEOF(.rodata) > 0,
           "child read-only verification data must remain mapped")
    ASSERT(SIZEOF(.rodata) <= 0x1000,
           "child read-only data exceeds its single R/NX page")

    . = 0x0060e000;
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
