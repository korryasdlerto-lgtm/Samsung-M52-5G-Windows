// Host test of efs_proto.h with a simulated modem. gcc test_efs.c && ./a.out
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "../efs_proto.h"
typedef struct { char path[128]; u8 d[64]; int n; int used; } F;
typedef struct {
    F f[8]; u8 out[200000]; int outN, outPos; int chunk; int noise; int refusePut; int putErr; int silent;
    int puts, unlinks; u8 lastPut[400]; int lastPutN; int fds[8];
} SIM;
static SIM S; static char LOG[20000];
static F* Find(const char* p) { for (int i = 0; i < 8; i++) if (S.f[i].used && !strcmp(S.f[i].path, p)) return &S.f[i]; return 0; }
static void Emit(const u8* m, int n) { u8 f[8000]; int k = EfsFrame(m, n, f, sizeof f); memcpy(S.out + S.outN, f, k); S.outN += k; }
static void Noise(void) { if (!S.noise) return; u8 log[12] = { 0x10, 0, 0x7E, 0x7D, 1, 2, 3 }; Emit(log, 7); u8 f[20]; int k = EfsFrame(log, 5, f, 20); f[1] ^= 1; memcpy(S.out + S.outN, f, k); S.outN += k; }
static void Handle(const u8* m, int n)
{
    u8 r[400] = { 0 }; Noise();
    if (S.silent) return;
    if (n == 1 && m[0] == 0) { u8 v[10] = { 0, 1, 2, 3 }; Emit(v, 10); return; }
    if (m[0] != 0x4B || m[1] != 0x13) { u8 b[2] = { 0x13, m[0] }; Emit(b, 2); return; }
    memcpy(r, m, 4); u8 op = m[2];
    if (op == 15) { F* f = Find((const char*)m + 4); if (!f) { EfsPut32(r, 4, 2); Emit(r, 40); return; } EfsPut32(r, 4, 0); EfsPut32(r, 8, 0xE1FF); EfsPut32(r, 12, (u32)f->n); Emit(r, 40); return; }
    if (op == 2) { if (EfsI32(m, 4) != 0) { printf("FAIL: open not read-only\n"); exit(1); }
        F* f = Find((const char*)m + 12); if (!f) { EfsPut32(r, 4, (u32)-1); EfsPut32(r, 8, 2); } else { int fd = (int)(f - S.f) + 3; EfsPut32(r, 4, (u32)fd); EfsPut32(r, 8, 0); } Emit(r, 12); return; }
    if (op == 4) { int fd = EfsI32(m, 4) - 3, nb = EfsI32(m, 8); F* f = &S.f[fd]; int k = nb < f->n ? nb : f->n; EfsPut32(r, 4, (u32)fd + 3); EfsPut32(r, 8, 0); EfsPut32(r, 12, (u32)k); EfsPut32(r, 16, 0); memcpy(r + 20, f->d, k); Emit(r, 20 + k); return; }
    if (op == 3) { EfsPut32(r, 4, 0); Emit(r, 8); return; }
    if (op == 0x26) {
        S.puts++; memcpy(S.lastPut, m, n); S.lastPutN = n;
        if (S.refusePut) { u8 b[60] = { 0x13 }; memcpy(b + 1, m, 20); Emit(b, 21); return; }
        if (S.putErr) { r[6] = (u8)S.putErr; Emit(r, 10); return; }
        int len = m[4] | m[5] << 8; const char* p = (const char*)m + 14 + len; F* f = Find(p);
        if (!f) for (int i = 0; i < 8; i++) if (!S.f[i].used) { f = &S.f[i]; f->used = 1; strcpy(f->path, p); break; }
        memcpy(f->d, m + 14, len); f->n = len; r[8] = (u8)len; Emit(r, 10); return; }
    if (op == 8) { S.unlinks++; F* f = Find((const char*)m + 4); EfsPut32(r, 4, f ? 0 : 2); if (f) f->used = 0; Emit(r, 8); return; }
    u8 b[2] = { 0x13, 0x4B }; Emit(b, 2);
}
static u8 inb[100000]; static int inN;
static int Send(void* c, const u8* b, int n)
{
    (void)c; memcpy(inb + inN, b, n); inN += n;
    for (;;) { int i; for (i = 0; i < inN && inb[i] != 0x7E; i++); if (i == inN) break;
        u8 m[8000]; int k = 0, esc = 0; for (int j = 0; j < i; j++) { u8 x = inb[j]; if (esc) { x ^= 0x20; esc = 0; } else if (x == 0x7D) { esc = 1; continue; } m[k++] = x; }
        memmove(inb, inb + i + 1, inN - i - 1); inN -= i + 1;
        if (EfsCrc(m, k - 2) != (u16)(m[k - 2] | m[k - 1] << 8)) { printf("FAIL: bad CRC from host\n"); exit(1); }
        Handle(m, k - 2); }
    return 0;
}
static int Recv(void* c, u8* b, int cap, int ms) { (void)c; (void)ms; int k = S.outN - S.outPos; if (k > S.chunk) k = S.chunk; if (k > cap) k = cap; memcpy(b, S.out + S.outPos, k); S.outPos += k; return k; }
static void Out(void* c, const char* s) { (void)c; strcat(LOG, s); }
static EFS E;
static void Reset(int chunk, int noise) { memset(&S, 0, sizeof S); memset(&E, 0, sizeof E); LOG[0] = 0; inN = 0; S.chunk = chunk; S.noise = noise; E.Send = Send; E.Recv = Recv; E.Out = Out;
    F* f = &S.f[0]; f->used = 1; strcpy(f->path, "/nv/item_files/ims/IMS_enable"); f->d[0] = 2; f->n = 1;
    f = &S.f[1]; f->used = 1; strcpy(f->path, "/nv/item_files/ims/IMS_enable_Subscription01"); f->d[0] = 2; f->n = 1; }
