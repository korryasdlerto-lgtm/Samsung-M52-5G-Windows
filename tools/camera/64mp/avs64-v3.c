// qccamavs7280.sys, version 3 of our patch: remosaic of the raw frame of a 64 MP photo (S5KGW3, 9248x6936, packed RAW10) in the kernel driver.
// Why here: the raw frame of a photo lies in a buffer that this driver allocates itself ("KMD alloc buffer = 1"); the user mode library gets no pointer to it.
// raw64 is called from CCaptureFilter::WriteRDI0 (0x140006f48) instead of ValidateAndWriteRawSnapToFile (0x140006cf8), with the same arguments, and calls it at the end.
//   The caller holds a reference to the buffer, runs in the ISPWorkerThread at PASSIVE_LEVEL (the original function writes files), and informs the library only afterwards.
// The buffer is mapped write-combined (CBufferManager::AllocateSmmuMemory, MmMapLockedPagesSpecifyCache type 2), so there is nothing to flush, but reading is only fast in blocks of 64 bytes.
// Anything unexpected -> the frame is left as it is.
typedef unsigned char u8; typedef unsigned int u32; typedef unsigned long long u64;
enum { W = 9248, H = 6936, ST = 11568, TAG = 0x3436636d };
extern void orig(void *f, void *info, u32 w, u32 h, u32 st, u64 *buf);       // 0x140006cf8
extern void logk(u32 level, const void *guid, u64 z, const char *fmt, ...);  // 0x14001f798
extern const u8 guid[]; extern const u64 vt_cbuffer[];
extern u8 (*const iat_irql)(void); extern u8 *(*const iat_alloc)(u64, u64, u32); extern void (*const iat_free)(void *, u32);
extern void copy64(u8 *d, const u8 *s, u64 n);                               // n = multiple of 64 bytes from 64 up; plus 16-byte tail, see avs64-v3.s
static u64 now(void){ u64 t; __asm__ volatile("isb\n mrs %0, cntvct_el0" : "=r"(t)); return t; }
static const char fmt[] = "remo64: %d us, buffer %p";
static void cells(u8 *r){                                     // 4 rows; nibble i of src = source (row*4+column) of target i, see test64-remo.c
    const u64 src = 0xfdec7a64b9583120ULL;
    for (u32 x = 0; x + 4 <= W; x += 4, r += 5) {
        u32 p[16];
        for (u32 i = 0; i < 16; i++) { u8 *q = r + (i >> 2) * ST; p[i] = (u32)q[i & 3] << 2 | (q[4] >> (2 * (i & 3)) & 3); }
        u64 s = src;
        for (u32 j = 0; j < 4; j++) { u8 *q = r + j * ST; u32 lo = 0; for (u32 k = 0; k < 4; k++, s >>= 4) { u32 v = p[s & 15]; q[k] = v >> 2; lo |= (v & 3) << (2 * k); } q[4] = lo; }
    }
}
__attribute__((externally_visible)) void raw64(void *f, void *info, u32 w, u32 h, u32 st, u64 *buf){
    u8 *v, *t;
    if (w - 9240 <= 16 && h == H && st == ST && buf && buf[0] == (u64)vt_cbuffer && (v = (u8 *)buf[4]) && (long long)v < 0 && !((u64)v & 4095) && (u32)buf[6] == ST * H
        && !iat_irql() && (t = iat_alloc(0x40, 4 * ST, TAG))) {
        u64 a = now(), q;
        for (u32 y = 0; y < H; y += 4) { u8 *l = v + (u64)y * ST; copy64(t, l, 4 * ST); cells(t); copy64(l, t, 4 * ST); }
        __asm__ volatile("dsb sy\n mrs %0, cntfrq_el0" : "=r"(q)); a = (now() - a) * 1000000 / q;
        iat_free(t, TAG); logk(3, guid, 0, fmt, (u32)a, v);
    }
    orig(f, info, w, h, st, buf);
}
