// Runs the real bytes of the patched functions under qemu-aarch64. usage: test64 <old sys> <new sys> <new dll> <file offset of the function, 0x1d408>
// 1) CSID IPP function 0x14001e008: old and new must write the same registers, plus bits 2 and 30 of 0x200 when the end pixel is >= 4656.
// 2) bin64 and raw64 of the DLL with stand-ins for CamX and Windows functions.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <sys/mman.h>
typedef uint8_t u8; typedef uint32_t u32; typedef uint64_t u64;
static u8 *rd(const char *f, long off, long n){ FILE *h = fopen(f, "rb"); u8 *p = malloc(n); if (!h || fseek(h, off, 0) || fread(p, 1, n, h) != (size_t)n) exit(9); fclose(h); return p; }
static u32 fmt1, fmt2;
static void stub_fmt(u64 a, u32 *x, u32 *y){ (void)a; *x = fmt1; *y = fmt2; }
static void *page(u64 va, long n){ u64 s = va & ~0xfffUL; long l = ((va + n - s) + 0xfff) & ~0xfffL; void *p = mmap((void *)s, l, 7, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0); if (p != (void *)s && p != MAP_FAILED) exit(8); return (void *)va; }
static void jump(u64 at, void *to){ u32 c[2] = {0x58000050, 0xd61f0200}; page(at, 16); memcpy((void *)at, c, 8); memcpy((void *)(at + 8), &to, 8); __builtin___clear_cache((char *)at, (char *)at + 16); }
// ---- stand-ins for the DLL
static u32 fsize, wrote[4], nw, created, closed, haveBuf, haveAddr, openFail; static u8 buf[0x400]; static const uint16_t *nm; static void *wp[4];
static void *sGet(void *t, u64 r){ if (t != (void *)0x1111 || r != 77) exit(7); return haveBuf ? buf : 0; }
static u32 sSize(void *o, u32 p){ if (o != buf || p) exit(6); return fsize; }
static void *sAddr(void *o, u32 p, u32 l){ if (o != buf || p || l) exit(5); return haveAddr ? (void *)0x5555 : 0; }
static void *sCreate(const uint16_t *n, u32 a, u32 s, void *q, u32 d, u32 f, void *t){ if (a != 0x40000000 || s || q || d != 1 || f != 0x80 || t) exit(4); nm = n; created++; return openFail ? (void *)-1L : (void *)0x77; }
static int sWrite(void *h, void *p, u32 n, u32 *w, void *o){ if (h != (void *)0x77 || o || *w) exit(3); wp[nw] = p; wrote[nw++] = n; *w = n; return 1; }
static int sClose(void *h){ if (h != (void *)0x77) exit(2); closed++; return 1; }
static void callraw(u64 f){ register u64 x21 asm("x21") = 0x1111, x24 asm("x24") = 77, x16 asm("x16") = f; asm volatile("blr x16" : "+r"(x16), "+r"(x21), "+r"(x24) :: "x0","x1","x2","x3","x4","x5","x6","x7","x8","x9","x10","x11","x12","x13","x14","x15","x17","x30","memory","cc"); if (x21 != 0x1111 || x24 != 77) exit(1); }
static u64 callbin(u64 f, u8 *node){ register u8 *x19 asm("x19") = node; register u64 x23 asm("x23") = 0xeba0, x16 asm("x16") = f, x11 asm("x11"); asm volatile("blr x16" : "+r"(x16), "=r"(x11) : "r"(x19), "r"(x23) : "x8","x9","x30","memory","cc"); return x11; }
int main(int c, char **v){
    if (c < 4) return 10;
    long o = strtol(v[4], 0, 0), n = 0x164; u8 *A = page(0x20001e008, 0x1000), *B = page(0x30001e008, 0x1000);
    u8 *a = rd(v[1], o, n), *b = rd(v[2], o, n); memcpy(A, a, n); memcpy(B, b, n);
    jump(0x20001f000, stub_fmt); jump(0x30001f000, stub_fmt);
    for (int k = 0; k < 2; k++){ u8 *f = k ? B : A; u32 bl = 0x94000000 | ((0x1f000 - 0x1e054) >> 2); if ((*(u32 *)(f + 0x4c) >> 26) != 0x25) return 11; memcpy(f + 0x4c, &bl, 4); __builtin___clear_cache((char *)f, (char *)f + n); }
    u8 *dev = calloc(1, 0x4000), cfg[64]; static u32 r1[256], r2[256]; long same = 0, wide = 0; srand(1);
    for (long i = 0; i < 300000; i++){
        for (int k = 0; k < 64; k++) cfg[k] = rand(); for (int k = 0x3654; k < 0x3670; k++) dev[k] = rand(); dev[0x365c] = rand() % 3 ? 0 : 1; cfg[0x16] &= 1; cfg[0x17] &= 1; fmt1 = rand(); fmt2 = rand();
        uint16_t e = i % 3 == 0 ? rand() : i % 3 == 1 ? 4640 + rand() % 32 : (uint16_t[]){4623, 4207, 2591, 3263, 9247, 4655, 4656, 0, 65535}[rand() % 9]; memcpy(cfg + 0x2e, &e, 2);
        for (int k = 0; k < 256; k++) r1[k] = r2[k] = rand();
        *(u32 **)(dev + 0x188) = r1; ((void (*)(void *, void *))A)(dev, cfg); *(u32 **)(dev + 0x188) = r2; ((void (*)(void *, void *))B)(dev, cfg);
        u32 want = r1[0x80] | (e >= 4656 ? 0x40000004u : 0); if (r2[0x80] != want){ printf("BAD cfg0 end %u old %x new %x\n", e, r1[0x80], r2[0x80]); return 1; }
        r2[0x80] = r1[0x80]; if (memcmp(r1, r2, sizeof r1)){ printf("BAD other register, end %u\n", e); return 1; } if (e >= 4656) wide++; else same++; }
    printf("CSID: %ld cases identical, %ld wide cases differ only by bits 2 and 30\n", same, wide);
    // DLL
    u64 L = 0x180619810; memcpy(page(L, 0x320), rd(v[3], L - 0x180001000 + 0x400, 0x320), 0x320); __builtin___clear_cache((char *)L, (char *)L + 0x320);
    jump(0x18015d5d8, sGet); jump(0x18013f0f0, sAddr);
    jump(0x18013efe8, sSize);
    page(0x180b25000, 0x1000); *(void **)0x180b253e0 = sCreate; *(void **)0x180b252b0 = sWrite; *(void **)0x180b25128 = sClose;
    u8 *node = calloc(1, 0x80000), *mode = calloc(1, 0x100); int ok = 1; u32 W[] = {4624, 9248, 4208, 0, 8191, 8192};
    for (int k = 0; k < 6; k++){ *(u8 **)(node + 0xeba0) = mode; *(u32 *)(mode + 0x80) = W[k]; u64 x = callbin(L, node); u32 *f = (u32 *)(node + 0x7b568); ok &= x == (u64)mode && f[0] == (W[k] >= 8192) && f[1] == f[0]; }
    *(u8 **)(node + 0xeba0) = 0; ok &= callbin(L, node) == 0; printf("bin64 %s\n", ok ? "ok" : "BAD");
    struct { u32 b, a, s, f, cr, w; } T[] = {{0,1,80235648,0,0,0},{1,1,20000000,0,0,0},{1,0,80235648,0,0,0},{1,1,80235648,1,1,0},{1,1,80235648,0,1,2}};
    for (int k = 0; k < 5; k++){ haveBuf = T[k].b; haveAddr = T[k].a; fsize = T[k].s; openFail = T[k].f; created = nw = closed = 0; callraw(L + 0x30); ok &= created == T[k].cr && nw == T[k].w && closed == (T[k].w ? 1 : 0); }
    ok &= wrote[0] == 80235648 && wrote[1] == 0x180 && wp[0] == (void *)0x5555 && wp[1] == buf + 0xd0; char s[64]; int i = 0; for (; nm[i] && i < 63; i++) s[i] = nm[i]; s[i] = 0; printf("raw64 %s, file %s\n", ok ? "ok" : "BAD", s); return !ok; }
