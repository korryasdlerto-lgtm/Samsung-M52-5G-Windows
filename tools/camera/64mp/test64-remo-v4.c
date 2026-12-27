// Runs rdi64, remo64, sub64, full64 and the thread (v6) of mft64.bin at their real addresses with stand-ins for the Windows calls.
// usage: test64-remo <mft64.bin> <va rdi64> <va remo64> <va sub64> <va full64>   (qemu-aarch64)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <sys/mman.h>
#include <time.h>
enum { W = 9248, H = 6936, ST = 11568 };
static volatile long written; static volatile int creates; static uint8_t *frame, *orig; static int filecalls_ok = 1;
static void *va(void *i, unsigned p, unsigned f){ return frame; }
static int nofile;
static void *cf(void *n, unsigned a, unsigned s, void *x, unsigned d, unsigned fl, void *t){ creates++; uint16_t *w = n; for (; *w; w++) putchar(*w); puts(""); return d == 2 && a == 0x40000000 ? (nofile ? (void *)-1 : (void *)77) : 0; }
static volatile uint64_t status[16];
static int wf(void *h, void *p, unsigned n, unsigned *o, void *z){ if (h != (void *)77) filecalls_ok = 0; if (n > 1000) { long k = (uint8_t *)p - frame; if (k != 3468L * ST || n != 64 * ST) filecalls_ok = 0; if (!written && memcmp(p, orig + k, n)) filecalls_ok = 0; if (written && !memcmp(p, orig + k, n)) filecalls_ok = 0; } else memcpy((void *)status, p, n);
  written += n; *o = n; return 1; }
