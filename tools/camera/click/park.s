// qccamrearsensor7280.sys 1.0.3.0 (main camera S5KGW3, lens motor FP5529): no more click of the lens. Placed at 0x140012510 (end of .text).
// The Linux port had the same click: power cut with the lens out. Cure there: slow travel and fp5529_park(), 12 codes every 3 ms.
    .text
    .global skipinit, track, park
    .equ POS, 0xb40                 // 0x140032b40: last lens position, unused tail of .data
// 0x140007848, instead of bl SubmitI2CCmd for a motor init packet that arrives while the camera is powered. x19 = driver context.
// The Camera app builds its pipeline twice on every start. The second init switched the coil off with the lens out: it fell and was pulled back.
skipinit:
        ldr   w8, [x19, #196]       // motor already initialised since power on
        cmp   w8, #1
        b.ne  submit
        mov   w0, #0
        ret
// 0x1400080f8, instead of bl WriteReg(w0 = register, w1 = value): remembers the lens position (register 3, or bytes 3 and 4)
track:  adrp  x8, addrtype
        ldrb  w8, [x8, :lo12:addrtype]
        cmp   w8, #1                // 8-bit registers = the motor; the sensor has 16-bit ones
        b.ne  2f
        adrp  x9, posvar
        mov   w10, w1
        cmp   w0, #3
        b.eq  1f
        cmp   w0, #4
        b.ne  2f
        ldr   w10, [x9, #POS]
        add   w10, w1, w10, lsl #8
1:      str   w10, [x9, #POS]
2:      b     writereg
// 0x1400059a0 in PowerOff, instead of ldr x8, [x19, #824]: power and bus are still on, the mutex is held
park:   pacibsp
        stp   x29, x30, [sp, #-64]!
        stp   x20, x21, [sp, #16]
        mov   x29, sp
        ldr   w8, [x19, #196]
        cmp   w8, #1
        b.ne  2f
        adrp  x20, posvar
        ldr   w21, [x20, #POS]
        and   w21, w21, #0x3ff
1:      cbz   w21, 2f
        subs  w21, w21, #12
        csel  w21, w21, wzr, hi
        mov   x8, #1                // one register write, 16-bit value, 8-bit register
        movk  x8, #3, lsl #16
        movk  x8, #0x102, lsl #32
        mov   w9, #3
        str   x8, [sp, #48]
        stp   w9, w21, [sp, #56]
        add   x8, sp, #48
        mov   x9, #16
        stp   x8, x9, [sp, #32]
        add   x0, x19, #0x40
        add   x1, sp, #32
        bl    submit
        adrp  x8, stall
        ldr   x8, [x8]
        mov   w0, #3000
        blr   x8
        b     1b
2:      ldr   x8, [x19, #824]
        ldp   x20, x21, [sp, #16]
        ldp   x29, x30, [sp], #64
        autibsp
        ret
