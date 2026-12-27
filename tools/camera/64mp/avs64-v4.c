// qccamavs7280.sys, version 4 of our patch: remosaic of the raw frame of a 64 MP photo (S5KGW3, 9248x6936, packed RAW10) in the kernel driver.
// Why here: the raw frame of a photo lies in a buffer that this driver allocates itself ("KMD alloc buffer = 1"); the user mode library gets no pointer to it.
// raw64 is called from CCaptureFilter::WriteRDI0 (0x140006f48) instead of ValidateAndWriteRawSnapToFile (0x140006cf8), with the same arguments, and calls it at the end; the 7th argument is the frame packet.
//   The caller holds a reference to the buffer, runs in the ISPWorkerThread at PASSIVE_LEVEL (the original function writes files).
// The buffer is mapped write-combined (CBufferManager::AllocateSmmuMemory, MmMapLockedPagesSpecifyCache type 2), so there is nothing to flush, but reading is only fast in blocks of 64 bytes.
// Anything unexpected -> the frame is left as it is.
// Start of the photo job (BPS): qccamisp7280.sys starts it itself as soon as the frame has arrived, about 80 us before this driver hears of it, with the BPS handle
//   from the low half of packet[72]; 0 = no start. hide64 (0x14008c878, IfeNode::ProcessRequest) moves the handle of a 64 MP photo to the high half,
//   raw64 sends the start after the pixels are moved: command 0x1b with the same fields, the way BpsNode::SubmitFrame (0x140089678) does it.
//   If the pixels cannot be moved, the start is sent all the same.
typedef unsigned char u8; typedef unsigned int u32; typedef unsigned long long u64;
enum { W = 9248, H = 6936, ST = 11568, TAG = 0x3436636d };
extern void orig(void *f, void *info, u32 w, u32 h, u32 st, u64 *buf);       // 0x140006cf8
extern void logk(u32 level, const void *guid, u64 z, const char *fmt, ...);  // 0x14001f798
extern const u8 guid[]; extern const u64 vt_cbuffer[];
extern u8 (*const iat_irql)(void); extern u8 *(*const iat_alloc)(u64, u64, u32); extern void (*const iat_free)(void *, u32);
static const char fmt[] = "remo64: %d us, buffer %p", fmt2[] = "remo64: start failed %d";
extern void copy64(u8 *d, const u8 *s, u64 n);                               // n = multiple of 64 bytes from 64 up; plus 16-byte tail, see avs64-v3.s
struct submit { u32 handle, r0; u64 r1; struct frame *f; u64 size, out, outlen; }; struct frame { u64 time; u32 one, r0; u64 request; u32 w3, r1; u64 z0, z1; };
_Static_assert(sizeof(struct submit) == 48 && sizeof(struct frame) == 48, "layout");
static int is64(const u8 *p){                                 // packet of a frame with a 9248x6936 raw output in a buffer of this driver
    u32 n = *(u32 *)(p + 36); const u8 *c = p + *(u32 *)(p + 32) + 0x6c; if (n > 64) return 0;
    for (; n--; c += 0x12c) if (*(u32 *)(c + 200) == 0x3006) return !*(u32 *)(c + 264) && *(u32 *)(c + 180) == 3 && *(u32 *)(c + 40) == H && *(u32 *)(c + 44) == ST;
    return 0;
}
__attribute__((externally_visible)) void hide64(u8 *p, u64 handle){ *(u64 *)(p + 72) = (u32)handle && is64(p) ? handle << 32 : handle; }
static void start(u8 *f, u8 *info, u8 *p){
    u64 h = *(u64 *)(p + 72); if ((u32)h || !(h >> 32)) return;
    *(volatile u64 *)(p + 72) = 0;
    struct frame fr = { *(u64 *)(info + 16), 1, 0, *(u64 *)(p + 8), *(u32 *)(info + 12), 0, 0, 0 }; struct submit s = { h >> 32, 0, 0, &fr, 48, 0, 0 };
    u64 **o = *(u64 ***)(f + 48); u32 rc = ((u32 (*)(void *, u32, void *, u32, void *, u32))o[2][4])(o + 2, 0x1b, &s, 48, 0, 0);
    if (rc) logk(0, guid, 0, fmt2, rc);
}
static u64 now(void){ u64 t; __asm__ volatile("isb\n mrs %0, cntvct_el0" : "=r"(t)); return t; }
static void cells(u8 *r){                                     // 4 rows; nibble i of src = source (row*4+column) of target i, see test64-remo.c
    const u64 src = 0xfdec7a64b9583120ULL;
    for (u32 x = 0; x + 4 <= W; x += 4, r += 5) {
        u32 p[16];
        for (u32 i = 0; i < 16; i++) { u8 *q = r + (i >> 2) * ST; p[i] = (u32)q[i & 3] << 2 | (q[4] >> (2 * (i & 3)) & 3); }
        u64 s = src;
        for (u32 j = 0; j < 4; j++) { u8 *q = r + j * ST; u32 lo = 0; for (u32 k = 0; k < 4; k++, s >>= 4) { u32 v = p[s & 15]; q[k] = v >> 2; lo |= (v & 3) << (2 * k); } q[4] = lo; }
    }
}
__attribute__((externally_visible)) void raw64c(void *f, void *info, u32 w, u32 h, u32 st, u64 *buf, u8 *pkt){
    u8 *v, *t;
    if (w - 9240 <= 16 && h == H && st == ST && buf && buf[0] == (u64)vt_cbuffer && (v = (u8 *)buf[4]) && (long long)v < 0 && !((u64)v & 4095) && (u32)buf[6] == ST * H
        && !iat_irql() && (t = iat_alloc(0x40, 4 * ST, TAG))) {
        u64 a = now(), q;
        for (u32 y = 0; y < H; y += 4) { u8 *l = v + (u64)y * ST; copy64(t, l, 4 * ST); cells(t); copy64(l, t, 4 * ST); }
        __asm__ volatile("dsb sy\n mrs %0, cntfrq_el0" : "=r"(q)); a = (now() - a) * 1000000 / q;
        iat_free(t, TAG); logk(3, guid, 0, fmt, (u32)a, v);
    }
    start(f, info, pkt);
    orig(f, info, w, h, st, buf);
}
