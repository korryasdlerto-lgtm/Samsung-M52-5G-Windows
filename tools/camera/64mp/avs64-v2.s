// qccamavs7280.sys: pools with buffers of 64 MiB and more get 1 buffer instead of 4 (only the 9248x6936 frame is that large)
// lives in the zero tail of the PAGE section; both hooks jump here and back, no calls, only registers that are dead at the hook
    .text
    .global avs_cfg, avs_pre, avs_cfg2
avs_cfg:                        // COutPort::Config, hook at 0x14008ad18: w26 = count, w19 = size, x23 = port
    movz w9, #0x400, lsl #16
    cmp  w19, w9
    b.lo 1f
    cmp  w26, #1
    b.ls 1f
    mov  w26, #1
    str  w26, [x23, #448]
1:  stp  w26, w19, [sp]         // replaced instruction
    b    ret_cfg
avs_pre:                        // COutPort::PreAllocate, hook at 0x14008a7c8: w5 = count, w1 = size, x21 = port
    ubfx x23, x1, #0, #32       // replaced instruction
    movz w9, #0x400, lsl #16
    cmp  w23, w9
    b.lo 2f
    cmp  w5, #1
    b.ls 2f
    mov  w5, #1
    str  w5, [x21, #448]
2:  b    ret_pre
avs_cfg2:                       // the other COutPort::Config (develop and processing output), hook at 0x14008b150: w24 = count, w21 = size, x20 = port, w8 is live
    movz w9, #0x400, lsl #16
    cmp  w21, w9
    b.lo 3f
    cmp  w24, #1
    b.ls 3f
    mov  w24, #1
    str  w24, [x20, #448]
3:  stp  w24, w21, [sp]         // replaced instruction
    b    ret_cfg2