static volatile int slept, arrive_at = -1; static volatile uint64_t *last;
static void sl(unsigned ms){ if (++slept == arrive_at) *last = 38; if (ms != 5) slept = -9999; }
static int closed; static int cl(void *h){ if (h == (void *)88) { closed++; return 1; } if (h != (void *)77) filecalls_ok = 0; return 1; }
static void *at(uint64_t a, size_t n){ void *p = mmap((void *)(a & ~4095ULL), n + 8192, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0); if (p == MAP_FAILED) { perror("mmap"); exit(9); } return (void *)a; }
static void jump(uint64_t a, void *f){ uint32_t *p = (uint32_t *)a; p[0] = 0x58000050; p[1] = 0xd61f0200; memcpy(p + 2, &f, 8); }
static unsigned get(uint8_t *b, long st, int x, int y){ uint8_t *r = b + (long)y * st + x / 4 * 5; return r[x & 3] << 2 | (r[4] >> 2 * (x & 3) & 3); }
static void put(uint8_t *b, int x, int y, unsigned v){ uint8_t *r = b + (long)y * ST + x / 4 * 5; r[x & 3] = v >> 2; r[4] = (r[4] & ~(3 << 2 * (x & 3))) | (v & 3) << 2 * (x & 3); }
static uint64_t call_remo(uint64_t f, void *x9){ uint64_t r; __asm__ volatile("mov x9, %1\n mov x20, #0x20\n mov x22, #0x22\n mov x23, #0x23\n mov x27, #38\n blr %2\n sub x20, x20, #0x20\n sub x22, x22, #0x22\n sub x23, x23, #0x23\n orr x20, x20, x22\n orr x20, x20, x23\n cbz x20, 1f\n mov x19, #-1\n1: mov %0, x19" : "=r"(r) : "r"(x9), "r"(f) : "x0","x1","x2","x3","x4","x5","x6","x7","x8","x9","x10","x11","x12","x13","x14","x15","x16","x17","x19","x20","x22","x23","x27","x30","memory","cc"); return r; }
static void call_rdi(uint64_t f, uint64_t id){ __asm__ volatile("mov x24, %0\n blr %1" :: "r"(id), "r"(f) : "x8","x24","x30","memory"); }
static int allocs, frees, noalloc, affs; static void *vall(void *a, uint64_t n, unsigned k, unsigned p){ if (noalloc) return 0; allocs++; if (n != (16 << 20) + 4 * ST || k != 0x3000 || p != 4) filecalls_ok = 0; uint8_t *q = calloc(1, n + 64); memset(q + n, 0x5a, 64); return q; }
static int vfre(void *a, uint64_t n, unsigned k){ frees++; for (int i = 0; i < 64; i++) if (((uint8_t *)a)[(16 << 20) + 4 * ST + i] != 0x5a) filecalls_ok = 0; if (n || k != 0x8000) filecalls_ok = 0; free(a); return 1; }
static uint64_t aff(void *h, uint64_t m){ affs += h == (void *)-2L && m == 0x80; return 1; }
// thread: started at once or later, like on the phone
static uint32_t (*tf)(void *); static void *ta; static int threads, nothread; static void *ct(void *s, uint64_t z, uint32_t (*f)(void *), void *a, unsigned fl, void *id){ if (nothread) return 0; threads++; tf = f; ta = a; return (void *)88; }
static volatile int submits; static uint64_t sa[4]; static int moved; static uint32_t csl(uint64_t a, uint64_t b, uint64_t c, uint64_t d){ submits++; sa[0] = a; sa[1] = b; sa[2] = c; sa[3] = d; moved = memcmp(frame, orig, (size_t)ST * H) != 0; return 5; }
static uint64_t call_sub(uint64_t f, uint64_t id){ register uint64_t x0 __asm__("x0") = 0x11, x1 __asm__("x1") = 0x12, x2 __asm__("x2") = 0x13, x3 __asm__("x3") = 0x14; __asm__ volatile("mov x27, %4\n blr %5" : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3) : "r"(id), "r"(f) : "x4","x5","x6","x7","x8","x9","x10","x11","x12","x13","x14","x15","x16","x17","x27","x30","memory","cc"); return x0; }
static uint32_t call_full(uint64_t f, void *d){ uint32_t r; __asm__ volatile("mov x19, %1\n mov x8, #0x77\n mov x13, #0x78\n mov x14, #0x79\n mov x12, #0x7a\n blr %2\n mov %w0, w15\n sub x8, x8, #0x77\n sub x13, x13, #0x78\n sub x14, x14, #0x79\n sub x12, x12, #0x7a\n orr x8, x8, x13\n orr x14, x14, x12\n orr x8, x8, x14\n cbz x8, 1f\n mov %w0, #-1\n1:" : "=&r"(r) : "r"(d), "r"(f) : "x8","x9","x10","x12","x13","x14","x15","x19","x30","memory","cc"); return r; }
int main(int c, char **v){
    uint64_t rdi = strtoull(v[2], 0, 16), rem = strtoull(v[3], 0, 16), sub = strtoull(v[4], 0, 16), ful = strtoull(v[5], 0, 16); int bad = 0;
    void *code = at(0x180619810, 0xdf0); FILE *f = fopen(v[1], "rb"); if (fread(code, 1, 0xdf0, f) != 0xdf0) return 3;
    at(0x18013f0f0, 64); jump(0x18013f0f0, va); at(0x1800a23f0, 64); jump(0x1800a23f0, csl); at(0x180b250d8, 0x400); *(void **)0x180b253e0 = cf; *(void **)0x180b252b0 = wf; *(void **)0x180b25128 = cl; *(void **)0x180b250d8 = sl; *(void **)0x180b25468 = ct; at(0x18133ef00, 0x60); last = (volatile uint64_t *)0x18133ef00;
    *(void **)0x180b250e0 = vall; *(void **)0x180b25098 = vfre; *(void **)0x180b25570 = aff;
    __builtin___clear_cache((char *)code, (char *)code + 0xdf0); __builtin___clear_cache((char *)0x18013f0f0, (char *)0x18013f100); __builtin___clear_cache((char *)0x1800a23f0, (char *)0x1800a2400);
    long n = (long)ST * H; frame = malloc(n + 4096); orig = malloc(n);
    // colour picture under the Tetracell filter: value tells the colour, plus the cell number, so every pixel can be checked
    memset(frame, 0xa5, n + 4096);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { int q = (y >> 1 & 1) * 2 + (x >> 1 & 1); int col = q == 1 ? 1 : q == 2 ? 2 : 0; put(frame, x, y, col * 256 + ((x >> 2) * 7 + (y >> 2) * 13) % 16 * 16 + (y & 3) * 4 + (x & 3)); }
    memcpy(orig, frame, n);
    uint8_t img[0x500] = {0}; uint32_t *fm = (uint32_t *)(img + 0xd0); fm[0] = W; fm[1] = H; fm[3] = 9; fm[6] = 10; fm[7] = ST; fm[8] = H; uint32_t sig = 0;
    uint64_t port[9] = {0}; port[1] = (uint64_t)img; port[5] = (uint64_t)&sig; uint32_t en[8] = {0}; en[1] = 1; *(uint64_t **)(en + 4) = port;
#define CHK(t, e) do { int ok = !!(e); printf("%-62s %s\n", t, ok ? "ok" : "BAD"); bad += !ok; } while (0)
    volatile uint32_t *busy = (void *)0x18133ef50;
    call_rdi(rdi, 36); CHK("rdi64: request id is remembered", *last == 36);
    CHK("ordinary photo: sent at once, same arguments, same answer", call_sub(sub, 38) == 5 && submits == 1 && sa[0] == 0x11 && sa[1] == 0x12 && sa[2] == 0x13 && sa[3] == 0x14 && !threads);
    fm[0] = 4624; CHK("remo64: 4624 wide -> nothing remembered", call_remo(rem, en) == (uint64_t)port && call_sub(sub, 38) == 5 && !threads); fm[0] = W;
    fm[3] = 12; CHK("remo64: not RAW10 -> nothing remembered", call_remo(rem, en) == (uint64_t)port && call_sub(sub, 38) == 5 && !threads); fm[3] = 9;
    port[1] = 0; CHK("remo64: no buffer", call_remo(rem, en) == (uint64_t)port); port[1] = (uint64_t)img; *(uint64_t **)(en + 4) = 0; CHK("remo64: no port", call_remo(rem, en) == 0); *(uint64_t **)(en + 4) = port;
    CHK("remembered frame of another request -> ordinary way", call_remo(rem, en) == (uint64_t)port && call_sub(sub, 39) == 5 && !threads);
    submits = 0; CHK("64 MP photo: thread started, nothing sent yet, answer 0", call_remo(rem, en) == (uint64_t)port && call_sub(sub, 38) == 0 && threads == 1 && !submits && closed == 1 && (uint64_t)tf == 0x180619b30);
    CHK("second photo while the job is being taken -> ordinary way", *busy == 1 && call_remo(rem, en) == (uint64_t)port && call_sub(sub, 38) == 5 && threads == 1); submits = 0; memset(sa, 0, sizeof sa);
    arrive_at = 52; slept = 0; written = 0; uint32_t rc = tf(ta);
    CHK("thread: waited 260 ms, then remosaic, then sent once", !rc && slept == 52 && submits == 1 && moved && sa[0] == 0x11 && sa[1] == 0x12 && sa[2] == 0x13 && sa[3] == 0x14 && !*busy);
    CHK("  trace file: 64 rows before, 64 after, 16 numbers", filecalls_ok && written == 2 * 64 * ST + 128 && status[0] == 0x3436 && status[1] == 38 && status[5] == 52 && status[6] == 38 && status[7] == ((uint64_t)W << 32 | H) && status[8] == ST && status[9] == (uint64_t)frame && status[13] == 5);
    long wc = 0, lost = 0, dup = 0; double dist = 0;
    for (int y = 0; y < H; y += 4) for (int x = 0; x < W; x += 4) { unsigned seen = 0, base = get(orig, ST, x, y) & 0xf0; for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) { unsigned p = get(frame, ST, x + i, y + j); int want = !(j & 1) && (i & 1) ? 1 : (j & 1) && !(i & 1) ? 2 : 0; wc += (int)(p >> 8) != want; lost += (p & 0xf0) != base; int sy = p >> 2 & 3, sx = p & 3; seen |= 1u << (sy * 4 + sx); dist += (sy - j) * (sy - j) + (sx - i) * (sx - i); } dup += seen != 0xffff; }
    printf("  mean square shift %.3f pixel\n", dist / W / H); CHK("  every pixel on a place of its colour (GRBG)", !wc); CHK("  every pixel stays in its 4x4 cell, none lost", !lost && !dup);
    long pad = 0; for (int y = 0; y < H; y++) for (int k = W / 4 * 5; k < ST; k++) pad += frame[(long)y * ST + k] != 0xa5; for (int k = 0; k < 4096; k++) pad += frame[n + k] != 0xa5; CHK("  row ends and memory after the frame untouched", !pad);
    memcpy(frame, orig, n); slept = 0; arrive_at = -1; *last = 60; submits = 0; call_remo(rem, en); call_sub(sub, 38); tf(ta); CHK("frame never comes (old id 60): sent after 1.5 s, picture untouched", slept == 300 && submits == 1 && !moved && threads == 2);
    *last = 40; nofile = 1; slept = 0; submits = 0; call_remo(rem, en); call_sub(sub, 38); tf(ta); CHK("frame already there, no trace file: remosaic and sent", !slept && submits == 1 && moved && threads == 3);
    noalloc = 1; submits = 0; call_remo(rem, en); call_sub(sub, 38); tf(ta); CHK("no memory for the thread: still sent once", submits == 1); noalloc = 0; CHK("work memory: taken and given back, no write past its end, one core", allocs == frees && allocs >= 2 && affs == 4 && filecalls_ok);
    nothread = 1; submits = 0; call_remo(rem, en); CHK("thread cannot be started -> ordinary way, not stuck", call_sub(sub, 38) == 5 && submits == 1 && !*busy);
    uint32_t d[0x300] = {0}; d[0x9c / 4] = 4624; d[0xa0 / 4] = 3468; d[0x900 / 4] = 4624; d[0x904 / 4] = 3468; CHK("full64: ordinary mode unchanged", call_full(ful, d) == 4624 && d[0x900 / 4] == 4624 && d[0x904 / 4] == 3468);
    d[0x9c / 4] = W; d[0xa0 / 4] = H; CHK("full64: 64 MP mode -> full size 9248x6936", call_full(ful, d) == W && d[0x900 / 4] == W && d[0x904 / 4] == H);
    printf("bad %d\n", bad); return bad; }
