// SPDX-License-Identifier: BSD-2-Clause
// m52efs: Qualcomm DIAG (HDLC framing) and the EFS2 commands used on the Galaxy M52 modem. No C runtime, no OS calls:
// the caller gives the transport (send, receive with timeout) and the output. Shared by m52efs.c (Windows) and the host test.
// EFS2 over DIAG: 4B 13 <op> 00 ... Ops: OPEN 2, CLOSE 3, READ 4, UNLINK 8, STAT 15, PUT 38 (0x26).
// PUT layout from catxeon/qcom-efs-browser daemon/src/efs2.c: hdr, u16 len, 2 zero, i32 flags, u16 mode, data, path\0;
// answer: hdr, u16, i16 errno at 6, u16 written.
#pragma once
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32;
typedef struct EFS {
    int  (*Send)(void* ctx, const u8* b, int n);                 // 0 ok
    int  (*Recv)(void* ctx, u8* b, int cap, int ms);             // bytes, 0 timeout, <0 closed
    void (*Out)(void* ctx, const char* s);
    void* Ctx;
    u8 Pend[16384]; int PendN;                                    // raw bytes not yet framed
    u8 Rx[4096]; int RxN;                                         // last answer (unescaped, CRC removed)
    int Other, BadCrc;                                            // frames skipped (not ours), frames with a bad CRC
} EFS;
#define EFS_O_RDONLY 0
#define EFS_PUT_FLAGS 0x40241                                     // CREAT|WRONLY|TRUNC|ITEMFILE (no AUTODIR)
#define EFS_PUT_MODE 0x1FF

