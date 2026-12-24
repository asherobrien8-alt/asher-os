INCLUDE syms.ld
BASE = 0x864900;
SECTIONS
{
    . = BASE;
    .ext : { *(.entry) *(.text*) *(.rodata*) *(.data*) . = ALIGN(4); }
    filesize = . - BASE;
    .bss : { *(.bss*) *(COMMON) . = ALIGN(4); }
    memsize = . - BASE;
    ASSERT(. <= 0x8e48d0, "add-on too big")
    /DISCARD/ : { *(.ARM.*) *(.comment) *(.note*) }
}
ENTRY(ext_main)
