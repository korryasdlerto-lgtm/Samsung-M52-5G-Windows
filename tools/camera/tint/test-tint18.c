// Runs the real code of the signed library (v17 and v18) without a phone: LSC34Setting (0x180647340) -> TintlessAlgoProcess -> the tint algorithm.
// The tuning numbers and the statistics are made up. usage: test-tint18 <v17.dll> <v18.dll>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <sys/mman.h>
typedef uint32_t u32; typedef uint64_t u64; typedef uint8_t u8;
static u64 zero(void){ return 0; } static void *mal(u64 n){ return calloc(1, n + 64); } static u64 one(void){ return 1; }
static int fails; static void lg(u32 lvl, u32 a, char *f, void *p, void *q, void *r, u32 v){ if (strstr(f, "Failed")){ fails++; } (void)lvl; (void)a; (void)p; (void)q; (void)r; (void)v; }
static void jump(u64 va, void *f){ ((u32 *)va)[0] = 0x58000050; ((u32 *)va)[1] = 0xd61f0200; *(u64 *)(va + 8) = (u64)f; }
static void load(const char *n){ FILE *h = fopen(n, "rb"); fseek(h, 0, 2); long l = ftell(h); rewind(h); u8 *f = malloc(l); if (fread(f, 1, l, h) != (size_t)l) exit(2); fclose(h); u64 base = 0x180000000;
    if (mmap((void *)base, 0x1380000, 7, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) != (void *)base) exit(2);
    u32 pe = *(u32 *)(f + 0x3c); int ns = *(uint16_t *)(f + pe + 6); u8 *s = f + pe + 24 + *(uint16_t *)(f + pe + 20);
    for (int i = 0; i < ns; i++, s += 40){ u32 vs = *(u32 *)(s + 8), va = *(u32 *)(s + 12), rs = *(u32 *)(s + 16), ro = *(u32 *)(s + 20); memcpy((void *)(base + va), f + ro, rs < vs ? rs : vs); } free(f);
    *(u32 *)0x180001c70 = 0xd65f03c0; *(u64 *)0x180b25778 = (u64)zero;              // stack probe and call guard
    jump(0x18076c190, mal); jump(0x18000d528, lg); jump(0x1807ab128, zero); jump(0x18004f898, zero); __builtin___clear_cache((char *)base, (char *)base + 0x1380000); }
static float in[4][221], out[2][4][221], tun[24]; static u8 cfg[0x70], cfg0[0x70]; static u32 regs[0x1d00 / 4]; static u8 *st;
static u8 seen[0x70]; static void *wr0;
// one photo: full frame w x h, offset, zone size z; result = ratios of the new table to the old one, 4 colours. returns 1 if the algorithm gave a table
static int run(u32 w, u32 h, u32 ox, u32 oy, u32 zw, u32 zh, u32 filt, void *wrap, float o[4][221]){
    static float mesh[4 * 221]; memcpy(mesh, in, sizeof mesh); static u8 inp[0x100]; memset(inp, 0, sizeof inp); static u8 com[64]; static u64 alg[4]; static struct { u32 ok; float *p[4]; } ra;
    static float rt[4][221]; memset(rt, 0, sizeof rt); ra.ok = 0; for (int i = 0; i < 4; i++) ra.p[i] = rt[i]; memset(cfg, 0, sizeof cfg); memset(regs, 0, sizeof regs);
    *(uint16_t *)(com + 4) = 1; alg[0] = 0x1806fbb80; alg[2] = (u64)wrap; u32 *q = (u32 *)inp;
    q[0x14 / 4] = w; q[0x18 / 4] = h; q[0x1c / 4] = w; q[0x20 / 4] = h; q[0x24 / 4] = ox; q[0x28 / 4] = oy; q[0x2c / 4] = 1;
    *(u64 *)(inp + 0x98) = (u64)st; *(u64 *)(inp + 0xa0) = (u64)cfg; *(u64 *)(inp + 0xa8) = (u64)st; *(u64 *)(inp + 0xb0) = (u64)alg; q[0xc0 / 4] = 1; *(u64 *)(inp + 0xc8) = (u64)&ra;
    u32 *c = (u32 *)cfg; c[7] = w; c[8] = h; c[9] = zw; c[10] = zh; c[11] = 32; c[12] = 24; c[13] = 0; c[18] = 14; cfg[0x6c] = filt;
    ((u32 (*)(void *, void *, void *, void *, void *))0x180647340)(inp, mesh, com, tun, regs); memcpy(o, rt, sizeof rt); return ra.ok; }
