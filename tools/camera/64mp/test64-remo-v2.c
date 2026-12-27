// Runs rdi64 and remo64 (v5) of mft64.bin at their real addresses with stand-ins for the Windows calls.
// usage: test64-remo <mft64.bin> <va rdi64> <va remo64>   (qemu-aarch64)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <sys/mman.h>
#include <time.h>
enum { W = 9248, H = 6936, ST = 11568 };
static volatile long written; static volatile int creates; static uint8_t *frame, *orig; static int filecalls_ok = 1;
static void *va(void *i, unsigned p, unsigned f){ return frame; }
static void *cf(void *n, unsigned a, unsigned s, void *x, unsigned d, unsigned fl, void *t){ creates++; uint16_t *w = n; for (; *w; w++) putchar(*w); puts(""); return d == 1 && a == 0x40000000 ? (creates > 1 ? (void *)-1 : (void *)77) : 0; }
static int wf(void *h, void *p, unsigned n, unsigned *o, void *z){ if (h != (void *)77 || (n > 1000 && (p != frame || memcmp(p, orig, n)))) filecalls_ok = 0; written += n; *o = n; return 1; }
static volatile int slept, arrive_at = -1; static volatile uint64_t *last;
static void sl(unsigned ms){ if (++slept == arrive_at) *last = 38; if (ms != 5) slept = -9999; }
static int cl(void *h){ if (h != (void *)77) filecalls_ok = 0; return 1; }
static void *at(uint64_t a, size_t n){ void *p = mmap((void *)(a & ~4095ULL), n + 8192, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0); if (p == MAP_FAILED) { perror("mmap"); exit(9); } return (void *)a; }
static void jump(uint64_t a, void *f){ uint32_t *p = (uint32_t *)a; p[0] = 0x58000050; p[1] = 0xd61f0200; memcpy(p + 2, &f, 8); }
static unsigned get(uint8_t *b, long st, int x, int y){ uint8_t *r = b + (long)y * st + x / 4 * 5; return r[x & 3] << 2 | (r[4] >> 2 * (x & 3) & 3); }
static void put(uint8_t *b, int x, int y, unsigned v){ uint8_t *r = b + (long)y * ST + x / 4 * 5; r[x & 3] = v >> 2; r[4] = (r[4] & ~(3 << 2 * (x & 3))) | (v & 3) << 2 * (x & 3); }
static uint64_t call_remo(uint64_t f, void *x9){ uint64_t r; __asm__ volatile("mov x9, %1\n mov x20, #0x20\n mov x22, #0x22\n mov x23, #0x23\n mov x27, #38\n blr %2\n sub x20, x20, #0x20\n sub x22, x22, #0x22\n sub x23, x23, #0x23\n orr x20, x20, x22\n orr x20, x20, x23\n cbz x20, 1f\n mov x19, #-1\n1: mov %0, x19" : "=r"(r) : "r"(x9), "r"(f) : "x0","x1","x2","x3","x4","x5","x6","x7","x8","x9","x10","x11","x12","x13","x14","x15","x16","x17","x19","x20","x22","x23","x27","x30","memory","cc"); return r; }
static void call_rdi(uint64_t f, uint64_t id){ __asm__ volatile("mov x24, %0\n blr %1" :: "r"(id), "r"(f) : "x8","x24","x30","memory"); }
int main(int c, char **v){
    uint64_t dep = strtoull(v[2], 0, 16), rem = strtoull(v[3], 0, 16); int bad = 0;
    void *code = at(0x180619810, 0x320); FILE *f = fopen(v[1], "rb"); if (fread(code, 1, 0x320, f) != 0x320) return 3;
    at(0x18013f0f0, 64); jump(0x18013f0f0, va); at(0x180b25128, 0x400); *(void **)0x180b253e0 = cf; *(void **)0x180b252b0 = wf; *(void **)0x180b25128 = cl; *(void **)0x180b250d8 = sl; at(0x18133ef00, 8); last = (volatile uint64_t *)0x18133ef00;
    __builtin___clear_cache((char *)code, (char *)code + 0x320); __builtin___clear_cache((char *)0x18013f0f0, (char *)0x18013f100);
    long n = (long)ST * H; frame = malloc(n + 4096); orig = malloc(n);
    // colour picture under the Tetracell filter: value tells the colour, plus the cell number, so every pixel can be checked
    memset(frame, 0xa5, n + 4096);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { int q = (y >> 1 & 1) * 2 + (x >> 1 & 1); int col = q == 1 ? 1 : q == 2 ? 2 : 0; put(frame, x, y, col * 256 + ((x >> 2) * 7 + (y >> 2) * 13) % 16 * 16 + (y & 3) * 4 + (x & 3)); }
    memcpy(orig, frame, n);
    uint8_t img[0x500] = {0}; uint32_t *fm = (uint32_t *)(img + 0xd0); fm[0] = W; fm[1] = H; fm[3] = 9; fm[6] = 10; fm[7] = ST; fm[8] = H; uint32_t sig = 0;
    uint64_t port[9] = {0}; port[1] = (uint64_t)img; port[5] = (uint64_t)&sig; uint32_t en[8] = {0}; en[1] = 1; *(uint64_t **)(en + 4) = port;
#define CHK(t, e) do { int ok = !!(e); printf("%-62s %s\n", t, ok ? "ok" : "BAD"); bad += !ok; } while (0)
    call_rdi(dep, 37); CHK("rdi64: request id is remembered", *last == 37);
    CHK("remo64: frame never comes -> 1.5 s, untouched, registers kept", call_remo(rem, en) == (uint64_t)port && !memcmp(frame, orig, n) && !creates && slept == 299);
    slept = 0; *last = 60; CHK("remo64: id from an older session (60) -> not taken for ready", call_remo(rem, en) == (uint64_t)port && !creates && slept == 299); printf("   slept %d creates %d\n", slept, creates); slept = 0; fm[0] = 4624; CHK("remo64: 4624 wide -> untouched", call_remo(rem, en) == (uint64_t)port && !memcmp(frame, orig, n) && !creates && !slept);
    fm[0] = W; fm[3] = 12; CHK("remo64: not RAW10 -> untouched", call_remo(rem, en) == (uint64_t)port && !memcmp(frame, orig, n) && !creates); fm[3] = 9;
    port[1] = 0; CHK("remo64: no buffer -> returns", call_remo(rem, en) == (uint64_t)port); port[1] = (uint64_t)img; *(uint64_t **)(en + 4) = 0; CHK("remo64: no port -> returns 0", call_remo(rem, en) == 0); *(uint64_t **)(en + 4) = port;
    *last = 36; arrive_at = 52; CHK("remo64: 64 MP frame comes after 260 ms, registers kept", call_remo(rem, en) == (uint64_t)port && slept == 52);
    CHK("  raw frame written before remosaic, size", filecalls_ok && written == n + 0x180);
    long wc = 0, lost = 0, dup = 0; double dist = 0;
    for (int y = 0; y < H; y += 4) for (int x = 0; x < W; x += 4) { unsigned seen = 0, base = get(orig, ST, x, y) & 0xf0; for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) { unsigned p = get(frame, ST, x + i, y + j); int want = !(j & 1) && (i & 1) ? 1 : (j & 1) && !(i & 1) ? 2 : 0; wc += (int)(p >> 8) != want; lost += (p & 0xf0) != base; int sy = p >> 2 & 3, sx = p & 3; seen |= 1u << (sy * 4 + sx); dist += (sy - j) * (sy - j) + (sx - i) * (sx - i); } dup += seen != 0xffff; }
    printf("  mean square shift %.3f pixel\n", dist / W / H); CHK("  every pixel on a place of its colour (GRBG)", !wc); CHK("  every pixel stays in its 4x4 cell, none lost", !lost && !dup);
    long pad = 0; for (int y = 0; y < H; y++) for (int k = W / 4 * 5; k < ST; k++) pad += frame[(long)y * ST + k] != 0xa5; for (int k = 0; k < 4096; k++) pad += frame[n + k] != 0xa5; CHK("  row ends and memory after the frame untouched", !pad);
    memcpy(frame, orig, n); written = 0; CHK("second photo: file exists -> not written, still remosaic", call_remo(rem, en) == (uint64_t)port && !written && creates == 2 && memcmp(frame, orig, n));
    printf("bad %d\n", bad); return bad; }
