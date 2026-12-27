// m52qmi: talks QMI to the M52 modem straight over the Qualcomm IPC router (\\.\IPC), the way WMRil.dll (QCCI UM) does.
// The IPC router interface was taken from WMRil.dll with Ghidra (13.12.2026):
//   CreateFile \\.\IPC (overlapped); IOCTL 0x12201F = open the client port; 0x122008 = look up servers
//   (in: service, instance, 0xFF, max; out: total, count, {service, instance, node, port} x count);
//   WriteFile = [node, port][QMI message]; IOCTL 0x122017 completes when a message is waiting (bytes = its size),
//   then ReadFile = [source node, port][QMI message]; IOCTL 0x122023 = close.
// QMI message: type (0 request, 2 response, 4 indication), transaction (16 bit), message id (16 bit), length (16 bit), TLVs.
//
//   m52qmi lookup            lists the QMI services of the modem (read only)
//   m52qmi send <svc> <msg> [tlv hex ...]   one request, prints the response; tlv = TThex payload, e.g. 01:0102
//   m52qmi nas | calls       NAS serving system / VOICE call list (read only)
//   m52qmi dial <number> [s] VOICE DIAL_CALL, follows the call by polling GET_ALL_CALL_INFO, ends it after s seconds (default 60)
//   m52qmi answer [s]        waits s seconds (default 60) for an incoming call, ANSWER_CALL, keeps it up to 60 s, END_CALL
//   m52qmi hangup <id>       END_CALL
//   m52qmi voice on|off      sets VoiceCall of m52audio 1.3.0 by hand (voice path of a call on the earpiece and the microphone)
// v5 (13.12.2026): dial and answer switch the voice path on (VoiceCall = 1) while the call runs and off at its end;
//   answer [wait s] [talk s] (talk default 120); phone numbers (5 or more digits) are printed as x, also in the log.
#include <windows.h>
#include <shellapi.h>
// ---- output without a C runtime -------------------------------------------------------------------------------------
static HANDLE gOut, gLog;
static CRITICAL_SECTION gOutLock;

// The compiler may emit calls to these; volatile keeps it from turning the loops back into calls to themselves.
void* __cdecl memset(void* d, int v, size_t n) { volatile unsigned char* p = d; while (n--) *p++ = (unsigned char)v; return d; }
void* __cdecl memcpy(void* d, const void* s, size_t n) { volatile unsigned char* p = d; const unsigned char* q = s; while (n--) *p++ = *q++; return d; }

static void Raw(const char* s, DWORD n)
{
    DWORD w;
    if (gOut) WriteFile(gOut, s, n, &w, NULL);
    if (gLog) WriteFile(gLog, s, n, &w, NULL);
}

// Tiny formatter: %s (char*), %S (WCHAR*), %u, %d, %x (DWORD), %p (pointer-size hex).
static void Out(const char* f, ...)
{
    char buf[2048];
    DWORD n = 0;
    va_list a;
    va_start(a, f);
    for (; *f && n < sizeof(buf) - 600; f++) {
        if (*f != '%') { buf[n++] = *f; continue; }
        f++;
        if (*f == 's') { const char* s = va_arg(a, const char*); if (!s) s = "(null)"; while (*s && n < sizeof(buf) - 600) buf[n++] = *s++; }
        else if (*f == 'S') { const WCHAR* s = va_arg(a, const WCHAR*); if (s) n += (DWORD)WideCharToMultiByte(CP_UTF8, 0, s, -1, buf + n, 512, NULL, NULL) - 1; }
        else if (*f == 'u' || *f == 'd') {
            DWORD v = va_arg(a, DWORD); char t[12]; int k = 0;
            if (*f == 'd' && (LONG)v < 0) { buf[n++] = '-'; v = (DWORD)(-(LONG)v); }
            do { t[k++] = (char)('0' + v % 10); v /= 10; } while (v);
            while (k) buf[n++] = t[--k];
        } else if (*f == 'x' || *f == 'p') {
            ULONG64 v = *f == 'x' ? va_arg(a, DWORD) : (ULONG64)va_arg(a, void*); int d = *f == 'x' ? 8 : 16;
            while (d--) buf[n++] = "0123456789abcdef"[(v >> (4 * d)) & 15];
        } else buf[n++] = *f;
    }
    va_end(a);
    EnterCriticalSection(&gOutLock);
    Raw(buf, n);
    LeaveCriticalSection(&gOutLock);
}

