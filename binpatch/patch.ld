/* the patch goes where Rockbox's debug menu was (never reachable in Asher OS) */
INCLUDE syms_video.ld
SECTIONS
{
    . = 0x3360;
    .patch : {
        *(.text*) *(.rodata*) *(.data*) *(.bss*) *(COMMON)
    }
    ASSERT(. <= 0x5d44, "patch too big")
}
