// 64 MP additions for QcDeviceMFT7280.dll 5f1f011f. Placed over the unused built-in library "imx586" (0x180619810..0x180619b30).
// bin64: called from IFENode::FetchSensorInfo instead of "ldr x11, [x19, x23]" (0x1805b5cac). x19 = IFENode, x23 = 0xeba0 (sensor mode data).
//        Sensor mode wider than 8191 -> CSID binning on, mode 1 (quad CFA 2x2); any other mode -> off, as before.
// raw64: called from CapturePipe::ProcessRDI instead of one log line (0x18015c758). x21 = CapturePipe, x24 = request id.
//        A raw frame above 70 MB (only the 64 MP mode) is written once to C:\m52phone\cam\raw\m52raw64.raw, CREATE_NEW: never overwritten.
//        After the frame: 0x180 bytes of the image format structure of the buffer (width, height, format, stride).
// cnt64: called from CapturePipe (raw buffer pool RDIStreamBuffer) instead of "mov x19, #16" (0x18014d518). x23 + 0x2a8 = image format of the raw port.
//        64 MP: 6 buffers of 80 MB instead of 16, otherwise no device addresses are left for the BPS output (4 x 131 MB); about 4 are in flight, the pool recycles the oldest free one. Other modes: 16 as before.
// fmt64: jumped to from CapturePipe::ConfigureBPSDevice instead of "mov w8, #12" (0x180149700) and back. w12 = frame width, w8 = CamX format of the develop output.
//        64 MP: 22 (P010, not compressed) instead of 12 (UBWC TP10): the ICP firmware refuses a UBWC input of the IPE that is wider than its ICA limit.
        .text
        .globl  _start
_start:
bin64:  bti     c
        ldr     x11, [x19, x23]
        cbz     x11, 1f
        ldr     w8, [x11, #0x80]                // width of the sensor mode
        lsr     w8, w8, #13                     // 9248 -> 1, up to 8191 -> 0
        add     x9, x19, #0x7b, lsl #12
        add     x9, x9, #0x568
        stp     w8, w8, [x9]                    // enabled, mode (1 = quad CFA)
1:      ret

        .balign 16
raw64:  pacibsp
        stp     x29, x30, [sp, #-0x50]!
        mov     x29, sp
        stp     x19, x20, [sp, #0x10]
        stp     x22, x23, [sp, #0x20]
        mov     x0, x21
        mov     x1, x24
        bl      GetRDIBuffer
        mov     x19, x0
        cbz     x19, 9f
        mov     w1, #0
        bl      GetPlaneSize
        mov     w20, w0
        mov     w8, #70000000 & 0xffff
        movk    w8, #70000000 >> 16, lsl #16
        cmp     w20, w8
        b.lo    9f
        mov     x0, x19
        mov     w1, #0
        mov     w2, #0
        bl      GetPlaneVirtualAddr
        mov     x22, x0
        cbz     x22, 9f
        adr     x0, name
        mov     w1, #0x40000000                 // GENERIC_WRITE
        mov     w2, #0
        mov     x3, #0
        mov     w4, #1                          // CREATE_NEW
        mov     w5, #0x80
        mov     x6, #0
        adrp    x8, iat_CreateFileW
        ldr     x8, [x8, :lo12:iat_CreateFileW]
        blr     x8
        mov     x23, x0
        cmn     x23, #1
        b.eq    9f
        mov     x1, x22
        mov     w2, w20
        bl      put
        add     x1, x19, #0xd0
        mov     w2, #0x180
        bl      put
        mov     x0, x23
        adrp    x8, iat_CloseHandle
        ldr     x8, [x8, :lo12:iat_CloseHandle]
        blr     x8
9:      ldp     x22, x23, [sp, #0x20]
        ldp     x19, x20, [sp, #0x10]
        ldp     x29, x30, [sp], #0x50
        autibsp
        ret
put:    mov     x0, x23                         // WriteFile(h, x1, w2, &written, NULL); tail call
        add     x3, x29, #0x30
        str     wzr, [x3]
        mov     x4, #0
        adrp    x16, iat_WriteFile
        ldr     x16, [x16, :lo12:iat_WriteFile]
        br      x16
        .balign 16
cnt64:  bti     c
        ldr     w8, [x23, #0x2a8]               // width
        lsr     w8, w8, #13
        cmp     w8, #0
        mov     x9, #16
        mov     x19, #6
        csel    x19, x19, x9, ne
        ret
        .balign 4
name:   .hword  'C',':',0x5c,'m','5','2','p','h','o','n','e',0x5c,'c','a','m',0x5c,'r','a','w',0x5c,'m','5','2','r','a','w','6','4','.','r','a','w',0
        .balign 16
fmt64:  mov     w8, #12                         // replaced instruction
        cmp     w12, #2, lsl #12                // 8192; the flags are set again after the return
        b.lo    1f
        mov     w8, #22
1:      b       ret_fmt
        .org    0x320, 0