// Runs of 5 or more digits (with an optional +) are phone numbers or SIM numbers: they never reach the screen or the log.
static void Mask(unsigned char* b, DWORD n)
{
    DWORD i = 0, j;
    while (i < n) {
        for (j = i; j < n && ((b[j] >= '0' && b[j] <= '9') || (b[j] == '+' && j == i)); j++);
        if (j - i >= 5) { for (; i < j; i++) b[i] = 'x'; } else i = j > i ? j : i + 1;
    }
}

static void Dump(const void* p, DWORD n)
{
    unsigned char b[512];
    DWORD i, j;
    if (!p) return;
    if (n > 512) n = 512;
    memcpy(b, p, n); Mask(b, n);
    for (i = 0; i < n; i += 16) {
        char line[80]; DWORD k = 0;
        line[k++] = ' '; line[k++] = ' '; line[k++] = ' ';
        for (j = 0; j < 16 && i + j < n; j++) { line[k++] = "0123456789abcdef"[b[i + j] >> 4]; line[k++] = "0123456789abcdef"[b[i + j] & 15]; line[k++] = ' '; }
        line[k++] = '\r'; line[k++] = '\n';
        EnterCriticalSection(&gOutLock); Raw(line, k); LeaveCriticalSection(&gOutLock);
    }
}


static HANDLE gIpc;
static OVERLAPPED gOv;

static BOOL Io(DWORD code, void* in, DWORD inLen, void* out, DWORD outLen, DWORD* got, DWORD ms)
{
    BOOL ok;
    ResetEvent(gOv.hEvent);
    ok = DeviceIoControl(gIpc, code, in, inLen, out, outLen, got, &gOv);
    if (!ok && GetLastError() == ERROR_IO_PENDING) {
        if (WaitForSingleObject(gOv.hEvent, ms) != WAIT_OBJECT_0) { CancelIoEx(gIpc, &gOv); GetOverlappedResult(gIpc, &gOv, got, TRUE); SetLastError(ERROR_TIMEOUT); return FALSE; }
        ok = GetOverlappedResult(gIpc, &gOv, got, FALSE);
    }
    return ok;
}

static BOOL Open(void)
{
    DWORD got;
    gIpc = CreateFileW(L"\\\\.\\IPC", GENERIC_READ | GENERIC_WRITE, 3, NULL, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, NULL);
    if (gIpc == INVALID_HANDLE_VALUE) { Out("open \\\\.\\IPC: error %u\r\n", GetLastError()); return FALSE; }
    gOv.hEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!Io(0x12201F, NULL, 0, NULL, 0, &got, 5000)) { Out("IOCTL 0x12201F: error %u\r\n", GetLastError()); return FALSE; }
    return TRUE;
}

static void Close(void)
{
    DWORD got;
    Io(0x122023, NULL, 0, NULL, 0, &got, 2000);
    CloseHandle(gIpc);
}

typedef struct { DWORD Service, Instance, Node, Port; } SERVER;

static DWORD Lookup(DWORD svc, DWORD inst, DWORD mask, SERVER* s, DWORD max)
{
    DWORD in[4] = { svc, inst, mask, max }, got = 0;
    static DWORD out[2 + 4 * 32];
    DWORD i;
    memset(out, 0, sizeof(out));
    if (!Io(0x122008, in, sizeof(in), out, 8 + 16 * max, &got, 5000)) return 0;     // 1168: none
    for (i = 0; i < out[1] && i < max; i++)
        memcpy(&s[i], &out[2 + 4 * i], 16);
    return out[1] < max ? out[1] : max;
}

// The router matches (instance & mask): the low byte of the instance is the service version, so try the versions.
static DWORD Find(DWORD svc, SERVER* s, DWORD max)
{
    DWORD v, n;
    for (v = 0; v < 8; v++)
        if ((n = Lookup(svc, v, 0xFF, s, max)))
            return n;
    return 0;
}

