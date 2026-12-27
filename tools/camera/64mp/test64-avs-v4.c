// Version 4: also the hidden BPS handle and the start of the photo job.
// Runs the real CCaptureFilter::WriteRDI0 of the finished driver file (at its preferred address) with stand-ins for the objects and the kernel calls.
// usage: test64-avs-v4 <driver.sys>   (qemu-aarch64). Program addresses are positive, so the check "kernel address" is tested first and then replaced by nop.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <sys/mman.h>
typedef uint64_t u64; typedef uint32_t u32; typedef uint8_t u8;
enum { W = 9248, H = 6936, ST = 11568 };
static int irql, noalloc, allocs, frees, logs, rel, origs, badargs; static u8 *tmp; static u64 cb[10], *given;
static u8 f_irql(void){ return irql; }
static void clob(void){ __asm__ volatile("movi v0.16b,#255\n movi v3.16b,#255\n mov x9,#-1\n mov x10,#-1\n mov x11,#-1\n mov x12,#-1\n mov x13,#-1\n mov x14,#-1\n mov x15,#-1\n mov x16,#-1\n mov x17,#-1" ::: "v0","v3","x9","x10","x11","x12","x13","x14","x15","x16","x17"); }
static u8 *f_alloc(u64 fl, u64 n, u32 tag){ if (noalloc) return 0; if (fl != 0x40 || n != 4 * ST) badargs++; allocs++; tmp = malloc(n + 64); memset(tmp, 0x5a, n + 64); clob(); return tmp; }
static void f_free(void *p, u32 tag){ frees++; for (int i = 0; i < 64; i++) if (tmp[4 * ST + i] != 0x5a) badargs++; if (p != tmp) badargs++; free(p); clob(); }
static void f_log(u32 l, void *g, u64 z, char *f, ...){ if (strstr(f, "remo64")) { logs++; __builtin_va_list a; __builtin_va_start(a, f); u32 us = __builtin_va_arg(a, u32); printf("  log: \"%s\", %u us\n", f, us); __builtin_va_end(a); } clob(); }
static u64 info[16];
static void f_orig(u64 f, u64 inf, u32 w, u32 h, u32 s, u64 *b){ origs++; if (inf != (u64)info || h != H || b != given) badargs++; }
static int one(void){ return 1; } static int f_rel(void){ rel++; return 0; }
static int f_get(void *o, u64 req, u64 **out){ if (req != 38) badargs++; *out = given; return 0; }
static void jump(u64 a, void *f){ u32 *p = (u32 *)a; p[0] = 0x58000050; p[1] = 0xd61f0200; memcpy(p + 2, &f, 8); __builtin___clear_cache((char *)p, (char *)p + 16); }
static unsigned get(u8 *b, int x, int y){ u8 *r = b + (long)y * ST + x / 4 * 5; return r[x & 3] << 2 | (r[4] >> 2 * (x & 3) & 3); }
static void put(u8 *b, int x, int y, unsigned v){ u8 *r = b + (long)y * ST + x / 4 * 5; r[x & 3] = v >> 2; r[4] = (r[4] & ~(3 << 2 * (x & 3))) | (v & 3) << 2 * (x & 3); }
static int starts, devbad, moved_at_start; static u8 *FR, *OR; static u64 dvt[8], dobj[4];
static u32 f_dev(void *c, u32 cmd, void *in, u32 n, void *out, u32 on){ starts++; u32 *a = in; u64 *b = in; if (c != dobj + 2 || cmd != 0x1b || n != 48 || out || on || a[0] != 0x91000007 || a[6] != 48 || b[4] || a[10]) devbad++;
  u64 *r = (u64 *)b[2]; if (r[0] != 0x1234567890ULL || (u32)r[1] != 1 || r[2] != 38 || (u32)r[3] != 77 || r[4] || r[5]) devbad++; moved_at_start = memcmp(FR, OR, (long)ST * H) != 0; clob(); return 0; }
