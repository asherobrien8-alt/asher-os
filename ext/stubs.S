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
