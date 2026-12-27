// Runs the real code of the signed main camera driver without a phone: motor init, moves and PowerOff. usage: test-click <old.sys> <new.sys>
// Replaced for the test: kernel imports, log, bus open/close and the register write, which records what would go to the motor.
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>
typedef uint32_t u32; typedef uint64_t u64; typedef uint8_t u8;
#define B 0x140000000ull
#define P(va) ((u32 *)(va))
static struct { u32 r, v, us, at, dt; } w[4096]; static int nw; static u32 us;
static u64 wr(u32 r, u32 v){ if (nw < 4096){ w[nw].r = r & 0xffff; w[nw].v = v & 0xffff; w[nw].us = us; w[nw].at = *(u8 *)0x1400167be; w[nw].dt = *(u8 *)0x1400167bb; nw++; } return 1; }
static u64 stall(u32 t){ us += t; return 0; }
static u64 zero(void){ return 0; } static u64 one(void){ return 1; }
static void jump(u64 va, void *f){ P(va)[0] = 0x58000050; P(va)[1] = 0xd61f0200; *(u64 *)(va + 8) = (u64)f; }   // ldr x16, 8; br x16
static int load(const char *n){ static u8 f[1 << 20]; FILE *h = fopen(n, "rb"); size_t l = fread(f, 1, sizeof f, h); fclose(h); if (l < 4096) return 1;
    memset((void *)B, 0, 0x60000); u32 pe = *(u32 *)(f + 0x3c); int ns = *(uint16_t *)(f + pe + 6); u8 *s = f + pe + 24 + *(uint16_t *)(f + pe + 20);
    for (int i = 0; i < ns; i++, s += 40){ u32 vs = *(u32 *)(s + 8), va = *(u32 *)(s + 12), rs = *(u32 *)(s + 16), ro = *(u32 *)(s + 20); memcpy((void *)(B + va), f + ro, rs < vs ? rs : vs); }
    for (u64 a = 0x140013000; a < 0x140013400; a += 8) *(u64 *)a = (u64)zero;
    *(u64 *)0x140013000 = (u64)stall;
    jump(0x14000a7b8, wr); jump(0x14000b248, one); jump(0x14000b2b0, one); jump(0x14000b140, one); jump(0x140003af0, zero); jump(0x140004128, zero); jump(0x140005608, zero);
    __builtin___clear_cache((char *)B, (char *)B + 0x60000); return 0; }
static u8 cx[8192] __attribute__((aligned(16))), cmd[1024]; static u64 pkt[2];
static void add(int dt, int n, const u32 *rv){ u8 *p = cmd + pkt[1]; memset(p, 0, 8); *(uint16_t *)p = n; p[2] = 3; p[4] = dt; p[5] = 1; memcpy(p + 8, rv, 8 * n); pkt[1] += 8 * (n + 1); }
static void begin(void){ pkt[0] = (u64)cmd; pkt[1] = 0; }
static u32 sub(void){ return ((u32 (*)(void *, void *))0x140007f88)(cx + 0x40, pkt); }
static u32 init(void){ begin(); add(1, 4, (u32[]){2, 1, 2, 0, 6, 0x60, 7, 5}); add(2, 4, (u32[]){3, 0xaf, 3, 0xfa, 3, 0x118, 3, 0x12b}); add(1, 1, (u32[]){2, 2});
    *(void **)(cx + 256) = pkt; u32 t = P(0x140007848)[0]; u64 f = 0x140007848 + ((int32_t)(t << 6) >> 4);     // the call at 0x140007848 as patched
    register void *x19 asm("x19") = cx; register u64 x0 asm("x0") = (u64)cx + 0x40, x1 asm("x1") = (u64)pkt, x16 asm("x16") = f;
    asm volatile("blr x16" : "+r"(x0), "+r"(x1), "+r"(x16) : "r"(x19) : "x2","x3","x4","x5","x6","x7","x8","x9","x10","x11","x12","x13","x14","x15","x17","x30","cc","memory");
    if (!(u32)x0) *(u32 *)(cx + 196) = 1; return x0; }
static void move(u32 v, int bytes){ begin(); if (bytes) add(1, 2, (u32[]){3, v >> 8, 4, v & 255}); else add(2, 1, (u32[]){3, v}); sub(); }
static void on(void){ memset(cx, 0, sizeof cx); *(u32 *)(cx + 176) = 2; *(u32 *)(cx + 0x40) = 1; cx[0x44] = 0xc; *(u32 *)(cx + 0x48) = 400; nw = 0; us = 0; }
static void off(void){ nw = 0; us = 0; ((u64 (*)(void *))0x140005940)(cx); }
int main(int c, char **v){ int bad = 0; if (c < 3) return 2;
    if (mmap((void *)B, 0x60000, 7, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) != (void *)B) return 2;
    for (int nu = 0; nu < 2; nu++){ if (load(v[1 + nu])) return 2;
        on(); init(); int first = nw; move(369, 0); init(); int second = nw - first - 1; off(); printf("%s: first init %d writes, second init %d, power off %d\n", nu ? "new" : "old", first, second, nw);
        bad += first != 9 || second != (nu ? 0 : 9) || (!nu && nw) || *(u32 *)(cx + 196) || *(u32 *)(cx + 176);
        if (!nu) continue;
        bad += init() != 0;                                                     // init works again after power off
        for (int by = 0; by < 2; by++) for (u32 p = 0; p < 1024; p++){ on(); init(); move(p, by); off(); u32 last = p; int b = nw != (int)(p + 11) / 12;
            for (int i = 0; i < nw; i++){ b |= w[i].r != 3 || w[i].at != 1 || w[i].dt != 2 || w[i].v >= last || last - w[i].v > 12 || w[i].us != 3000u * i; last = w[i].v; }
            b |= last != 0 || us != 3000u * nw; if (b && bad < 5) printf("BAD pos %u bytes %d: %d writes, last %u, %u us\n", p, by, nw, last, us); bad += b; if (p == 369 && !by) printf("park from 369: %d steps, %u ms\n", nw, us / 1000); }
        on(); init(); move(300, 0); begin(); u8 *q = cmd; memset(q, 0, 16); q[0] = 1; q[2] = 3; q[4] = 2; q[5] = 2; *(u32 *)(q + 8) = 3; *(u32 *)(q + 12) = 7; pkt[1] = 16; sub(); off(); bad += nw != 25;   // sensor register 3 is not the motor
        on(); off(); bad += nw != 0;                                            // motor never initialised: nothing sent
    }
    printf("%s, %d bad\n", bad ? "BAD" : "ok", bad); return !!bad; }