static const char* SvcName(DWORD s)
{
    switch (s) { case 1: return "WDS"; case 2: return "DMS"; case 3: return "NAS"; case 5: return "WMS"; case 9: return "VOICE";
    case 0xB: return "UIM"; case 0xC: return "PBM"; case 0x1A: return "WDA"; case 0x22: return "COEX"; case 0x2A: return "DSD";
    case 0x2B: return "SSCTL"; case 0x12: return "IMSS"; case 0x21: return "IMSA"; case 0xE0: return "CAT"; default: return ""; }
}

static BYTE gRx[8192];
static DWORD gRxLen;
static int gQuiet;          // do not print requests and responses (polling)

// Sends one request and waits for the response with the same transaction. Indications on the way are printed.
static int Request(const SERVER* s, WORD msg, const BYTE* tlv, DWORD tlvLen, DWORD ms)
{
    static WORD txn = 1;
    BYTE buf[2048];
    DWORD got, t0 = GetTickCount(), size, i;
    WORD my = txn++;
    BOOL ok;
    if (tlvLen > sizeof(buf) - 15) return -1;
    memcpy(buf, &s->Node, 4); memcpy(buf + 4, &s->Port, 4);
    buf[8] = 0; buf[9] = (BYTE)my; buf[10] = (BYTE)(my >> 8); buf[11] = (BYTE)msg; buf[12] = (BYTE)(msg >> 8);
    buf[13] = (BYTE)tlvLen; buf[14] = (BYTE)(tlvLen >> 8);
    memcpy(buf + 15, tlv, tlvLen);
    if (!gQuiet) { Out("TX svc %x msg 0x%x txn %u len %u\r\n", s->Service, msg, my, tlvLen); Dump(buf + 8, 7 + tlvLen); }
    ResetEvent(gOv.hEvent);
    ok = WriteFile(gIpc, buf, 15 + tlvLen, &got, &gOv);
    if (!ok && GetLastError() == ERROR_IO_PENDING) ok = GetOverlappedResult(gIpc, &gOv, &got, TRUE);
    if (!ok) { Out("WriteFile: error %u\r\n", GetLastError()); return -1; }
    while (GetTickCount() - t0 < ms) {
        if (!Io(0x122017, NULL, 0, NULL, 0, &size, ms - (GetTickCount() - t0))) { Out("wait: error %u\r\n", GetLastError()); return -1; }
        if (size < 8 || size > sizeof(gRx)) { Out("message size %u\r\n", size); continue; }
        ResetEvent(gOv.hEvent);
        ok = ReadFile(gIpc, gRx, size, &got, &gOv);
        if (!ok && GetLastError() == ERROR_IO_PENDING) ok = GetOverlappedResult(gIpc, &gOv, &got, TRUE);
        if (!ok) { Out("ReadFile: error %u\r\n", GetLastError()); return -1; }
        if (got < 15) { Out("short message %u\r\n", got); continue; }
        gRxLen = got;
        if (gQuiet && gRx[8] == 2 && (gRx[9] | gRx[10] << 8) == my) return 0;
        Out("RX from %x:%x type %u txn %u msg 0x%x len %u\r\n", *(DWORD*)gRx, *(DWORD*)(gRx + 4), gRx[8], gRx[9] | gRx[10] << 8, gRx[11] | gRx[12] << 8, gRx[13] | gRx[14] << 8);
        for (i = 15; i + 3 <= got; ) {   // TLVs
            DWORD l = gRx[i + 1] | gRx[i + 2] << 8;
            Out("  TLV 0x%x len %u", gRx[i], l);
            if (gRx[i] == 2 && l == 4) Out(": result %u error 0x%x", gRx[i + 3] | gRx[i + 4] << 8, gRx[i + 5] | gRx[i + 6] << 8);
            Out("\r\n");
            Dump(gRx + i + 3, l > got - i - 3 ? got - i - 3 : l);
            i += 3 + l;
        }
        if (gRx[8] == 2 && (gRx[9] | gRx[10] << 8) == my) return 0;
    }
    Out("no response\r\n");
    return -1;
}

