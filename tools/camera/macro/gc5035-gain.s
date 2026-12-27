// GC5035 gain and exposure functions for QcDeviceMFT7280.dll (d7723e5d), in the place of the unused built-in library "ov2740".
// Same results as com.samsung.sensor.gc5035_macro.so, except that the input structure is not modified.
// calc (VA 0x18061ae50, at most 0xe0 bytes): x0 = result, x1 = { float gain; u32 lines; }
// fill (VA 0x18061af30, at most 0x270 bytes): x0 = register array, x1 = { ptr, +8 gain code, +12 digital, +16 lines, +20 frame length }
        .text
calc:   cbz     x0, 9f
        cbz     x1, 9f
        ldr     s0, [x1]
        ldr     w8, [x1, #4]
        fmov    s1, #1.0
        mov     w9, #4
        cmp     w8, #4
        b.lo    1f
        and     w9, w8, #0xfffffffc     // lines: multiple of 4, the rest goes into the gain
        ucvtf   s2, w8
        ucvtf   s3, w9
        fmul    s0, s0, s2
        fdiv    s0, s0, s3
1:      fmaxnm  s0, s0, s1
        adr     x10, table
        mov     w11, #16
2:      ldr     s2, [x10, w11, uxtw #2]
        fcmp    s0, s2
        b.ge    3f
        subs    w11, w11, #1
        b.ne    2b
        fmov    s2, s1
3:      add     w12, w11, #4            // codes 0..3, 8..20
        cmp     w11, #4
        csel    w12, w11, w12, lo
        fdiv    s3, s0, s2
        ldr     s4, [x10, #68]          // 9.984375
        fminnm  s3, s3, s4
        fcvtzu  w13, s3, #6
        lsl     w13, w13, #2            // digital gain, 256 = 1.0, step 4
        ucvtf   s4, w13, #8
        fmul    s5, s2, s4
        fdiv    s5, s0, s5
        fmaxnm  s5, s5, s1
        str     s2, [x0]
        str     w12, [x0, #4]
        str     s4, [x0, #8]
        str     w13, [x0, #12]
        str     s5, [x0, #48]
        str     w9, [x0, #60]
        mov     w0, #1
        ret
9:      mov     w0, #0
        ret
        .org    0xe0                    // error if calc is longer
        .macro  reg k, addr
        mov     w9, #\addr
        str     w9, [x0, #(40*\k+8)]
        stp     w10, w10, [x0, #(40*\k+12)]     // 8-bit address, 8-bit data
        str     wzr, [x0, #(40*\k+24)]
        str     w8, [x0, #(40*\k+32)]
        .endm
fill:   cbz     x0, 9f
        cbz     x1, 9f
        mov     w10, #1
        ldr     w11, [x1, #20]
        ubfx    w8, w11, #8, #6
        reg     0, 0x41
        and     w8, w11, #0xfc
        reg     1, 0x42
        ldr     w11, [x1, #16]
        ubfx    w8, w11, #8, #6
        reg     2, 0x03
        and     w8, w11, #0xfc
        reg     3, 0x04
        ldr     w8, [x1, #8]
        reg     4, 0xb6
        ldr     w11, [x1, #12]
        ubfx    w8, w11, #8, #4
        reg     5, 0xb1
        and     w8, w11, #0xfc
        reg     6, 0xb2
        mov     w8, #7
        str     w8, [x0]
        mov     w0, #1
        ret
9:      mov     w0, #0
        ret
        .p2align 2
table:  .float  1.0, 1.18, 1.4, 1.66, 1.96, 2.34, 2.8, 3.3, 3.9, 4.7, 5.6, 6.68, 7.8, 9.2, 11.0, 12.96, 15.6, 9.984375
end:
        .org    0x350                   // error if longer than the old functions