static void scene(int k, u32 zone, u32 seed){ srand(seed); u32 *s = (u32 *)st; memset(st, 0, 0x1c + 768 * 24 + 64); s[1] = 768; for (int i = 3; i < 7; i++) s[i] = 16383; u32 n = zone * zone / 4;
    for (int y = 0; y < 24; y++) for (int x = 0; x < 32; x++){ double u = (x - 15.5) / 16, v = (y - 11.5) / 16, r = (u * u + v * v) / 1.6, L = 1 / (1 + 1.2 * r), R = 0.9, B = 0.9;
        if (k & 1){ R *= 1 + 0.27 * r; B *= 1 + 0.19 * r; } double base = 2500; if (k & 2) base *= 1 + 0.5 * sin(x * 0.9 + seed) * cos(y * 0.7); if (k & 4) base *= 0.9 + 0.2 * (rand() % 1000) / 1000.;
        u8 *e = st + 0x1c + (y * 32 + x) * 24; u32 *p = (u32 *)e; uint16_t *t = (uint16_t *)(e + 16); p[0] = n * base * L * R; p[1] = n * base * L * B; p[2] = p[3] = n * base * L; for (int i = 0; i < 4; i++) t[i] = n; } }
int main(int c, char **v){ int bad = 0; if (c < 3) return 2; st = calloc(1, 65536); (void)one;
    for (int y = 0; y < 13; y++) for (int x = 0; x < 17; x++){ double u = (x - 8) / 8., w = (y - 6) / 8., r = (u * u + w * w) / 1.6; for (int i = 0; i < 4; i++) in[i][y * 17 + x] = 1 + 1.2 * r; }
    tun[0] = 10; for (int i = 1; i <= 15; i++) tun[i] = 16; tun[16] = tun[17] = 4; tun[18] = tun[19] = tun[20] = 1; static float a[4][221], b[4][221]; int ok[2][3]; double worst = 0;
    for (int ver = 0; ver < 2; ver++){ load(v[1 + ver]);
      for (int k = 0; k < 8; k++){ scene(k, 144, k + 7); fails = 0; int n = run(4624, 3468, 0, 0, 144, 144, 0, calloc(1, 0x2000), a); int f0 = fails; fails = 0; void *w = calloc(1, 0x2000); int p = run(9248, 6936, 0, 0, 144, 144, 0, w, b); int f1 = fails;
        u32 *g = (u32 *)cfg; bad += g[7] != 9248 || g[8] != 6936;                                      // the caller's settings must not change
        double d = 0, m = 0; for (int i = 0; i < 4; i++) for (int j = 0; j < 221; j++){ d = fmax(d, fabs(a[i][j] - b[i][j])); m = fmax(m, fabs(a[i][j] - 1)); if (!isfinite(b[i][j])) bad++; }
        printf("v%d scene %d: normal ok=%d (log %d) change up to %.3f | 9248 ok=%d (log %d)", 17 + ver, k, n, f0, m, p, f1); if (p) printf(" R centre %.3f corner %.3f, normal R %.3f %.3f, differ %.4f", b[0][110], b[0][0], a[0][110], a[0][0], d); puts("");
        bad += n != 1 || p != ver; if (ver) worst = fmax(worst, d); if (ver){ static float r2[4][221]; int p2 = run(9248, 6936, 0, 0, 144, 144, 0, w, r2); bad += !p2 || memcmp(r2, b, sizeof b); } // second photo, same session
        if (!ver) memcpy(out[0], a, sizeof a); }
      static const u32 sz[5][3] = {{9248, 6936, 288}, {6528, 4896, 204}, {6528, 4896, 102}, {3264, 2448, 102}, {4624, 2604, 108}}; static float z[2][5][4][221]; static int zo[2][5];   // sizes that must not change: zones in full pixels, front, video
      for (int i = 0; i < 5; i++){ scene(1, sz[i][2], 5); zo[ver][i] = run(sz[i][0], sz[i][1], 0, 0, sz[i][2], sz[i][2], 0, calloc(1, 0x2000), z[ver][i]); if (ver){ int q = zo[0][i] != zo[1][i] || memcmp(z[0][i], z[1][i], sizeof z[0][i]); bad += q; printf("%ux%u zone %u: ok=%d in both, %s\n", sz[i][0], sz[i][1], sz[i][2], zo[1][i], q ? "CHANGED" : "same"); } }
      scene(1, 144, 3); ok[ver][0] = run(4624, 3468, 0, 0, 144, 144, 0, calloc(1, 0x2000), out[ver]); }
    bad += memcmp(out[0], out[1], sizeof out[0]) != 0; printf("normal size identical in v17 and v18: %s\n", memcmp(out[0], out[1], sizeof out[0]) ? "NO" : "yes");
    printf("largest difference 9248 against normal: %.4f\n%s, %d bad\n", worst, bad ? "BAD" : "ok", bad); (void)ok; (void)cfg0; (void)seen; (void)wr0; return !!bad; }
