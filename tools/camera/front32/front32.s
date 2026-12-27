// QcDeviceMFT7280.dll v15: the three size rules of the 64 MP mode (mft64-v8.s) also for the 6528x4896 frame of the front IMX616.
// No other sensor mode is wider than 4624, so "5000 and more" means 6528 or 9248. 9248 gets exactly what it had.
    .text
    .global cnt32, full32, fmt32
cnt32:  bti   c                     // 0x18014d518, instead of mov x19, #16: number of raw buffers
        ldr   w8, [x23, #0x2a8]     // width
        mov   w9, #5000
        mov   x19, #16
        cmp   w8, w9
        b.lo  1f
        mov   x19, #8               // 6528: 8 x 40 MB
        cmp   w8, #2, lsl #12
        b.lo  1f
        mov   x19, #6               // 9248: 6 x 80 MB
1:      ret
        .balign 4
full32: bti   c                     // 0x1804d18a0, instead of ldr w15, [x19, #0x900]: full size for the lens shading table
        ldp   w9, w10, [x19, #0x9c]
        mov   w15, #5000
        cmp   w9, w15
        ldr   w15, [x19, #0x900]
        b.lo  1f
        str   w9, [x19, #0x900]
        str   w10, [x19, #0x904]
        mov   w15, w9
1:      ret
        .balign 4
fmt32:  mov   w8, #5000             // 0x180149700 (jump), instead of mov w8, #12: output format of the develop step, w12 = width
        cmp   w12, w8
        mov   w8, #12               // UBWC TP10
        b.lo  1f
        mov   w8, #22               // P010, not compressed; the ICP firmware took it for 9248
1:      b     ret_fmt
