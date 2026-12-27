// QcDeviceMFT7280.dll v16, placed right after front32.s (0x180619a20)
    .text
    .global ife32, eepraw
// 0x1805b5978 and 0x1805b5c1c, instead of the call to Node::GetSensorModeRes0Data(this, this + 0xeba8). x19 = IFENode.
// The full size for the lens shading table of the viewfinder and of video is the size of sensor mode 0 (3264x2448 on the front IMX616).
// In the 6528x4896 mode that is smaller than the frame, so the table was stretched wrong and light and dark squares appeared.
// Now this one mode is its own full size. 9248 of the main camera and all smaller modes keep what they had.
ife32:  pacibsp
        stp   x29, x30, [sp, #-16]!
        mov   x29, sp
        bl    res0
        mov   w9, #0xeba0
        add   x10, x19, x9
        ldp   x8, x9, [x10]         // current mode, mode 0
        cbz   x8, 1f
        cbz   x9, 1f
        ldr   w11, [x8, #0x80]      // width
        mov   w12, #5000
        cmp   w11, w12
        b.lo  1f
        cmp   w11, #2, lsl #12
        b.hs  1f
        ldr   w12, [x9, #0x80]
        cmp   w12, w11
        b.hs  1f
        str   x8, [x10, #8]
1:      ldp   x29, x30, [sp], #16
        autibsp
        ret
        .balign 4
// 0x180568f64 (jump), instead of mov x0, x20: x20 = EEPROMData after a good read. The memory at 0xA2 holds the sensor's own QSC table,
// not Qualcomm's focus/white/shading records: keep the raw bytes, do not parse them (same state as after a failed read).
eepraw: ldr   x8, [x20, #0x10]
        ldrh  w8, [x8, #0x20]       // slave address of the module description
        cmp   w8, #0xa2
        b.eq  eep_end
        mov   x0, x20
        b     eep_next