// TLV of the last received message, NULL if missing.
static const BYTE* Tlv(BYTE type, DWORD* len)
{
    DWORD i;
    for (i = 15; i + 3 <= gRxLen; i += 3 + (gRx[i + 1] | gRx[i + 2] << 8))
        if (gRx[i] == type) { *len = gRx[i + 1] | gRx[i + 2] << 8; return gRx + i + 3; }
    return NULL;
}

static DWORD Result(void)    // QMI error code of the last response, 0 = success
{
    DWORD l; const BYTE* r = Tlv(2, &l);
    return r && l >= 4 ? (DWORD)(r[2] | r[3] << 8) | (r[0] ? 0x10000 : 0) : 0xFFFF;
}

static const char* CallState(BYTE s)
{
    static const char* n[] = { "?", "ORIGINATING", "INCOMING", "CONVERSATION", "CC_IN_PROGRESS", "ALERTING", "HOLD", "WAITING", "DISCONNECTING", "END", "SETUP" };
    return s < 11 ? n[s] : "?";
}

// VOICE GET_ALL_CALL_INFO (0x2F, read only). Returns the number of calls; *incoming / *any get a call id.
static int Calls(const SERVER* v, int* incoming, int* any, int print)
{
    DWORD l, i; const BYTE* t;
    *incoming = *any = -1;
    if (Request(v, 0x2F, NULL, 0, 5000) || Result()) { Out("GET_ALL_CALL_INFO failed 0x%x\r\n", Result()); return -1; }
    t = Tlv(0x10, &l);
    if (!t || !l) { if (print) Out("calls: 0\r\n"); return 0; }
    for (i = 0; i < t[0] && 1 + 7 * (i + 1) <= l; i++) {
        const BYTE* c = t + 1 + 7 * i;
        if (print) Out("call id %u: %s, type %u, %s, mode %u\r\n", c[0], CallState(c[1]), c[2], c[3] == 2 ? "incoming" : "outgoing", c[4]);
        if (c[1] == 2) *incoming = c[0];
        if (c[1] != 9) *any = c[0];
    }
    return t[0];
}

static void End(const SERVER* v, int id)
{
    BYTE tlv[4] = { 1, 1, 0, (BYTE)id };
    gQuiet = 0;
    Request(v, 0x21, tlv, 4, 10000);
    Out("END_CALL %u: 0x%x\r\n", (DWORD)id, Result());
}

static DWORD Hex(const WCHAR* s, BYTE* out, DWORD max)
{
    DWORD n = 0; int hi = -1;
    for (; *s && n < max; s++) {
        int v = *s >= L'0' && *s <= L'9' ? *s - L'0' : *s >= L'a' && *s <= L'f' ? *s - L'a' + 10 : *s >= L'A' && *s <= L'F' ? *s - L'A' + 10 : -1;
        if (v < 0) continue;
        if (hi < 0) hi = v; else { out[n++] = (BYTE)(hi << 4 | v); hi = -1; }
    }
    return n;
}

static DWORD Dec(const WCHAR* s) { DWORD v = 0; for (; *s >= L'0' && *s <= L'9'; s++) v = v * 10 + (DWORD)(*s - L'0'); return v; }
static DWORD HexNum(const WCHAR* s) { BYTE b[4]; DWORD n = Hex(s, b, 4), v = 0, i; for (i = 0; i < n; i++) v = v << 8 | b[i]; return v; }

// VoiceCall of m52audio 1.3.0: 1 keeps earpiece and microphones on and starts the voice path of the ADSP, 0 stops it.
static void Voice(DWORD on)
{
    LONG r = RegSetKeyValueW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Services\\m52audio\\Parameters", L"VoiceCall", REG_DWORD, &on, sizeof on);
    Out("VoiceCall = %u: %s (%u)\r\n", on, r ? "failed" : "ok", (DWORD)r);
}

