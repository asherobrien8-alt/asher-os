    .section .text
    .arm
    .global stub_homedraw
stub_homedraw:                   @ the home screen, about to draw (sl = picked item)
    mov     r0, sl
    bl      x_home_draw
    cmp     r0, #0
    ldrne   pc, =0xd99c          @ drawn: go on after draw_list()
    ldr     r3, =asher_layout
    ldr     r3, [r3]
    ldr     pc, =t_homedraw
    .ltorg

#ifdef TAYLOR
    .global stub_np
stub_np:                         @ Now Playing, about to draw: was "bl aui_style"
    mov     r0, sp
    mov     r1, r4               @ when it's due (0 = right now)
    push    {r4, lr}
    bl      kit_np_
    cmp     r0, #0
    pop     {r4, lr}
    ldreq   pc, =aui_style       @ another theme: as it was
    ldr     pc, =0x21eec         @ drawn: r0 = ticks until the next time
    .ltorg
#endif
