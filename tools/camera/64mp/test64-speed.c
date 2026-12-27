// Runs on the phone before the installation, in its own process: does the remosaic code of remo64-v4.c run under Windows, are the pixels right, how long does one frame take.
// exit code 64 = right. It replaces test64-dc.exe, which showed that "dc civac" is forbidden for programs (0xC000001D).
#include <windows.h>
typedef unsigned char u8; typedef unsigned int u32; typedef unsigned long long u64;
#pragma function(memset, memcpy)
void *memset(void *d, int c, size_t n){ volatile u8 *p = d; while (n--) *p++ = (u8)c; return d; }
void *memcpy(void *d, const void *s, size_t n){ volatile u8 *p = d; const u8 *q = s; while (n--) *p++ = *q++; return d; }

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
static u64 now(void){ LARGE_INTEGER q; QueryPerformanceCounter(&q); return q.QuadPart; }
void mainCRTStartup(void){
    enum { W = 9248, H = 6936, S = 11568 }; LARGE_INTEGER f; QueryPerformanceFrequency(&f); HANDLE o = GetStdHandle(STD_OUTPUT_HANDLE); DWORD n;
    u8 *b = VirtualAlloc(0, (SIZE_T)S * H, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); if (!b) ExitProcess(2);
    u8 *e = VirtualAlloc(0, EV + 4 * S, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); if (!e) ExitProcess(2); SetThreadAffinityMask(GetCurrentThread(), 0x80);
    for (u64 y = 0; y < H; y++) { u8 *r = b + y * S; for (u32 x = 0; x < W / 4; x++, r += 5) { for (u32 k = 0; k < 4; k++) r[k] = (u8)((y & 3) << 4 | k); r[4] = 0; } }
    u64 c1, c2, fr; __asm__ volatile("isb\n mrs %0, cntvct_el0\n mrs %1, cntfrq_el0\n dmb ish\n mrs %2, cntvct_el0" : "=r"(c1), "=r"(fr), "=r"(c2)); if (c2 < c1 || !fr) ExitProcess(4);   // the thread uses the same registers
    u64 t = now(); remo(b, S, W, H, e); t = (now() - t) * 1000 / f.QuadPart;
    u8 *r = b + 4 * S; u64 m = 0xfdec7a64b9583120ULL; u32 bad = 0;
    for (u32 j = 0; j < 4; j++) for (u32 k = 0; k < 4; k++, m >>= 4) { u32 s = m & 15; bad += r[j * S + k] != ((s >> 2) << 4 | (s & 3)); }
    char x[32]; int i = 31; x[i] = '\n'; do { x[--i] = '0' + t % 10; t /= 10; } while (t); WriteFile(o, "remosaic ms ", 12, &n, 0); WriteFile(o, x + i, 32 - i, &n, 0);
    ExitProcess(bad ? 3 : 64);
}
