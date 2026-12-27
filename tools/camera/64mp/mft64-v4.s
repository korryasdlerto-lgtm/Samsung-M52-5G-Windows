// 64 MP additions for QcDeviceMFT7280.dll 5f1f011f. Placed over the unused built-in library "imx586" (0x180619810..0x180619b30).
// bin64: called from IFENode::FetchSensorInfo instead of "ldr x11, [x19, x23]" (0x1805b5cac). x19 = IFENode, x23 = 0xeba0 (sensor mode data).
//        Sensor mode wider than 8191 -> CSID binning on, mode 1 (quad CFA 2x2); any other mode -> off, as before.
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

        .balign 4
// dep64: called twice from BPSNode::SetDependencies instead of "ldr w8, [x10, #0x18]" (0x1804d1f30, 0x1804d1f88). x23 = request data.
//        64 MP: turns on the built-in wait for the input frame. Without it the photo request runs before the raw frame has arrived.
dep64:  ldr     w8, [x10, #0x18]                // replaced instruction
        ldr     x16, [x23, #8]                  // enabled ports
        ldr     w17, [x16, #4]                  // number of inputs
        cbz     w17, 1f
        ldr     x16, [x16, #0x10]               // input ports
        cbz     x16, 1f
        ldr     x16, [x16, #8]                  // image buffer
        cbz     x16, 1f
        ldr     w17, [x16, #0xd0]               // width
        lsr     w17, w17, #13
        cbz     w17, 1f
        orr     w8, w8, #0x10
1:      ret
// remo64: called from BPSNode::ExecuteProcessRequest instead of "ldr x19, [x9, #16]" (0x1804cd144), once per photo, before the packet is sent.
//        64 MP RAW10 frame that has arrived: written once to C:\m52phone\cam\raw\m52raw6b.raw (CREATE_NEW), then remosaic in place.
remo64: ldr     x19, [x9, #0x10]                // replaced instruction: input port of the request
        cbz     x19, 8f
        pacibsp
        stp     x29, x30, [sp, #-0x40]!
        mov     x29, sp
        stp     x20, x22, [sp, #0x10]
        str     x23, [sp, #0x20]
        ldr     x20, [x19, #8]                  // image buffer
        cbz     x20, 9f
        ldr     w8, [x20, #0xd0]                // width
        lsr     w8, w8, #13
        cbz     w8, 9f
        ldr     w8, [x20, #0xdc]                // format 9 = packed RAW10
        cmp     w8, #9
        b.ne    9f
        ldr     x8, [x19, #0x28]                // "fence signaled" flag of the input
        cbz     x8, 9f
        ldr     w8, [x8]
        cbz     w8, 9f
        mov     x0, x20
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
        b.eq    1f
        mov     x1, x22
        ldp     w2, w3, [x20, #0xec]            // stride, lines
        mul     w2, w2, w3
        bl      put
        add     x1, x20, #0xd0
        mov     w2, #0x180
        bl      put
        mov     x0, x23
        adrp    x8, iat_CloseHandle
        ldr     x8, [x8, :lo12:iat_CloseHandle]
        blr     x8
1:      mov     x0, x22
        ldr     w1, [x20, #0xec]
        ldp     w2, w3, [x20, #0xd0]
        bl      remo
9:      ldr     x23, [sp, #0x20]
        ldp     x20, x22, [sp, #0x10]
        ldp     x29, x30, [sp], #0x40
        autibsp
8:      ret
put:    mov     x0, x23                         // WriteFile(h, x1, w2, &written, NULL); tail call
        add     x3, x29, #0x30
        str     wzr, [x3]
        mov     x4, #0
        adrp    x16, iat_WriteFile
        ldr     x16, [x16, :lo12:iat_WriteFile]
        br      x16
        .balign 4
cnt64:  bti     c
        ldr     w8, [x23, #0x2a8]               // width
        lsr     w8, w8, #13
        cmp     w8, #0
        mov     x9, #16
        mov     x19, #6
        csel    x19, x19, x9, ne
        ret
        .balign 4
name:   .hword  'C',':',0x5c,'m','5','2','p','h','o','n','e',0x5c,'c','a','m',0x5c,'r','a','w',0x5c,'m','5','2','r','a','w','6','b','.','r','a','w',0
        .balign 4
fmt64:  mov     w8, #12                         // replaced instruction
        cmp     w12, #2, lsl #12                // 8192; the flags are set again after the return
        b.lo    1f
        mov     w8, #22
1:      b       ret_fmt