static int Run(int argc, WCHAR** argv)
{
    static const DWORD svcs[] = { 1, 2, 3, 5, 9, 0xB, 0xC, 0x12, 0x1A, 0x21, 0x2A, 0xE0 };
    SERVER s[32];
    DWORD i, j, n;
    if (argc < 2) { Out("usage: m52qmi lookup | nas | calls | dial <number> [s] | answer [wait s] [talk s] | hangup <id> | voice on|off | send <svc hex> <msg hex> [TT:payloadhex ...]\r\n"); return 2; }
    if (lstrcmpiW(argv[1], L"voice") == 0 && argc >= 3) { Voice(lstrcmpiW(argv[2], L"on") == 0); return 0; }
    if (!Open()) return 3;
    if (lstrcmpiW(argv[1], L"probe") == 0) {        // lookup of VOICE/UIM/DMS with several instance/mask pairs
        static const DWORD v[][2] = { {0,0}, {0,0xFF}, {1,0xFF}, {0x101,0xFF}, {0,0xFFFFFFFF}, {0xFFFFFFFF,0}, {0xFFFFFFFF,0xFFFFFFFF}, {0x100,0xFF00}, {2,0xFF}, {0x102,0xFF} };
        static const DWORD sv[] = { 2, 9, 0xB };
        for (i = 0; i < ARRAYSIZE(sv); i++)
            for (j = 0; j < ARRAYSIZE(v); j++) {
                n = Lookup(sv[i], v[j][0], v[j][1], s, 32);
                Out("svc %x inst %x mask %x: %u%s\r\n", sv[i], v[j][0], v[j][1], n, n ? " <<<" : "");
                if (n) Out("   instance 0x%x node 0x%x port 0x%x\r\n", s[0].Instance, s[0].Node, s[0].Port);
            }
    } else if (lstrcmpiW(argv[1], L"lookup") == 0) {
        for (i = 0; i < ARRAYSIZE(svcs); i++) {
            n = Find(svcs[i], s, 32);
            Out("service 0x%x %s: %u\r\n", svcs[i], SvcName(svcs[i]), n);
            for (j = 0; j < n; j++)
                Out("   instance 0x%x (version %u, instance %u), node 0x%x, port 0x%x\r\n", s[j].Instance, s[j].Instance & 0xFF, s[j].Instance >> 8, s[j].Node, s[j].Port);
        }
    } else if (lstrcmpiW(argv[1], L"send") == 0 && argc >= 4) {
        BYTE tlv[1024]; DWORD len = 0;
        DWORD svc = HexNum(argv[2]), msg = HexNum(argv[3]);
        for (i = 4; i < (DWORD)argc && len < sizeof(tlv) - 64; i++) {   // TT:payload
            BYTE t[2]; BYTE p[512]; DWORD pl;
            const WCHAR* c = argv[i]; while (*c && *c != L':') c++;
            if (!*c) continue;
            Hex(argv[i], t, 1); pl = Hex(c + 1, p, sizeof(p));
            tlv[len] = t[0]; tlv[len + 1] = (BYTE)pl; tlv[len + 2] = (BYTE)(pl >> 8); memcpy(tlv + len + 3, p, pl); len += 3 + pl;
        }
        n = Find(svc, s, 32);
        if (!n) { Out("service 0x%x not found\r\n", svc); Close(); return 4; }
        Request(&s[0], (WORD)msg, tlv, len, 5000);
    } else if (lstrcmpiW(argv[1], L"nas") == 0) {      // NAS GET_SERVING_SYSTEM, read only
        if (!Find(3, s, 1)) { Out("NAS not found\r\n"); Close(); return 4; }
        Request(&s[0], 0x24, NULL, 0, 5000);
    } else if (lstrcmpiW(argv[1], L"calls") == 0) {
        int in, any;
        if (!Find(9, s, 1)) { Out("VOICE not found\r\n"); Close(); return 4; }
        Calls(&s[0], &in, &any, 1);
    } else if (lstrcmpiW(argv[1], L"dial") == 0 && argc >= 3) {
        BYTE tlv[64]; DWORD l, nl = (DWORD)lstrlenW(argv[2]), sec = argc > 3 ? Dec(argv[3]) : 60, t0; int id = -1, in, any, last = -2;
        const BYTE* t;
        if (nl > 40 || !Find(9, s, 1)) { Out("bad number or VOICE not found\r\n"); Close(); return 4; }
        tlv[0] = 1; tlv[1] = (BYTE)nl; tlv[2] = 0;
        for (i = 0; i < nl; i++) tlv[3 + i] = (BYTE)argv[2][i];
        Request(&s[0], 0x20, tlv, 3 + nl, 40000);
        t = Tlv(0x10, &l);
        Out("DIAL_CALL: error 0x%x, call id %d\r\n", Result(), t && l ? (int)t[0] : -1);
        if (Result() == 0 && t && l) {
            id = t[0];
            Voice(1);                                   // ring back tone and the call itself come through the voice path
            gQuiet = 1;
            for (t0 = GetTickCount(); GetTickCount() - t0 < sec * 1000; Sleep(1000)) {
                if (Calls(&s[0], &in, &any, 0) < 0) break;
                if (any != last) { gQuiet = 0; Calls(&s[0], &in, &any, 1); gQuiet = 1; last = any; }
                if (any < 0) { Out("call gone\r\n"); break; }
            }
            if (any >= 0) End(&s[0], id);
            Voice(0);
        }
    } else if (lstrcmpiW(argv[1], L"answer") == 0) {
        DWORD sec = argc > 2 ? Dec(argv[2]) : 60, talk = argc > 3 ? Dec(argv[3]) : 120, t0; int in = -1, any = -1;
        if (!Find(9, s, 1)) { Out("VOICE not found\r\n"); Close(); return 4; }
        Out("waiting %u s for an incoming call\r\n", sec);
        gQuiet = 1;
        for (t0 = GetTickCount(); GetTickCount() - t0 < sec * 1000 && in < 0; Sleep(500))
            if (Calls(&s[0], &in, &any, 0) < 0) break;
        gQuiet = 0;
        if (in >= 0) {
            BYTE tlv[4] = { 1, 1, 0, (BYTE)in };
            Calls(&s[0], &in, &any, 1);
            Request(&s[0], 0x22, tlv, 4, 10000);
            Out("ANSWER_CALL %u: 0x%x\r\n", (DWORD)tlv[3], Result());
            if (!Result()) Voice(1);
            gQuiet = 1;
            for (t0 = GetTickCount(); GetTickCount() - t0 < talk * 1000 && any >= 0; Sleep(1000))
                if (Calls(&s[0], &in, &any, 0) < 0) break;
            gQuiet = 0;
            if (any >= 0) End(&s[0], tlv[3]); else Out("call gone after %u s\r\n", (GetTickCount() - t0) / 1000);
            Voice(0);
        } else
            Out("no incoming call\r\n");
    } else if (lstrcmpiW(argv[1], L"hangup") == 0 && argc >= 3) {
        if (!Find(9, s, 1)) { Out("VOICE not found\r\n"); Close(); return 4; }
        End(&s[0], (int)Dec(argv[2]));
    } else
        Out("unknown command\r\n");
    Close();
    return 0;
}

void __cdecl mainCRTStartup(void)
{
    int argc = 0, rc;
    WCHAR** argv;
    InitializeCriticalSection(&gOutLock);
    gOut = GetStdHandle(STD_OUTPUT_HANDLE);
    CreateDirectoryW(L"C:\\m52qmi", NULL);
    gLog = CreateFileW(L"C:\\m52qmi\\m52qmi.log", FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (gLog == INVALID_HANDLE_VALUE) gLog = NULL;
    argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    {   // the command line without phone numbers
        static WCHAR c[512]; const WCHAR* g = GetCommandLineW(); DWORD k, r = 0;
        for (k = 0; g[k] && k < ARRAYSIZE(c) - 1; k++) c[k] = g[k];
        c[k] = 0;
        for (k = 0; k <= (DWORD)lstrlenW(c); k++) if (c[k] >= L'0' && c[k] <= L'9') r++; else { if (r >= 5) { DWORD z; for (z = k - r; z < k; z++) c[z] = L'x'; } r = 0; }
        Out("---- m52qmi v5 %S\r\n", c);
    }
    rc = argv ? Run(argc, argv) : 1;
    ExitProcess((UINT)rc);
}
