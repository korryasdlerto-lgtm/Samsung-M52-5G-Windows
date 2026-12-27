// Runs the real start-up code of qccamavs7280.sys that builds the format lists (0x14000bfc8) and prints every list entry.
// usage: test64-list <driver.sys>   (qemu-aarch64); compare the output of two driver files with diff
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <sys/mman.h>
typedef uint8_t u8; typedef uint32_t u32; typedef uint64_t u64;
int main(int c, char **v){
    static u8 f[600000]; FILE *h = fopen(v[1], "rb"); if (!h) return 2; fread(f, 1, sizeof f, h);
    u8 *I = mmap((void *)0x140000000, 0xa2000, 7, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0); if (I == MAP_FAILED) return 9;
    u32 p = *(u32 *)(f + 60), n = *(uint16_t *)(f + p + 6), s = p + 24 + *(uint16_t *)(f + p + 20);
    for (u32 i = 0; i < n; i++) { u32 *q = (u32 *)(f + s + 40 * i + 8); memcpy(I + q[1], f + q[3], q[2] < q[0] ? q[2] : q[0]); }
    __builtin___clear_cache((char *)I, (char *)I + 0xa2000);
    ((void (*)(void))0x14000bfc8)();
    static const struct { const char *n; u32 va, cnt; } T[] = {{"rear", 0x337e0, 78}, {"set1", 0x33570, 77}, {"set3", 0x329b0, 71}, {"front", 0x350c0, 29}};
    for (int t = 0; t < 4; t++) for (u32 i = 0; i < T[t].cnt; i++) { u64 a = *(u64 *)(I + T[t].va + 8 * i); if (a < 0x140000000 || a >= 0x1400a1ec0) { printf("%s %u -\n", T[t].n, i); continue; }
        u8 *d = (u8 *)a; u32 *w = (u32 *)d; u64 sum = 0; for (int k = 0; k < 80; k++) sum = sum * 1000003 + w[k];
        printf("%s %u len %u  %ux%u  interval %llu  bits %u  bitmap %ux%u %.4s size %u  sum %016llx\n", T[t].n, i, w[0], w[25], w[26], *(unsigned long long *)(d + 184), w[50], w[71], w[72], (char *)(w + 74), w[75], (unsigned long long)sum); }
    return 0; }
