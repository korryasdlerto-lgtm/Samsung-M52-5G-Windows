// copy64(x0 = to, x1 = from, x2 = bytes): blocks of 64 bytes, then 16 bytes at a time. 4 rows = 46272 bytes = 723 * 64.
// Uses only q0-q3, as the memcpy of the driver itself does.
        .text
        .globl  _start, copy64
_start: b       raw64
copy64: subs    x2, x2, #64
        b.lo    2f
1:      ldp     q0, q1, [x1]
        ldp     q2, q3, [x1, #32]
        add     x1, x1, #64
        stp     q0, q1, [x0]
        stp     q2, q3, [x0, #32]
        add     x0, x0, #64
        subs    x2, x2, #64
        b.hs    1b
2:      adds    x2, x2, #64
        b.eq    4f
3:      ldr     q0, [x1], #16
        str     q0, [x0], #16
        subs    x2, x2, #16
        b.hi    3b
4:      ret
