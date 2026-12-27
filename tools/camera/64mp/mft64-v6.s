// 64 MP additions, version 6, for QcDeviceMFT7280.dll 5f1f011f. Placed over the unused built-in library "imx586" (0x180619810..0x18061a600).
// The entry of our thread is exactly 0x180619b30: that address is in the control flow guard table of the DLL.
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
// rdi64: called from CapturePipe::ProcessRDI instead of one log line (0x18015c758). x24 = request id of the raw frame that has just arrived.
rdi64:  bti     c
        adrp    x8, last_rdi
        str     x24, [x8, :lo12:last_rdi]
        ret
// remo64: called from BPSNode::ExecuteProcessRequest instead of "ldr x19, [x9, #16]" (0x1804cd144), once per photo. x27 = request id.
//        Only remembers the raw frame of a 64 MP photo; nothing waits here, because waiting in this thread holds back ProcessRDI.
remo64: bti     c
        ldr     x19, [x9, #0x10]                // replaced instruction: input port of the request
        cbz     x19, 1f
        ldr     x10, [x19, #8]                  // image buffer
        cbz     x10, 1f
        ldr     w8, [x10, #0xd0]                // width
        lsr     w8, w8, #13
        cbz     w8, 1f
        ldr     w8, [x10, #0xdc]                // format 9 = packed RAW10
        cmp     w8, #9
        b.ne    1f
        adrp    x8, pend
        add     x8, x8, :lo12:pend
        stp     x10, x27, [x8]
1:      ret
// sub64: called from BPSNode::ExecuteProcessRequest instead of CSLSubmit (0x1804cd898). w0, x1, x2, x3 = its arguments, x27 = request id.
sub64:  bti     c
        mov     x4, x27
        b       submit64
// full64: called from BPSNode::UpdateSensorDataInTriggerData instead of "ldr w15, [x19, #0x900]" (0x1804d18a0).
//        Sensor mode wider than 8191: the full size (+0x900, +0x904) becomes the size of the mode (+0x9c, +0xa0), otherwise the lens shading table is applied with a wrong scale.
full64: bti     c
        ldr     w15, [x19, #0x900]              // replaced instruction
        ldp     w9, w10, [x19, #0x9c]
        cmp     w9, #2, lsl #12
        b.lo    1f
        str     w9, [x19, #0x900]
        str     w10, [x19, #0x904]
        mov     w15, w9
1:      ret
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
fmt64:  mov     w8, #12                         // replaced instruction
        cmp     w12, #2, lsl #12                // 8192; the flags are set again after the return
        b.lo    1f
        mov     w8, #22
1:      b       ret_fmt
        .org    0x320, 0
        .globl  thr
thr:    bti     c                               // thread entry, x0 = job
        b       thread64
