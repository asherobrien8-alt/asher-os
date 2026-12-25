INCLUDE syms.ld
BASE = 0x864900;
SECTIONS
{
    . = BASE;
    .ext : { *(.entry) *(.text*) *(.rodata*) *(.data*) . = ALIGN(4); }
    filesize = . - BASE;
    .bss : { *(.bss*) *(COMMON) . = ALIGN(4); }
    memsize = . - BASE;
    ASSERT(. <= END, "add-on too big")
    /DISCARD/ : { *(.ARM.*) *(.comment) *(.note*) }
}
ENTRY(ext_main)
