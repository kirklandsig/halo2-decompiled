// port/macos/memory.s: the image's memcpy, memmove, memset and memcmp. Both addresses and the size are the game's, of 4 bytes;
// each result is the first address as it came. Bytes one at a time: correct first, quicker later.
    .text
    .p2align 2

    .globl memcpy
    .globl memmove
    .type memcpy, %function
    .type memmove, %function
memcpy:
memmove:
    mov     w2, w2
    orr     x3, x0, #0x10000000000
    orr     x4, x1, #0x10000000000
    cbz     x2, 3f
    cmp     w0, w1
    b.hi    2f
1:  ldrb    w5, [x4], #1
    strb    w5, [x3], #1
    subs    x2, x2, #1
    b.ne    1b
    ret
2:  subs    x2, x2, #1
    ldrb    w5, [x4, x2]
    strb    w5, [x3, x2]
    b.ne    2b
3:  ret

    .globl memset
    .type memset, %function
memset:
    mov     w2, w2
    orr     x3, x0, #0x10000000000
    cbz     x2, 2f
1:  strb    w1, [x3], #1
    subs    x2, x2, #1
    b.ne    1b
2:  ret

    .globl memcmp
    .type memcmp, %function
memcmp:
    mov     w2, w2
    orr     x3, x0, #0x10000000000
    orr     x4, x1, #0x10000000000
    mov     w0, #0
    cbz     x2, 2f
1:  ldrb    w5, [x3], #1
    ldrb    w6, [x4], #1
    subs    w0, w5, w6
    b.ne    2f
    subs    x2, x2, #1
    b.ne    1b
2:  ret

// The game never runs exit-time functions (it ends by rebooting), so registering one only has to succeed.
    .globl on_exit
    .globl atexit
    .type on_exit, %function
    .type atexit, %function
on_exit:
atexit:
    mov     w0, #0
    ret
