// Runs the real CapturePipe::ConfigureBPSDevice (0x180149678) of the DLL under qemu-aarch64 and prints the image format of the develop outputs. usage: test64-fmt <dll>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <sys/mman.h>
typedef uint8_t u8; typedef uint32_t u32; typedef uint64_t u64;
static u8 *ctx; static void *sCtx(void){ return ctx; }
int main(int c, char **v){
    FILE *f = fopen(v[1], "rb"); if (c < 2 || !f) return 2; static const struct { u64 va, off, n; } S[] = {{0x180001000, 0x400, 0xb23600}, {0x180b25000, 0xb23a00, 0x491600}, {0x180fb7000, 0xfb5000, 0x73a00}};
    if (mmap((void *)0x180000000, 0x1200000, 7, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) != (void *)0x180000000) return 3;
    for (int i = 0; i < 3; i++){ fseek(f, S[i].off, 0); if (fread((void *)S[i].va, 1, S[i].n, f) != S[i].n) return 4; }
    ctx = calloc(1, 0x100000); void *t = sCtx; u32 j[2] = {0x58000050, 0xd61f0200}; memcpy((void *)0x1803be080, j, 8); memcpy((void *)0x1803be088, &t, 8); *(u32 *)0x180fb98bc = 1;   // log off
    *(u32 *)(ctx + 0xd8000 + 0x2100) = 1; *(u32 *)(ctx + 0xd8000 + 0x210c) = 32; *(u32 *)(ctx + 0xd8000 + 0x2104) = 64; *(u32 *)(ctx + 0xd8000 + 0x2108) = 32;
    __builtin___clear_cache((char *)0x180001000, (char *)0x180b24600);
    u32 M[][2] = {{9248, 6936}, {4624, 3468}, {4624, 2604}, {4000, 3000}, {4208, 3120}, {3264, 2448}, {2592, 1944}};
    for (int k = 0; k < 7; k++){ u8 *p = calloc(1, 0x200000); *(u32 *)(p + 0x25c) = 1; *(u32 *)(p + 0x260) = 8; *(u32 *)(p + 0x2a8) = M[k][0]; *(u32 *)(p + 0x2ac) = M[k][1]; *(u32 *)(p + 0x2b4) = 9; *(u32 *)(p + 0x2c0) = 10;
        int rc = ((int (*)(void *))0x180149678)(p); printf("%ux%u rc %x\n", M[k][0], M[k][1], rc);
        for (int i = 0; i < 4; i++){ u8 *m = p + 0xf1f0 + i * 0x2d8; u32 *w = (u32 *)m; printf("  port %u: %ux%u format %u | stride %u lines %u size %llu | stride %u lines %u size %llu | ubwc %u\n", *(u32 *)(p + 0xf1a8 + i * 0x2d8), w[0], w[1], w[3], w[8], w[9], (unsigned long long)*(u64 *)(m + 0x38), w[18], w[19], (unsigned long long)*(u64 *)(m + 0x60), w[0xe0 / 4]); }
        free(p); }
    return 0; }
