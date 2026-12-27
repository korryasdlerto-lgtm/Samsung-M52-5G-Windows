// Hook in CAWBIOUtil::PublishFrameControlToMainMetadata at 0x180537020 (replaces ldr w8, [x8]).
// x8 = &flash state, x19 = CAWBIOUtil, x20 = frame control being published {float R, G, B; int CCT}.
// First frame of state 4 (preflash, AWB finished with the LED light): remember it. Main flash (7, or the frame counter +0x2458): use it as main flash gains (+0x10b8).
// Leaf, uses x8-x11, x16, s16-s18 only. SLOT = zero bytes at the end of the last .data page.
    .text
    .global flashwb
flashwb:
    ldr   w8, [x8]
    adrp  x16, SLOT
    add   x16, x16, :lo12:SLOT
    cmp   w8, #1
    b.ne  1f
    str   wzr, [x16]            // a new preflash: forget the old colour
    ret
1:  cmp   w8, #4
    b.ne  2f
    ldr   w9, [x16]
    cbnz  w9, 9f
    ldr   w9, [x20]
    cbz   w9, 9f
    ldp   x10, x11, [x20]
    stp   x10, x11, [x16, #16]
    ldp   s16, s17, [x20]       // v13: trim for the single LED of the M52 (paper was still violet)
    ldr   s18, k_red
    fmul  s16, s16, s18
    str   s16, [x16, #16]
    ldr   s17, [x20, #8]
    ldr   s18, k_blue
    fmul  s17, s17, s18
    str   s17, [x16, #24]
    mov   w9, #1
    str   w9, [x16]
    ret
2:  cmp   w8, #7
    b.eq  3f
    ldr   w9, [x19, #0x2458]
    cbz   w9, 9f
3:  ldr   w9, [x16]
    cbz   w9, 9f
    ldp   x10, x11, [x16, #16]
    str   x10, [x19, #0x10b8]
    str   x11, [x19, #0x10c0]
9:  ret

// v14. Hook in CAECXControl::QueryControlSnapshotExposure at 0x1801bfc4c (replaces mov w1, #0x5c), right after ControlSnapshotMetering.
// sp+0x3f0: finished exposures {short, long, safe}, u64, ns x gain. x24 = request, [x24] = 1 for a flash snapshot.
// Near objects (small exposure) came out 1.7 times too dark: x1.7 up to 40M, fading to x1.0 at 200M. The limits of the sensor are applied later.
// (The v13 hook at 0x180206cb0 had no effect on the exposure and is gone.) Keeps w0; uses x1, x9-x11, s5, s16-s20.
    .global flashexp
flashexp:
    ldr   w9, [x24]
    cmp   w9, #1
    b.ne  2f
    add   x10, sp, #0x3f0
    mov   w11, #3
    ldr   s18, k_top
    ldr   s19, k_span
    ldr   s20, k_gain
1:  ldr   x9, [x10]
    ucvtf s16, x9
    fsub  s17, s18, s16
    fdiv  s17, s17, s19
    movi  d5, #0
    fmaxnm s17, s17, s5
    fmov  s5, #1.0
    fminnm s17, s17, s5
    fmadd s17, s17, s20, s5
    fmul  s16, s16, s17
    fcvtzu x9, s16
    str   x9, [x10], #8
    subs  w11, w11, #1
    b.ne  1b
2:  mov   w1, #0x5c
    ret
    .align 2
k_red:  .float 0.97
k_blue: .float 0.85
k_top:  .float 200000000
k_span: .float 160000000
k_gain: .float 0.70
