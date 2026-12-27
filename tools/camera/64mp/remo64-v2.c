// Remosaic of one RAW10 Tetracell frame of the S5KGW3 (9248x6936, 5 bytes = 4 pixels), in place, no interpolation:
// every pixel of a 4x4 cell moves to the nearest place of its own colour in the normal GRBG order.
//   from: Gr Gr R R / Gr Gr R R / B B Gb Gb / B B Gb Gb    to: Gr R Gr R / B Gb B Gb / ... (same table idea as in our Linux port)
// Before and after, the data cache is cleaned and invalidated: CamX::ImageBuffer::CacheOps does nothing in this library.
typedef unsigned char u8; typedef unsigned int u32; typedef unsigned long long u64;
static void flush(u8 *b, u64 n){ for (u64 a = (u64)b & ~63ULL, e = (u64)b + n; a < e; a += 64) __asm__ volatile("dc civac, %0" :: "r"(a)); __asm__ volatile("dsb sy"); }
__attribute__((externally_visible)) void remo(u8 *b, u32 stride, u32 w, u32 h){
    // source position (row*4+column) for each target position
    flush(b, (u64)stride * h);                                    // the buffer is reused: old lines must not hide the new frame
    const u64 src = 0xfdec7a64b9583120ULL;                    // see table in test64-remo.c; nibble i = source of target i
    for (u32 y = 0; y + 4 <= h; y += 4) {
        u8 *r = b + (u64)y * stride;
        for (u32 x = 0; x + 4 <= w; x += 4, r += 5) {
            u32 p[16];
            for (u32 i = 0; i < 16; i++) { u8 *q = r + (i >> 2) * stride; p[i] = (u32)q[i & 3] << 2 | (q[4] >> (2 * (i & 3)) & 3); }
            u64 s = src;
            for (u32 j = 0; j < 4; j++) { u8 *q = r + j * stride; u32 lo = 0; for (u32 k = 0; k < 4; k++, s >>= 4) { u32 v = p[s & 15]; q[k] = v >> 2; lo |= (v & 3) << (2 * k); } q[4] = lo; }
        }
    }
    flush(b, (u64)stride * h);
}
