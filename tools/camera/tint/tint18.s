// QcDeviceMFT7280.dll v18, placed right after qscload.s (0x180619c20): the tint correction (Tintless) works for the 32/64 MP photo.
// The photo stage gives it the frame size 9248x6936, but the colour statistics come from the 4624x3468 viewfinder, so its grid check returns -7.
// Called instead of TintlessAlgorithmWrapper::Process at 0x1806fbba0: x0 wrapper, x1 settings (0x70 bytes), x2 statistics, x3 table in, x4 table out.
// The algorithm gets a copy with all pixel sizes halved. The caller's settings, and so the ISP registers, stay as they are.
    .text
    .global tint
tint:   cbz   x1, 9f
        ldr   w8, [x1, #0x1c]           // frame width
        mov   w9, #8192
        cmp   w8, w9
        b.lo  9f
        ldr   w9, [x1, #0x24]           // zone width
        ldr   w10, [x1, #0x2c]          // zones in a row
        umull x9, w9, w10
        add   x8, x8, x8, lsl #1
        cmp   x8, x9, lsl #2            // zones cover more than 3/4 of the width: they are in full pixels already
        b.lo  9f
        pacibsp
        stp   x29, x30, [sp, #-0x80]!
        mov   x29, sp
        ldp   q16, q17, [x1]
        ldp   q18, q19, [x1, #0x20]
        ldp   q20, q21, [x1, #0x40]
        ldr   q22, [x1, #0x60]
        stp   q16, q17, [sp, #0x10]
        stp   q18, q19, [sp, #0x30]
        stp   q20, q21, [sp, #0x50]
        str   q22, [sp, #0x70]
        add   x1, sp, #0x10
        .irp  o, 0x08, 0x14, 0x1c       // table cell w/h, table offsets, frame w/h
        ldr   w8, [x1, #\o]
        ldr   w9, [x1, #\o + 4]
        lsr   w8, w8, #1
        lsr   w9, w9, #1
        str   w8, [x1, #\o]
        str   w9, [x1, #\o + 4]
        .endr
        bl    process
        ldp   x29, x30, [sp], #0x80
        autibsp
        ret
9:      b     process