static u16 EfsCrc(const u8* b, int n)
{
    u16 c = 0xFFFF; int i, k;
    for (i = 0; i < n; i++) { c ^= b[i]; for (k = 0; k < 8; k++) c = (c & 1) ? (u16)((c >> 1) ^ 0x8408) : (u16)(c >> 1); }
    return (u16)~c;
}
static int EfsFrame(const u8* m, int n, u8* f, int cap)          // HDLC: data + CRC LE, 7D-escaped, 7E end
{
    u8 t[2]; u16 c = EfsCrc(m, n); int i, k = 0;
    t[0] = (u8)c; t[1] = (u8)(c >> 8);
    for (i = 0; i < n + 2; i++) {
        u8 x = i < n ? m[i] : t[i - n];
        if (k + 3 > cap) return -1;
        if (x == 0x7E || x == 0x7D) { f[k++] = 0x7D; f[k++] = (u8)(x ^ 0x20); } else f[k++] = x;
    }
    f[k++] = 0x7E;
    return k;
}
static void EfsOut(EFS* e, const char* s) { e->Out(e->Ctx, s); }
static int EfsI32(const u8* b, int o) { return (int)((u32)b[o] | (u32)b[o + 1] << 8 | (u32)b[o + 2] << 16 | (u32)b[o + 3] << 24); }
static void EfsPut32(u8* b, int o, u32 v) { b[o] = (u8)v; b[o + 1] = (u8)(v >> 8); b[o + 2] = (u8)(v >> 16); b[o + 3] = (u8)(v >> 24); }
// next whole frame from Pend into Rx: 1 got one, 0 none yet
static int EfsTake(EFS* e)
{
    int i, j, k, esc;
    for (i = 0; i < e->PendN && e->Pend[i] != 0x7E; i++);
    if (i == e->PendN) { if (e->PendN == (int)sizeof e->Pend) e->PendN = 0; return 0; }
    for (j = 0, k = 0, esc = 0; j < i; j++) {
        u8 x = e->Pend[j];
        if (esc) { x ^= 0x20; esc = 0; } else if (x == 0x7D) { esc = 1; continue; }
        if (k < (int)sizeof e->Rx) e->Rx[k++] = x; else k = -100000;
    }
    for (j = i + 1; j < e->PendN; j++) e->Pend[j - i - 1] = e->Pend[j];
    e->PendN -= i + 1;
    if (k < 3) { e->RxN = 0; return 1; }
    if (EfsCrc(e->Rx, k - 2) != (u16)(e->Rx[k - 2] | e->Rx[k - 1] << 8)) { e->BadCrc++; e->RxN = 0; return 1; }
    e->RxN = k - 2; return 1;
}
// send m, wait for the frame that starts with the first `match` bytes of m (or a DIAG error 0x13..0x18 / 0x47): 1 ok, 0 none
static int EfsAsk(EFS* e, const u8* m, int n, int match, int ms)
{
    static u8 f[20000]; int k = EfsFrame(m, n, f, sizeof f), waited = 0, r, i;
    e->RxN = 0;
    if (k < 0 || e->Send(e->Ctx, f, k)) return 0;
    for (;;) {
        while (EfsTake(e)) {
            if (!e->RxN) continue;
            for (i = 0; i < match && i < e->RxN && e->Rx[i] == m[i]; i++);
            if (i == match) return 1;
            if ((e->Rx[0] >= 0x13 && e->Rx[0] <= 0x18) || e->Rx[0] == 0x47) return 1;
            e->Other++; e->RxN = 0;
        }
        if (waited >= ms) return 0;
        r = e->Recv(e->Ctx, e->Pend + e->PendN, (int)sizeof e->Pend - e->PendN, 200);
        if (r < 0) return 0;
        e->PendN += r; if (!r) waited += 200;
    }
}
static int EfsIsOk(EFS* e, u8 op, int min) { return e->RxN >= min && e->Rx[0] == 0x4B && e->Rx[1] == 0x13 && e->Rx[2] == op && e->Rx[3] == 0; }
static int EfsPath(u8* b, int o, const char* p) { int i = 0; while (p[i] && i < 200) { b[o + i] = (u8)p[i]; i++; } b[o + i] = 0; return o + i + 1; }
// stat: 0 ok (size, mode set), errno > 0, -1 no answer
static int EfsStat(EFS* e, const char* p, int* size, int* mode)
{
    u8 m[260] = { 0x4B, 0x13, 15, 0 }; int n = EfsPath(m, 4, p);
    if (!EfsAsk(e, m, n, 4, 3000) || !EfsIsOk(e, 15, 16)) return -1;
    if (EfsI32(e->Rx, 4)) return EfsI32(e->Rx, 4);
    *mode = EfsI32(e->Rx, 8); *size = EfsI32(e->Rx, 12); return 0;
}
// read a small file (<= cap bytes, read-only open): bytes, -errno, or -1000 no answer
static int EfsReadFile(EFS* e, const char* p, u8* out, int cap)
{
    u8 m[260] = { 0x4B, 0x13, 2, 0 }; int n, fd, got = -1000, size, mode, st = EfsStat(e, p, &size, &mode);
    if (st > 0) return -st;
    if (st < 0) return -1000;
    if (size > cap) size = cap;
    EfsPut32(m, 4, EFS_O_RDONLY); EfsPut32(m, 8, 0); n = EfsPath(m, 12, p);
    if (!EfsAsk(e, m, n, 4, 3000) || !EfsIsOk(e, 2, 12)) return -1000;
    fd = EfsI32(e->Rx, 4); if (fd < 0) return EfsI32(e->Rx, 8) > 0 ? -EfsI32(e->Rx, 8) : -1001;
    m[2] = 4; EfsPut32(m, 4, (u32)fd); EfsPut32(m, 8, (u32)size); EfsPut32(m, 12, 0);
    if (EfsAsk(e, m, 16, 4, 3000) && EfsIsOk(e, 4, 20) && !EfsI32(e->Rx, 16)) {
        int k = EfsI32(e->Rx, 12), i;
        if (k >= 0 && k <= size && 20 + k <= e->RxN) { for (i = 0; i < k; i++) out[i] = e->Rx[20 + i]; got = k; }
    }
    m[2] = 3; EfsPut32(m, 4, (u32)fd); EfsAsk(e, m, 8, 4, 3000);
    return got;
}
// PUT an item file: 0 ok, errno > 0, -1 no answer or refused command
static int EfsPutItem(EFS* e, const char* p, const u8* d, int len)
{
    u8 m[400] = { 0x4B, 0x13, 0x26, 0 }; int i, n;
    if (len < 0 || len > 64) return -1;
    m[4] = (u8)len; m[5] = (u8)(len >> 8); m[6] = m[7] = 0; EfsPut32(m, 8, EFS_PUT_FLAGS); m[12] = (u8)EFS_PUT_MODE; m[13] = (u8)(EFS_PUT_MODE >> 8);
    for (i = 0; i < len; i++) m[14 + i] = d[i];
    n = EfsPath(m, 14 + len, p);
    if (!EfsAsk(e, m, n, 4, 3000) || !EfsIsOk(e, 0x26, 10)) return -1;
    return (short)(e->Rx[6] | e->Rx[7] << 8);
}
static int EfsUnlink(EFS* e, const char* p)                         // 0 ok, errno, -1 no answer
{
    u8 m[260] = { 0x4B, 0x13, 8, 0 }; int n = EfsPath(m, 4, p);
    if (!EfsAsk(e, m, n, 4, 3000) || !EfsIsOk(e, 8, 8)) return -1;
    return EfsI32(e->Rx, 4);
}
// ---- commands ---------------------------------------------------------------------------------------------------
static void EfsNum(char* s, int v) { char t[12]; int k = 0, n = 0; if (v < 0) { s[n++] = '-'; v = -v; } do t[k++] = (char)('0' + v % 10); while (v /= 10); while (k) s[n++] = t[--k]; s[n] = 0; }
static void EfsLine(EFS* e, const char* a, const char* b, int v, const u8* d, int dn)
{
    static char s[600]; int n = 0, i; char num[16];
    while (*a && n < 300) s[n++] = *a++;
    while (b && *b && n < 450) s[n++] = *b++;
    if (v != 0x7FFFFFFF) { EfsNum(num, v); for (i = 0; num[i]; i++) s[n++] = num[i]; }
    for (i = 0; d && i < dn && i < 32; i++) { s[n++] = ' '; s[n++] = "0123456789abcdef"[d[i] >> 4]; s[n++] = "0123456789abcdef"[d[i] & 15]; }
    s[n++] = '\r'; s[n++] = '\n'; s[n] = 0; EfsOut(e, s);
}
#define NOV 0x7FFFFFFF
static int EfsVersion(EFS* e) { u8 m[1] = { 0 }; int ok = EfsAsk(e, m, 1, 1, 3000) && e->RxN > 1 && e->Rx[0] == 0; EfsLine(e, "version answer: ", ok ? "yes" : "NO", NOV, 0, 0); return ok; }
static int CmdRead(EFS* e, const char* p)
{
    u8 d[64]; int r = EfsReadFile(e, p, d, sizeof d);
    if (r >= 0) EfsLine(e, p, " : data", NOV, d, r); else EfsLine(e, p, " : error ", -r, 0, 0);
    return r >= 0 ? 0 : 1;
}
static int CmdTest(EFS* e)
{
    static const char p[] = "/m52_put_test"; const u8 ab[2] = { 0x41, 0x42 }; u8 d[64]; int r;
    r = EfsReadFile(e, p, d, sizeof d);
    if (r != -2) { EfsLine(e, "STOP: test file not absent, read result ", 0, r, 0, 0); return 2; }
    r = EfsPutItem(e, p, ab, 2); EfsLine(e, "put AB: result ", 0, r, 0, 0);
    if (r) return 3;
    r = EfsReadFile(e, p, d, sizeof d); EfsLine(e, "read back: result ", 0, r, d, r > 0 ? r : 0);
    { int good = r == 2 && d[0] == 0x41 && d[1] == 0x42;
      int u = EfsUnlink(e, p); EfsLine(e, "unlink: result ", 0, u, 0, 0);
      r = EfsReadFile(e, p, d, sizeof d); EfsLine(e, "after unlink: read result ", 0, r, 0, 0);
      if (good && !u && r == -2) { EfsLine(e, "TEST OK", 0, NOV, 0, 0); return 0; }
      EfsLine(e, "TEST FAILED", 0, NOV, 0, 0); return 4; }
}
// set a one-byte item only when it holds `from` now; reads it back
static int CmdSet(EFS* e, const char* p, int from, int to)
{
    u8 d[64], v = (u8)to; int r = EfsReadFile(e, p, d, sizeof d);
    EfsLine(e, "before: result ", 0, r, d, r > 0 ? r : 0);
    if (r != 1 || d[0] != (u8)from) { EfsLine(e, "STOP: not exactly one byte with the expected value", 0, NOV, 0, 0); return 2; }
    r = EfsPutItem(e, p, &v, 1); EfsLine(e, "put: result ", 0, r, 0, 0);
    if (r) return 3;
    r = EfsReadFile(e, p, d, sizeof d); EfsLine(e, "read back: result ", 0, r, d, r > 0 ? r : 0);
    if (r == 1 && d[0] == v) { EfsLine(e, "SET OK", 0, NOV, 0, 0); return 0; }
    EfsLine(e, "SET NOT CONFIRMED", 0, NOV, 0, 0); return 4;
}
