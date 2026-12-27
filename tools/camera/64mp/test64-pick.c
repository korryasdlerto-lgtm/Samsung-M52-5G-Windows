// Runs the real CamX functions of the DLL under qemu-aarch64: SensorPickMode::GetModeIndex (0x1801b7368) and IFEUtils::CalculatePixelClockRate (0x1805c3bc8).
// usage: test64-pick <dll>. The first lines must repeat what the ETW trace of 25.12.2026 22:02 shows.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <sys/mman.h>
typedef uint8_t u8; typedef uint32_t u32; typedef uint64_t u64;
static u8 *ctx; static void *sCtx(void){ return ctx; }
static struct { u32 w, h; double fps; u32 hb, vb; } M[] = {{4624, 3468, 30.01, 2770, 121}, {4624, 2604, 30.0, 4994, 156}, {9248, 6936, 10.01, 1984, 151}};
int main(int c, char **v){
    FILE *f = fopen(v[1], "rb"); if (c < 2 || !f) return 2; static const struct { u64 va, off, n; } S[] = {{0x180001000, 0x400, 0xb23600}, {0x180b25000, 0xb23a00, 0x491600}, {0x180fb7000, 0xfb5000, 0x73a00}};
    if (mmap((void *)0x180000000, 0x1200000, 7, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) != (void *)0x180000000) return 3;
    for (int i = 0; i < 3; i++){ fseek(f, S[i].off, 0); if (fread((void *)S[i].va, 1, S[i].n, f) != S[i].n) return 4; }
    ctx = calloc(1, 0x100000); void *t = sCtx; u32 j[2] = {0x58000050, 0xd61f0200}; memcpy((void *)0x1803be080, j, 8); memcpy((void *)0x1803be088, &t, 8); *(u32 *)0x180fb98bc = 1;   // log off
    *(u32 *)(ctx + 0xd8000 + 0x2100) = 1; *(u32 *)(ctx + 0xd8000 + 0x210c) = 32; *(u32 *)(ctx + 0xd8000 + 0x2104) = 64; *(u32 *)(ctx + 0xd8000 + 0x2108) = 32;
    __builtin___clear_cache((char *)0x180001000, (char *)0x180b24600);
    static u8 mode[3][0x188], st[3][32]; static u32 cap[4]; u8 hdr[0x20] = {0};
    for (int decl = 0; decl < 3; decl++){ int n = decl ? 3 : 2; if (decl == 2) M[2].fps = 30.0; printf("%s\n", decl == 0 ? "v5, installed" : decl == 1 ? "v6, 10.01 fps" : "v7, declared 30 fps");
        for (int i = 0; i < n; i++){ u8 *m = mode[i]; *(u32 *)(m + 8) = 1; *(void **)(m + 0x10) = st[i]; *(u32 *)(st[i] + 0x10) = M[i].w; *(u32 *)(st[i] + 0x14) = M[i].h; *(double *)(m + 0x38) = M[i].fps; *(u32 *)(m + 0x144) = 1; *(void **)(m + 0x150) = cap; }
        *(u32 *)(hdr + 0xc) = n; *(void **)(hdr + 0x18) = mode; u32 R[][2] = {{6652, 4928}, {3840, 2160}, {1920, 1080}, {4000, 3000}, {4000, 2250}, {4624, 3468}};
        for (int uc = 5; uc <= 7; uc += 2) for (int k = 0; k < 6; k++){ u8 q[0x60] = {0}; *(u32 *)q = R[k][0]; *(u32 *)(q + 4) = R[k][1]; *(u32 *)(q + 8) = R[k][0]; *(u32 *)(q + 0xc) = R[k][1]; *(u32 *)(q + 0x10) = 65535; *(u32 *)(q + 0x14) = 65535; *(double *)(q + 0x18) = 30.0; *(u32 *)(q + 0x48) = uc; u32 o = 99;
            int rc = ((int (*)(int, void *, void *, u32 *))0x1801b7368)(2, hdr, q, &o); if (uc == 7) printf("  use case %d request %ux%u -> rc %d mode %u = %ux%u\n", uc, R[k][0], R[k][1], rc, o, o < 3 ? M[o].w : 0, o < 3 ? M[o].h : 0); } }
    static u8 isp[0x17000]; for (int i = 0; i < 4; i++){ int k = i > 2 ? 2 : i; u8 m[0x100] = {0}; *(u64 *)(m + 8) = 819200000; *(double *)(m + 0x20) = i == 3 ? 10.01 : i == 2 ? 30.0 : M[k].fps; *(u32 *)(m + 0x64) = 11232; *(u32 *)(m + 0x68) = k == 2 ? 7087 : 3589; *(u32 *)(m + 0x70) = M[k].hb; *(u32 *)(m + 0x74) = M[k].vb; *(u32 *)(m + 0x80) = M[k].w; *(u32 *)(m + 0x84) = M[k].h; *(u32 *)(isp + 0x159a0) = k == 2;
        printf("clock %ux%u fps %.2f binning %d: %llu Hz\n", M[k].w, M[k].h, *(double *)(m + 0x20), k == 2, (unsigned long long)((u64 (*)(u32, void *, u32, u64, void *))0x1805c3bc8)(M[k].w, m, 0, 0, isp)); }
    return 0; }
