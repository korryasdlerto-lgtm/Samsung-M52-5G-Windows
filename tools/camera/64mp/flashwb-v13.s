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

// v13. Hook in CAECXMtrTableGen::RunTableGenFlashSnapshot at 0x180206cb0 (replaces ldp s14, s13, [sp, #0x10]).
// s13 = expected light of the main flash compared with the preflash. The metering favours the brightest spots, the picture came out 1.7 times too dark: expect less light.
    .global flashlux
flashlux:
    ldp   s14, s13, [sp, #0x10]
    ldr   s16, k_flux
    fmul  s13, s13, s16
    ret
    .align 2
k_red:  .float 0.97
k_blue: .float 0.85
k_flux: .float 0.60
