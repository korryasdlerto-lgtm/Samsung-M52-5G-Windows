// Patch 12. Runs inside +0xf96a8 in place of "bl +0x10fc28" at +0xf989c: w12 = level for DCS 51 (30 = levels 0 and 1), w22 = display, x25 = DSI setup.
// x19 = state: +0 arrivals at the lowest level, +4 last level was above it, +8 panel switched off, +0x10 time of the first arrival.
// x19, x20 are saved by the function and free here. The words marked EXT are filled in by patch_v10.py.
	.text
start:	nop				// EXT adrp x19, STATE
	nop				// EXT add  x19, x19, STATE
	cmp	w12, #40		// v11: was 10; Windows level 0 becomes 1 in the driver (+0x3609c0), which is 30 here
	b.ls	zero
	mov	w8, #1
	str	w8, [x19, #4]
	cmp	w12, #200
	b.ls	1f
	str	wzr, [x19]		// a normal level: the count starts again
1:	ldr	w8, [x19, #8]
	cbz	w8, level
	mov	w20, #0
	mov	w21, #0x29		// display on, then the level
	b	keyed
zero:	ldr	w8, [x19, #4]
	cbz	w8, level
	str	wzr, [x19, #4]
	mrs	x9, cntvct_el0
	ldr	w10, [x19]
	cbz	w10, first
	ldr	x11, [x19, #0x10]
	sub	x11, x9, x11
	lsr	x11, x11, #26		// 3.5 s at 19.2 MHz
	cbz	x11, count
first:	str	x9, [x19, #0x10]
	mov	w10, #0
count:	add	w10, w10, #1
	str	w10, [x19]
	cmp	w10, #3
	b.lo	level
	str	wzr, [x19]
	mov	w20, #1
	str	w20, [x19, #8]
	mov	w21, #0x28		// display off, the power stays
keyed:	mov	w8, #0xa59f		// v12: 9F A5 A5 opens the panel for 28h/29h (as its own power sequences and the Linux driver do)
	movk	w8, #0xa5, lsl #16
	mov	w2, #0x29
	bl	long3
	mov	w8, w21
	mov	w2, #5
	mov	w4, #1
	bl	send
	mov	w21, w0
	mov	w8, #0x5a9f		// 9F 5A 5A closes it
	movk	w8, #0x5a, lsl #16
	mov	w2, #0x29
	bl	long3
	cbnz	w20, done
	cbnz	w21, level
	str	wzr, [x19, #8]		// on again (kept if the command failed: the next level tries again)
level:	ldur	w8, [sp, #0x21]		// 51 HI LO made by the function
	mov	w2, #0x39
	bl	long3
done:	nop				// EXT b +0xf98a0
long3:	mov	w4, #3
send:	str	w8, [sp, #0x40]		// w2 = DSI type, w8 = bytes, w4 = how many
	mov	w0, w22
	mov	x1, x25
	add	x3, sp, #0x40
	mov	w5, #0x80
	nop				// EXT b +0x10fc28, returns to the caller of send