static u64 info[16];
static u64 hide(void *pkt, u64 h){ u64 x2; __asm__ volatile("mov x20, %1\n mov x8, %2\n mov x2, #0x55\n adr x21, 1f\n mov x9, #0xc878\n movk x9, #0x4008, lsl #16\n movk x9, #0x1, lsl #32\n br x9\n1: mov %0, x2" : "=r"(x2) : "r"(pkt), "r"(h) : "x0","x1","x2","x3","x4","x5","x6","x7","x8","x9","x10","x11","x12","x13","x14","x15","x16","x17","x20","x21","x30","cc","memory"); return x2; }
static u8 filt[8192], pk[2048], node[64]; static u64 n24[16], port[32], mgr[4], pvt[8], mvt[8];
static void run(void){ ((void (*)(void *, void *, u64, u64, void *))0x140006e00)(filt, pk, 0, (u64)info, node); }
int main(int c, char **v){
    static u8 f[600000]; setvbuf(stdout, 0, _IONBF, 0); FILE *h = fopen(v[1], "rb"); fread(f, 1, sizeof f, h); int bad = 0;
    u8 *I = mmap((void *)0x140000000, 0xa1000, 7, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0); if (I == MAP_FAILED) return 9;
    u32 p = *(u32 *)(f + 60), n = *(uint16_t *)(f + p + 6), s = p + 24 + *(uint16_t *)(f + p + 20);
    for (u32 i = 0; i < n; i++) { u32 *q = (u32 *)(f + s + 40 * i + 8); memcpy(I + q[1], f + q[3], q[2] < q[0] ? q[2] : q[0]); }
    __builtin___clear_cache((char *)I, (char *)I + 0xa1000);
    *(void **)0x14002c008 = f_irql; *(void **)0x14002c280 = f_alloc; *(void **)0x14002c2b8 = f_free; jump(0x14001f798, f_log); jump(0x140006cf8, f_orig);
    *(u32 *)0x14008c87c = 0xd61f02a0; __builtin___clear_cache((char *)0x14008c87c, (char *)0x14008c880);
    dobj[2] = (u64)dvt; dvt[4] = (u64)f_dev; *(u64 *)(filt + 48) = (u64)dobj; info[2] = 0x1234567890ULL; ((u32 *)info)[3] = 77;
    long N = (long)ST * H; u8 *base = mmap(0, N + 8192, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0), *fr = base + 4096, *or = malloc(N); mprotect(base, 4096, 0); mprotect(fr + ((N + 4095) & ~4095L), 4096, 0);
    memset(fr, 0xa5, N); for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { int q = (y >> 1 & 1) * 2 + (x >> 1 & 1), col = q == 1 ? 1 : q == 2 ? 2 : 0; put(fr, x, y, col * 256 + ((x >> 2) * 7 + (y >> 2) * 13) % 16 * 16 + (y & 3) * 4 + (x & 3)); } memcpy(or, fr, N); FR = fr; OR = or;
    given = cb; cb[4] = (u64)fr; cb[6] = N;
    static u64 cvt[8]; cvt[1] = (u64)f_rel;                                 // the class check needs the real table: only its release entry is replaced
    cb[0] = 0x14002ee20; *(void **)0x14002ee28 = f_rel; cvt[0] = cvt[0];
    node[9] = 8; *(void **)(node + 24) = n24; n24[7] = (u64)port; port[0] = (u64)pvt; pvt[1] = (u64)one; port[15] = (u64)mgr; mgr[0] = (u64)mvt; mvt[6] = (u64)f_get;
    *(u64 *)(pk + 8) = 38; *(u32 *)(pk + 32) = 0x20; *(u32 *)(pk + 36) = 2; u8 *io = pk + 0x20 + 0x6c + 0x12c; *(u32 *)(io + 36) = 11560; *(u32 *)(io + 40) = H; *(u32 *)(io + 44) = ST; *(u32 *)(io + 180) = 3; *(u32 *)(io + 200) = 0x3006;
#define CHK(t, e) do { int ok = !!(e); printf("%-66s %s\n", t, ok ? "ok" : "BAD"); bad += !ok; } while (0)
#define SAME (!memcmp(fr, or, N))
#define PH (*(u64 *)(pk + 72))
#define HX 0x91000007ULL
// every run: handle hidden, start sent exactly once, handle field empty afterwards
#define R (origs = rel = allocs = starts = 0, PH = HX << 32, run(), origs == 1 && rel == 1 && starts == 1 && !PH)
    CHK("hide: 64 MP photo -> handle in the high half, x2 kept", hide(pk, HX) == 0x55 && PH == HX << 32);
    *(u32 *)(io + 44) = 5792; CHK("hide: ordinary photo -> handle as before", hide(pk, HX) == 0x55 && PH == HX); *(u32 *)(io + 44) = ST;
    *(u32 *)(io + 264) = 1; hide(pk, HX); CHK("hide: viewfinder frame (buffer of the library) -> as before", PH == HX); *(u32 *)(io + 264) = 0;
    *(u32 *)(io + 200) = 0x3000; hide(pk, HX); CHK("hide: no raw output -> as before", PH == HX); *(u32 *)(io + 200) = 0x3006;
    *(u32 *)(pk + 36) = 0; hide(pk, HX); CHK("hide: packet without outputs -> as before", PH == HX); *(u32 *)(pk + 36) = 2; hide(pk, 0); CHK("hide: no develop job -> 0", PH == 0);
    CHK("address below the kernel range -> frame untouched", R && SAME && !allocs);
    cb[4] = 0; CHK("buffer without address -> untouched", R && SAME && !allocs); cb[4] = (u64)fr;
    u32 *ins = (u32 *)0x14009d330; if (*ins != 0xb6fff9e6) return 8; *ins = 0xd503201f; __builtin___clear_cache((char *)ins, (char *)ins + 4);
    *(u32 *)(io + 40) = H; irql = 2; CHK("raised interrupt level -> untouched", R && SAME && !allocs); irql = 0;
    noalloc = 1; CHK("no memory -> untouched", R && SAME); noalloc = 0;
    cb[6] = N - 1; CHK("buffer of another size -> untouched", R && SAME && !allocs); cb[6] = N;
    u64 k = 0x14002ee00; static u64 vt2[8]; (void)k; vt2[1] = (u64)f_rel; cb[0] = (u64)vt2; CHK("another class of buffer -> untouched", R && SAME && !allocs); cb[0] = 0x14002ee20;
    *(u32 *)(io + 44) = 5792; CHK("ordinary photo, other row length -> untouched", R && SAME && !allocs); *(u32 *)(io + 44) = ST;
    logs = 0; CHK("64 MP photo: work done once, original called, buffer released", R && !SAME && allocs == 1 && logs == 1);
    CHK("  start sent after the pixels were moved, all fields right", moved_at_start && !devbad);
    long wc = 0, lost = 0, dup = 0, pad = 0; for (int y = 0; y < H; y += 4) for (int x = 0; x < W; x += 4) { unsigned seen = 0, b = get(or, x, y) & 0xf0; for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) { unsigned q = get(fr, x + i, y + j); int want = !(j & 1) && (i & 1) ? 1 : (j & 1) && !(i & 1) ? 2 : 0; wc += (int)(q >> 8) != want; lost += (q & 0xf0) != b; seen |= 1u << (q & 15); } dup += seen != 0xffff; }
    for (int y = 0; y < H; y++) for (int i = W / 4 * 5; i < ST; i++) pad += fr[(long)y * ST + i] != 0xa5;
    CHK("  every pixel on a place of its colour (GRBG)", !wc); CHK("  every pixel stays in its 4x4 cell, none lost", !lost && !dup); CHK("  row ends untouched", !pad); CHK("work memory freed, all arguments right", frees == 1 && !badargs);
    starts = 0; PH = HX; run(); CHK("handle not hidden -> no second start", !starts && PH == HX); PH = 0; run(); CHK("no develop job -> no start", !starts);
    printf("bad %d\n", bad); return bad; }
