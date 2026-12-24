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

    .text : ALIGN(0x1000)
    {
        KEEP(*(.text.entry))
        /* The supervisor entry has grown beyond the former 0x800 offset.
         * Keep the dedicated guard probe in a bounded region after it.
         */
        . = 0x880;
        KEEP(*(.text.guard_probe))
        __hios_guard_probe_end = .;
        *(.text .text.*)
    } :text

    ASSERT(__hios_guard_probe_end <= 0x00600900,
           "guard-page probe exceeds its reserved 0x600880-0x600900 window")
    ASSERT(SIZEOF(.text) <= 0x8000,
           "child executable text exceeds the eight-page RX mapping budget")

    . = ALIGN(0x1000);
    .rodata :
    {
        *(.rodata .rodata.*)
    } :rodata

    . = ALIGN(0x1000);
    .data :
    {
        *(.data .data.*)
    } :data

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
