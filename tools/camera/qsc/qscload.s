// QcDeviceMFT7280.dll v17, placed right after qsc16.s (0x180619a90): the QSC table of the front IMX616 goes into the sensor before the stream starts.
// Linux writes the same 1560 bytes to registers 0xC500.. after the registers of the 6528x4896 mode. Here they are added to that mode's command list.
// The library reads the table from the memory chip of the front module at every start (kit camera-front32-20261226); no table is stored in this kit.
    .text
    .global keep, sizeq, writeq
    .equ N, 780                     // 1560 bytes = 780 two-byte writes
    .equ BYTES, 1560
    .equ LASTREG, 0x4035            // last register of the 6528x4896 mode (value 0xCC); no other list of our sensor files has this pair
    .equ LASTVAL, 0xcc
// x = register entry of the library: +0xc register, +0x18 -> value, +0x20 register size, +0x24 value size, +0x34 delay. Leaves to \no if it is not the trigger
    .macro trigger x, no
        ldr   w8, [\x, #0xc]
        mov   w9, #LASTREG
        cmp   w8, w9
        b.ne  \no
        ldp   w8, w9, [\x, #0x20]
        cmp   w8, #2
        ccmp  w9, #1, #0, eq
        b.ne  \no
        ldr   w8, [\x, #0x34]
        cbnz  w8, \no
        ldr   x8, [\x, #0x18]
        cbz   x8, \no
        ldr   w8, [x8]
        cmp   w8, #LASTVAL
        b.ne  \no
    .endm
// from eepraw (qsc16.s), instead of the jump to the end of EEPROMData: x20 = EEPROMData, +0x378 -> bytes read, +0x380 = how many
keep:   ldr   w8, [x20, #0x380]
        ldr   x9, [x20, #0x378]
        cmp   w8, #BYTES
        b.ne  9f
        cbz   x9, 9f
        ldrb  w10, [x9]             // a table of equal bytes is no table (empty or unreadable chip)
        mov   x11, #1
1:      ldrb  w12, [x9, x11]
        cmp   w12, w10
        b.ne  2f
        add   x11, x11, #1
        cmp   x11, #BYTES
        b.lo  1b
        b     9f
2:      adrp  x10, qdata
        add   x10, x10, :lo12:qdata
        add   x12, x10, #16
        mov   x11, #0
3:      ldr   x13, [x9, x11]
        str   x13, [x12, x11]
        add   x11, x11, #8
        cmp   x11, #BYTES
        b.lo  3b
        mov   w8, #1
        stlr  w8, [x10]
9:      b     eep_end
// 0x1805732a0 in GetRegisterSettingsCmdSize, x11 = entry, w20 = bytes so far, w25 = kind of the last command (5 = the next one needs a header)
// The room is the same with and without a table: the size is asked for earlier than the list is written.
sizeq:  trigger x11, 9f
        mov   w8, #(8 + 8 * N)
        add   w20, w20, w8
        mov   w25, #5
9:      b     size_next
// 0x1805735d0 in CreateRegisterSettingsCmd, instead of ldr w8, [x19, #0x34]. x19 = entry, x23 = buffer, w20 = offset, w27 = kind of the last command
// With a table: header + 780 writes of two bytes. Without: the last register of the mode 780 times more, which changes nothing.
writeq: trigger x19, 9f
        add   x13, x23, w20, uxtw
        mov   w8, #N
        mov   w14, #1
        strh  w8, [x13]
        strb  w14, [x13, #2]
        strb  w6, [x13, #3]         // 5, as in the library's own headers
        strb  w14, [x13, #4]        // one-byte values
        mov   w9, #2
        strb  w9, [x13, #5]
        strh  wzr, [x13, #6]
        add   x14, x13, #8
        adrp  x10, qdata
        add   x10, x10, :lo12:qdata
        ldar  w8, [x10]
        mov   w16, #LASTREG
        mov   w17, #LASTVAL
        mov   w11, #0
        cbz   w8, 2f
        strb  w9, [x13, #4]         // two-byte values
        add   x10, x10, #16
        mov   w16, #0xc500
1:      ldrh  w17, [x10, x11]
        rev16 w17, w17              // the driver sends the high byte first
        stp   w16, w17, [x14], #8
        add   w16, w16, #2
        add   w11, w11, #2
        cmp   w11, #BYTES
        b.lo  1b
        b     3f
2:      stp   w16, w17, [x14], #8
        add   w11, w11, #1
        cmp   w11, #N
        b.lo  2b
3:      mov   w8, #(8 + 8 * N)
        add   w20, w20, w8
        mov   w27, #5
        b     write_next
9:      ldr   w8, [x19, #0x34]
        b     write_back
