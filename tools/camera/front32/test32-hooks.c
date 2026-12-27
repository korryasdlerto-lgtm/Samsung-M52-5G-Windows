// Size rules of library v15 against v14, run from the DLL files. usage: test32-hooks <v14> <v15>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>
typedef uint32_t u32; typedef uint64_t u64;
static u32 *map(const char *n, u64 at[3]){ FILE *f = fopen(n, "rb"); u32 *p = mmap(0, 0xb24000, 7, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); fseek(f, 0x400, 0); if (fread(p, 1, 0xb23600, f) != 0xb23600) return 0; fclose(f);
    u64 h[3] = {0x18014d518, 0x1804d18a0, 0x180149700}; for (int i = 0; i < 3; i++) at[i] = (u64)p + (h[i] - 0x180001000);
    p[(0x180149704 - 0x180001000) / 4] = 0xd65f03c0;                          // the format hook jumps back here: return to the test
    __builtin___clear_cache((char *)p, (char *)p + 0xb23600); return p; }
static u64 tgt(u64 a){ int32_t w = *(int32_t *)a; return a + ((int32_t)((u32)w << 6) >> 4); }
int main(int c, char **v){ u64 a[2][3]; if (c < 3 || !map(v[1], a[0]) || !map(v[2], a[1])) return 2; static uint8_t o[0x1000]; int bad = 0;
    for (u32 w = 0; w < 10000; w++){ u64 r[2][4];
        for (int k = 0; k < 2; k++){ *(u32 *)(o + 0x2a8) = w; *(u32 *)(o + 0x9c) = w; *(u32 *)(o + 0xa0) = w * 3 / 4; *(u32 *)(o + 0x900) = 3264; *(u32 *)(o + 0x904) = 2448;
            { register u64 x19 asm("x19") = 0, x16 asm("x16") = tgt(a[k][0]); register void *x23 asm("x23") = o; asm volatile("blr x16" : "+r"(x19), "+r"(x16) : "r"(x23) : "x8", "x9", "x30", "cc", "memory"); r[k][0] = x19; }
            { register void *x19 asm("x19") = o; register u64 x16 asm("x16") = tgt(a[k][1]); register u32 w15 asm("w15") = 0; asm volatile("blr x16" : "+r"(x16), "+r"(w15) : "r"(x19) : "x9", "x10", "x30", "cc", "memory"); r[k][1] = w15; r[k][3] = *(u64 *)(o + 0x900); }
            { register u64 x16 asm("x16") = tgt(a[k][2]); register u32 w12 asm("w12") = w, w8 asm("w8") = 0; asm volatile("blr x16" : "+r"(x16), "+r"(w8) : "r"(w12) : "x30", "cc"); r[k][2] = w8; } }
        int same = !memcmp(r[0], r[1], sizeof r[0]);
        if (w < 5000 || w >= 8192) bad += !same; else bad += r[1][0] != 8 || r[1][1] != w || r[1][2] != 22 || (u32)(r[1][3] >> 32) != w * 3 / 4;
        if (w == 3264 || w == 4624 || w == 6528 || w == 9248) printf("%u: buffers %llu, full width %llu, format %llu, same as v14: %s\n", w, (unsigned long long)r[1][0], (unsigned long long)r[1][1], (unsigned long long)r[1][2], same ? "yes" : "no"); }
    printf("%s, %d bad\n", bad ? "BAD" : "ok", bad); return !!bad; }
