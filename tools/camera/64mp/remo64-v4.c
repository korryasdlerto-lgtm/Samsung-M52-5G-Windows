// Remosaic of one RAW10 Tetracell frame of the S5KGW3 (9248x6936, 5 bytes = 4 pixels), in place, no interpolation:
// every pixel of a 4x4 cell moves to the nearest place of its own colour in the normal GRBG order.
//   from: Gr Gr R R / Gr Gr R R / B B Gb Gb / B B Gb Gb    to: Gr R Gr R / B Gb B Gb / ... (same table idea as in our Linux port)
// Version 4: the work runs in its own thread, which waits for the frame, moves the pixels and then sends the BPS job (CSLSubmit).
// The kernel driver starts the job when both the job and the frame are there, in any order.
// Windows does not let programs use "dc civac" (0xC000001D on the phone, 26.12.2026), and CamX::ImageBuffer::CacheOps does nothing in this library. So:
// - the thread stays on one processor core; before and after the work it writes twice through 16 MB of its own memory, which pushes the lines of the frame out of the caches (L2 512 KB, L3 2 MB);
// - the frame is read and written in blocks of 64 bytes through a small buffer, so it is also fast when the frame is mapped without cache.
typedef unsigned char u8; typedef unsigned int u32; typedef unsigned long long u64;
enum { EV = 16 << 20 };
static void copy(u8 *d, const u8 *s, u64 n){ for (; n >= 64; n -= 64) __asm__ volatile("ldp q0, q1, [%1], #32\n ldp q2, q3, [%1], #32\n stp q0, q1, [%0], #32\n stp q2, q3, [%0], #32" : "+r"(d), "+r"(s) :: "v0", "v1", "v2", "v3", "memory"); while (n--) { *(volatile u8 *)d++ = *s++; } }
static void evict(u8 *t){ for (u32 k = 0; k < 2; k++) for (u32 i = 0; i < EV; i += 64) *(volatile u64 *)(t + i) += 1; __asm__ volatile("dsb sy"); }
static void remo(u8 *b, u32 stride, u32 w, u32 h, u8 *t){                   // t = EV bytes for evict and then 4 rows
    evict(t);                                                    // the buffer is reused: old lines must not hide the new frame
    const u64 src = 0xfdec7a64b9583120ULL;                    // see table in test64-remo.c; nibble i = source (row*4+column) of target i
    for (u32 y = 0; y + 4 <= h; y += 4) {
        u8 *l = b + (u64)y * stride, *r = t + EV; copy(r, l, 4ULL * stride);
        for (u32 x = 0; x + 4 <= w; x += 4, r += 5) {
            u32 p[16];
            for (u32 i = 0; i < 16; i++) { u8 *q = r + (i >> 2) * stride; p[i] = (u32)q[i & 3] << 2 | (q[4] >> (2 * (i & 3)) & 3); }
            u64 s = src;
            for (u32 j = 0; j < 4; j++) { u8 *q = r + j * stride; u32 lo = 0; for (u32 k = 0; k < 4; k++, s >>= 4) { u32 v = p[s & 15]; q[k] = v >> 2; lo |= (v & 3) << (2 * k); } q[4] = lo; }
        }
        copy(l, t + EV, 4ULL * stride);
    }
    evict(t);
}
typedef unsigned short u16;
struct job { u8 *img; u64 id, a0, a1, a2, a3; };
extern volatile u64 last_rdi; extern u64 pend[2]; extern struct job job; extern volatile u32 busy;     // zero tail of .data
extern u8 *GetPlaneVirtualAddr(void *img, u32 plane, u32 index); extern u32 CSLSubmit(u64, u64, u64, u64); extern u32 thr(void *);
extern void (*const iat_Sleep)(u32); extern void *(*const iat_CreateThread)(void *, u64, u32 (*)(void *), void *, u32, u32 *);
extern void *(*const iat_CreateFileW)(const u16 *, u32, u32, void *, u32, u32, void *); extern int (*const iat_WriteFile)(void *, const void *, u32, u32 *, void *); extern int (*const iat_CloseHandle)(void *);
extern u8 *(*const iat_VirtualAlloc)(void *, u64, u32, u32); extern int (*const iat_VirtualFree)(void *, u64, u32); extern u64 (*const iat_SetThreadAffinityMask)(void *, u64);
static u64 now(void){ u64 t; __asm__ volatile("isb\n mrs %0, cntvct_el0" : "=r"(t)); return t; }
// Trace of the last 64 MP photo, m52raw6d.bin: 64 rows before, the same 64 rows after, then st[16].
static const u16 name[] = {'C',':','\\','m','5','2','p','h','o','n','e','\\','c','a','m','\\','r','a','w','\\','m','5','2','r','a','w','6','d','.','b','i','n',0};
__attribute__((externally_visible)) u32 thread64(struct job *g){
    struct job j = *g; u64 st[16]; u32 n = 0, o; busy = 0;
    for (u32 i = 0; i < 16; i++) st[i] = 0;
    iat_SetThreadAffinityMask((void *)-2LL, 0x80); st[0] = 0x3436; st[1] = j.id; st[2] = last_rdi; st[3] = now();
    while (last_rdi - j.id >= 16 && n < 300) { iat_Sleep(5); n++; }          // this request or up to 15 later ones
    u32 w = *(u32 *)(j.img + 0xd0), h = *(u32 *)(j.img + 0xd4), s = *(u32 *)(j.img + 0xec); u8 *v = 0;
    st[4] = now(); st[5] = n; st[6] = last_rdi; st[7] = (u64)w << 32 | h; st[8] = s;
    if (n < 300) v = GetPlaneVirtualAddr(j.img, 0, 0);
    u8 *t = iat_VirtualAlloc(0, EV + 4ULL * s, 0x3000, 4); st[9] = t ? (u64)v : 1; if (!t) v = 0;
    void *f = iat_CreateFileW(name, 0x40000000, 1, 0, 2, 0x80, 0); if (f == (void *)-1) f = 0;
    if (v) {
        u8 *r = v + (u64)(h / 8 * 4) * s; if (f) iat_WriteFile(f, r, 64 * s, &o, 0);
        st[10] = now(); remo(v, s, w, h, t); st[11] = now();
        if (f) iat_WriteFile(f, r, 64 * s, &o, 0);
    }
    if (t) iat_VirtualFree(t, 0, 0x8000);
    st[12] = now(); st[13] = CSLSubmit(j.a0, j.a1, j.a2, j.a3); st[14] = now(); __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(st[15]));
    if (f) { iat_WriteFile(f, st, sizeof st, &o, 0); iat_CloseHandle(f); }
    return 0;
}
__attribute__((externally_visible)) u32 submit64(u64 a0, u64 a1, u64 a2, u64 a3, u64 id){
    u8 *img = (u8 *)pend[0]; u64 q = pend[1]; pend[0] = 0;
    if (img && q == id && !busy) {
        busy = 1; job = (struct job){img, id, a0, a1, a2, a3}; __asm__ volatile("dmb ish");
        void *t = iat_CreateThread(0, 0, thr, &job, 0, 0); if (t) { iat_CloseHandle(t); return 0; }
        busy = 0;
    }
    return CSLSubmit(a0, a1, a2, a3);
}
