@ hooks patched into Rockbox's default_event_handler_ex (misc.c)
    .section .text
    .arm
    .global stub_plugged
stub_plugged:                    @ replaces "ldr r6, =global_settings"
    push    {r4, lr}
    mov     r0, #1
    bl      asher_hp_change
    ldr     r6, =global_settings
    pop     {r4, lr}
    bx      lr
    .global stub_unplugged
stub_unplugged:                  @ replaces "ldr r3, =global_settings"
    push    {r4, lr}
    mov     r0, #0
    bl      asher_hp_change
    ldr     r3, =global_settings
    pop     {r4, lr}
    bx      lr
    .global stub_home
stub_home:                       @ replaces "bl asher_home" (root_menu.c)
    push    {r0, r1, r2, lr}
    bl      asher_home_opening
    pop     {r0, r1, r2, lr}
    b       asher_home
    .global stub_ext
stub_ext:                        @ replaces "bl asher_mem_lend" (asher_theme_apply_saved)
    push    {r4, lr}
    bl      asher_ext_load
    pop     {r4, lr}
    b       asher_mem_lend
    .ltorg
