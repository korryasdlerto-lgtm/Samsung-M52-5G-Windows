// Runs the new code of library v16 and of the front sensor driver v2 from the signed files.
// usage: test-qsc16 <v15.dll> <v16.dll> <old front.sys> <new front.sys> <new sensor module: ignored>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>
typedef uint32_t u32; typedef uint64_t u64;
static u32 *map(const char *n, u32 len){ FILE *f = fopen(n, "rb"); u32 *p = mmap(0, (len + 0xffff) & ~0xffffu, 7, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); fseek(f, 0x400, 0); if (fread(p, 1, len, f) != len) return 0; fclose(f); return p; }
static u64 tgt(u32 *a){ return (u64)a + ((int32_t)(*a << 6) >> 4); }
#define L(p, va) ((p) + ((va) - 0x180001000) / 4)
#define D(p, va) ((p) + ((va) - 0x140001000) / 4)
int main(int c, char **v){ int bad = 0; if (c < 5) return 2;
    u32 *o = map(v[1], 0xb23600), *n = map(v[2], 0xb23600), *so = map(v[3], 0x11600), *sn = map(v[4], 0x11600); if (!o || !n || !so || !sn) return 2;
    // which instructions differ
    int nd = 0; for (u32 i = 0; i < 0xb23600 / 4; i++) if (o[i] != n[i]){ u64 a = 0x180001000 + 4ull * i; if (a < 0x180619a20 || a >= 0x180619a90){ printf("dll %llx: %08x -> %08x\n", (unsigned long long)a, o[i], n[i]); nd++; } } bad += nd != 4;
    nd = 0; for (u32 i = 0; i < 0x11600 / 4; i++) if (so[i] != sn[i]){ u64 a = 0x140001000 + 4ull * i; if (a < 0x1400124c0){ printf("sys %llx: %08x -> %08x\n", (unsigned long long)a, so[i], sn[i]); nd++; } } bad += nd != 1;
    // 1. full size of the viewfinder. The library's own function is replaced by "str x21, [x1]; ret" = returns mode 0
    static uint8_t node[0x10000]; static uint32_t cur[0x5c], res0[0x5c]; u32 *g = L(n, 0x1803d1038); g[0] = 0xf9000035; g[1] = 0xd65f03c0;
    *L(n, 0x180569260) = 0x52800021; *(L(n, 0x180569260) + 1) = 0xd65f03c0;       // end of EEPROMData: return w1 = 1
    *L(n, 0x180568f68) = 0x52800041; *(L(n, 0x180568f68) + 1) = 0xd65f03c0;       // usual parsing: return w1 = 2
    *D(sn, 0x140009718) = 0xd65f03c0;
    __builtin___clear_cache((char *)n, (char *)n + 0xb23600); __builtin___clear_cache((char *)sn, (char *)sn + 0x11600);
    static const u32 r0s[] = {3264, 4000, 4624, 9248, 0};
    for (int s = 0; s < 2; s++){ u64 f = tgt(L(n, s ? 0x1805b5c1c : 0x1805b5978));
      for (int r = 0; r < 4; r++) for (u32 w = 0; w < 10000; w++){ cur[0x20] = w; res0[0x20] = r0s[r]; *(void **)(node + 0xeba0) = w == 7 ? 0 : cur; *(void **)(node + 0xeba8) = 0;
        { register void *x19 asm("x19") = node; register void *x21 asm("x21") = res0; register u64 x0 asm("x0") = (u64)node, x1 asm("x1") = (u64)node + 0xeba8, x16 asm("x16") = f;
          asm volatile("blr x16" : "+r"(x0), "+r"(x1), "+r"(x16) : "r"(x19), "r"(x21) : "x8", "x9", "x10", "x11", "x12", "x17", "x30", "cc", "memory"); }
        void *want = w >= 5000 && w < 8192 && r0s[r] < w ? (void *)cur : (void *)res0; bad += *(void **)(node + 0xeba8) != want; } }
    // 2. EEPROM: only address 0xA2 skips the parsing
    static uint8_t drv[64]; static u64 eep[8]; eep[2] = (u64)drv; u32 raw = 0;
    for (u32 a = 0; a < 0x400; a++){ *(uint16_t *)(drv + 0x20) = a; register void *x20 asm("x20") = eep; register u64 x16 asm("x16") = tgt(L(n, 0x180568f64)); register u64 x0 asm("x0") = 0; register u32 w1 asm("w1") = 0;
        asm volatile("blr x16" : "+r"(x16), "+r"(x0), "+r"(w1) : "r"(x20) : "x8", "x30", "cc", "memory"); if (w1 == 1) raw = a; bad += w1 != (a == 0xa2 ? 1 : 2) || (a != 0xa2 && x0 != (u64)eep); }
    // 3. driver: only address 0xA2 changes the CCI master, to 3
    static uint8_t ctx[128]; for (u32 a = 0; a < 0x400; a++) for (u32 m = 0; m < 4; m++){ *(u32 *)(ctx + 0x58) = m; *(uint16_t *)(ctx + 0x5c) = a; register void *x24 asm("x24") = ctx; register u64 x16 asm("x16") = tgt(D(sn, 0x140009714)); register u32 w23 asm("w23") = 99;
        asm volatile("blr x16" : "+r"(x16), "+r"(w23) : "r"(x24) : "x8", "x30", "cc", "memory"); bad += w23 != (a == 0xa2 ? 3 : m); }
    printf("raw only for address 0x%x\n%s, %d bad\n", raw, bad ? "BAD" : "ok", bad); return !!bad; }