static int fails;
#define CHECK(c, msg) do { if (!(c)) { printf("FAIL %s\n%s\n", msg, LOG); fails++; } } while (0)
int main(void)
{
    int chunks[] = { 1, 3, 7, 4096 };
    for (int ci = 0; ci < 4; ci++) for (int nz = 0; nz < 2; nz++) {
        int ch = chunks[ci];
        Reset(ch, nz); CHECK(EfsVersion(&E), "version");
        CHECK(CmdTest(&E) == 0 && strstr(LOG, "TEST OK") && !Find("/m52_put_test") && S.puts == 1 && S.unlinks == 1, "test absent");
        u8 want[] = { 0x4B, 0x13, 0x26, 0, 2, 0, 0, 0, 0x41, 0x02, 0x04, 0, 0xFF, 1, 0x41, 0x42 };
        CHECK(S.lastPutN == 16 + 14 && !memcmp(S.lastPut, want, 16) && !strcmp((char*)S.lastPut + 16, "/m52_put_test"), "PUT layout");
        Reset(ch, nz); { F* f = &S.f[2]; f->used = 1; strcpy(f->path, "/m52_put_test"); f->n = 1; }
        CHECK(CmdTest(&E) == 2 && S.puts == 0 && S.unlinks == 0, "test present -> stop, no write");
        Reset(ch, nz); CHECK(CmdSet(&E, "/nv/item_files/ims/IMS_enable", 2, 1) == 0 && S.f[0].d[0] == 1 && S.f[1].d[0] == 2 && S.puts == 1, "set 2->1 SIM1 only");
        CHECK(S.lastPut[4] == 1 && S.lastPut[14] == 1 && !strcmp((char*)S.lastPut + 15, "/nv/item_files/ims/IMS_enable"), "set layout");
        CHECK(CmdSet(&E, "/nv/item_files/ims/IMS_enable", 2, 1) == 2 && S.puts == 1, "second set refused (value is 1 now)");
        CHECK(CmdSet(&E, "/nv/item_files/ims/IMS_enable", 1, 2) == 0 && S.f[0].d[0] == 2, "rollback 1->2");
        Reset(ch, nz); CHECK(CmdSet(&E, "/nv/item_files/ims/none", 2, 1) == 2 && S.puts == 0, "missing file -> stop");
        Reset(ch, nz); S.refusePut = 1; CHECK(CmdSet(&E, "/nv/item_files/ims/IMS_enable", 2, 1) == 3 && S.f[0].d[0] == 2, "PUT refused (0x13)");
        Reset(ch, nz); S.putErr = 13; CHECK(CmdSet(&E, "/nv/item_files/ims/IMS_enable", 2, 1) == 3 && strstr(LOG, "put: result 13"), "PUT errno");
        Reset(ch, nz); S.f[0].d[0] = 0x7E; CHECK(CmdSet(&E, "/nv/item_files/ims/IMS_enable", 0x7E, 0x7D) == 0 && S.f[0].d[0] == 0x7D, "escaped bytes");
        Reset(ch, nz); S.silent = 1; CHECK(!EfsVersion(&E) && CmdSet(&E, "/nv/item_files/ims/IMS_enable", 2, 1) == 2 && S.puts == 0, "silent modem: no hang, no write");
        if (nz) CHECK(E.BadCrc > 0 || S.silent, "bad CRC frames counted");
    }
    printf(fails ? "FAILED %d\n" : "ALL OK\n", fails); return fails != 0;
}
