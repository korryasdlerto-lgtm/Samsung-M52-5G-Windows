// SPDX-License-Identifier: BSD-2-Clause
// m52efs: reads and (guarded) writes small EFS item files of the Galaxy M52 modem over DIAG, from Windows.
// QCDIAGROUTER must be set to TCP (Device Parameters of ACPI\QCOM0A13: TransportType 0, TCPPort 2501, ServerName 127.0.0.1);
// it connects to this program, which listens on 127.0.0.1:2501 only.
//   m52efs read <path> [<path> ...]      stat/open read-only/read/close
//   m52efs test                           PUT /m52_put_test "AB", read back, unlink, check gone
//   m52efs set <path> <from> <to>         one-byte item: write <to> only when it holds <from> now (hex), read back
// Log: C:\m52efs\m52efs.log. No C runtime.
#include <winsock2.h>
#include <windows.h>
#include <shellapi.h>
#include "efs_proto.h"
void* __cdecl memset(void* d, int v, size_t n) { volatile unsigned char* p = d; while (n--) *p++ = (unsigned char)v; return d; }
void* __cdecl memcpy(void* d, const void* s, size_t n) { volatile unsigned char* p = d; const unsigned char* q = s; while (n--) *p++ = *q++; return d; }
static HANDLE gOut, gLog;
static void Put(void* ctx, const char* s) { DWORD w, n = (DWORD)lstrlenA(s); (void)ctx; if (gOut) WriteFile(gOut, s, n, &w, NULL); if (gLog) WriteFile(gLog, s, n, &w, NULL); }
static int SendT(void* ctx, const u8* b, int n) { SOCKET s = *(SOCKET*)ctx; while (n > 0) { int k = send(s, (const char*)b, n, 0); if (k <= 0) return 1; b += k; n -= k; } return 0; }
static int RecvT(void* ctx, u8* b, int cap, int ms)
{
    SOCKET s = *(SOCKET*)ctx; fd_set r; struct timeval t; int k;
    if (cap <= 0) return 0;
    FD_ZERO(&r); FD_SET(s, &r); t.tv_sec = ms / 1000; t.tv_usec = (ms % 1000) * 1000;
    k = select(0, &r, NULL, NULL, &t); if (k < 0) return -1; if (k == 0) return 0;
    k = recv(s, (char*)b, cap, 0); return k > 0 ? k : -1;
}
static void A(const WCHAR* w, char* a, int cap) { int i; for (i = 0; w[i] && i < cap - 1; i++) a[i] = (char)(w[i] < 128 ? w[i] : '?'); a[i] = 0; }
static int HexW(const WCHAR* w) { int v = 0, i; for (i = 0; w[i]; i++) { WCHAR c = w[i]; v = v * 16 + (c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : 1000); if (v > 255) return -1; } return i ? v : -1; }
static EFS gE;
static int Run(int argc, WCHAR** argv)
{
    WSADATA w; SOCKET l, c; struct sockaddr_in a; int rc = 1, i; DWORD t0; u_long nb = 1; char p[260];
    if (argc < 2) { Put(0, "usage: m52efs read <path>... | test | set <path> <from hex> <to hex>\r\n"); return 1; }
    if (WSAStartup(MAKEWORD(2, 2), &w)) { Put(0, "WSAStartup failed\r\n"); return 1; }
    l = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = (u_short)((2501 >> 8) | ((2501 & 255) << 8)); a.sin_addr.s_addr = 0x0100007F;
    if (l == INVALID_SOCKET || bind(l, (struct sockaddr*)&a, sizeof a) || listen(l, 1)) { Put(0, "cannot listen on 127.0.0.1:2501 (busy or DIAG not on TCP)\r\n"); return 1; }
    ioctlsocket(l, FIONBIO, &nb); t0 = GetTickCount(); c = INVALID_SOCKET;
    while (GetTickCount() - t0 < 20000 && (c = accept(l, NULL, NULL)) == INVALID_SOCKET) Sleep(100);
    closesocket(l);
    if (c == INVALID_SOCKET) { Put(0, "DIAG router did not connect in 20 s\r\n"); return 1; }
    nb = 0; ioctlsocket(c, FIONBIO, &nb);
    Put(0, "router connected\r\n");
    gE.Send = SendT; gE.Recv = RecvT; gE.Out = Put; gE.Ctx = &c;
    if (EfsVersion(&gE)) {
        if (!lstrcmpiW(argv[1], L"read") && argc >= 3) { rc = 0; for (i = 2; i < argc; i++) { A(argv[i], p, sizeof p); rc |= CmdRead(&gE, p); } }
        else if (!lstrcmpiW(argv[1], L"test") && argc == 2) rc = CmdTest(&gE);
        else if (!lstrcmpiW(argv[1], L"set") && argc == 5 && HexW(argv[3]) >= 0 && HexW(argv[4]) >= 0) { A(argv[2], p, sizeof p); rc = CmdSet(&gE, p, HexW(argv[3]), HexW(argv[4])); }
        else Put(0, "bad arguments\r\n");
    }
    closesocket(c); WSACleanup();
    return rc;
}
void __cdecl mainCRTStartup(void)
{
    int argc = 0, rc; WCHAR** argv;
    gOut = GetStdHandle(STD_OUTPUT_HANDLE);
    CreateDirectoryW(L"C:\\m52efs", NULL);
    gLog = CreateFileW(L"C:\\m52efs\\m52efs.log", FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (gLog == INVALID_HANDLE_VALUE) gLog = NULL;
    { char c[300]; A(GetCommandLineW(), c, sizeof c); Put(0, "---- m52efs 1.0 "); Put(0, c); Put(0, "\r\n"); }
    argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    rc = argv ? Run(argc, argv) : 1;
    ExitProcess((UINT)rc);
}
