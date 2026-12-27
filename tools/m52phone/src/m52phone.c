// SPDX-License-Identifier: BSD-2-Clause
// m52phone: Windows service (LocalSystem) for calls on the Galaxy M52 without RIL.
// - talks QMI VOICE to the modem over \\.\IPC (the interface of m52qmi, taken from WMRil.dll), polls the calls every 0.5-1 s;
// - switches the voice path of m52audio (Parameters\VoiceCall) while a call is set up or talked, and its mute (VoiceMute, m52audio 1.3.2);
// - sends key tones (DTMF) of the keypad of a call;
// - 1.7.6: Windows stuck at mobile broadband ready state "Device failure" while the modem is online (20.12: no mobile data at
//   13 of 17 boots): after 3 min uptime, with the screen on, the mobile adapter is disabled and enabled (pnputil), as by hand;
// - 1.6.8: modem radio left off after Modern Standby (Austerity): with the screen on, not in airplane mode, netsh powerstate on;
// - 1.6.7: the TLV types of a new SMS indication in the log; one with no message in it lists its SIM again;
// - 1.6.6: SMS of SIM 1 too (read, mark read, delete; Windows still gets them; ids SmsStoreId of phone_sms.h);
// - 1.6.5: a card but no provisioning session at all (after netsh slotmapping, 18.12): UIM CHANGE_PROVISIONING_SESSION GW primary
//   on its slot, after 3 min uptime, at most 3 times (the only write to the UIM service; the modem forgets it at a restart);
// - 1.6.4: SMS of SIM 2 loaded again when the card was not ready at the start;
// - 1.6.2: a SIM without a card (UIM GET_CARD_STATUS, read only, as ModemManager of the Linux port) is told to the window as
//   "N <sim> -", so its button and line go;
// - 1.6.1: SMS out on SIM 1 or 2 ("G <sim> ..."); an SMS that came only as an indication is read with or without its SMSC;
//   no short voice path off right after answering a call;
// - 1.6: SMS of SIM 2 (phone_sms.h): reads the messages of subscription 1 from the modem, new ones at their indication, sends
//   ("G"), marks read ("K"), deletes ("O"); the window shows them. Texts and numbers are never logged. SMS of SIM 1 stay for Windows.
// - 1.5.1: a call closes an open USSD menu first (the window sends numbers as calls even with a menu open);
// - 1.5: dual SIM (DSDS): a second QMI client bound to subscription 1 (SIM 2) polls its calls, dials, answers and USSD on it,
//   wakes on its SMS; the first client is bound to subscription 0 (SIM 1), so a call is not seen twice (Linux port, README
//   "VoiceMMode2"). QMI NAS of each SIM gives the network and the bars for the window ("N" lines). VoiceCall = SIM of the call.
// - 1.4: listens to QMI WMS "new SMS" (only the indication; reads, deletes, logs no message) and wakes the screen,
//   so Windows takes the SMS at once (its modem stack does not wake the system for an SMS);
// - 1.3.6: a ringing call first asks the driver m52wake.sys for PoSetSystemState(ES_USER_PRESENT) (screen on);
// - 1.3.4: a ringing call starts m52wake.exe in the session of the user: it switches the screen on from sleep;
// - 1.3.3: between the polls a wait for the next message of the modem stays pending, so a call indication wakes the service in sleep;
// - 1.3.2: a call holds a power request (no sleep during a call);
// - 1.3: torch of SM5714 v4 for m52torch.exe ("L 0|1|2" -> SM5714Pmic\Parameters\TorchOn);
// - 1.2.2: the answer of a USSD code that comes as an indication (a menu) is shown at once, not after 40 s and an error;
// - 1.2: headset bridge of m52audio 1.4 (Parameters\VoiceBridge, chosen by the window), USSD codes (*111#) and their answers;
// - keeps the system awake during a call;
// - serves the window "Телефон" (m52phone-ui.exe) over the pipe \\.\pipe\m52phone (protocol in phone_logic.h).
// Log: C:\m52phone\m52phone.log, phone numbers written as x. "m52phone.exe --console" runs it without the service manager.
#include <windows.h>
#include <sddl.h>
#include "phone_logic.h"
#include "phone_sms.h"

void* __cdecl memset(void* d, int v, size_t n) { volatile unsigned char* p = d; while (n--) *p++ = (unsigned char)v; return d; }
void* __cdecl memcpy(void* d, const void* s, size_t n) { volatile unsigned char* p = d; const unsigned char* q = s; while (n--) *p++ = *q++; return d; }

// ---- log ----------------------------------------------------------------------------------------------------------
static HANDLE gLog;
static CRITICAL_SECTION gLogLock;
static void Log(const char* f, ...)
{
    char b[600]; int n; DWORD w; SYSTEMTIME t; va_list a;
    GetLocalTime(&t);
    n = wsprintfA(b, "%02u.%02u %02u:%02u:%02u.%03u ", t.wDay, t.wMonth, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_start(a, f); n += wvsprintfA(b + n, f, a); va_end(a);
    MaskDigits(b + 19, n - 19);
    b[n++] = '\r'; b[n++] = '\n';
    EnterCriticalSection(&gLogLock);
    if (gLog) WriteFile(gLog, b, (DWORD)n, &w, NULL);
    LeaveCriticalSection(&gLogLock);
}

// ---- QMI over the IPC router (as m52qmi) ---------------------------------------------------------------------------
// 1.5: one QMI client (a handle of the router) per SIM; gC is the client in use, the old names point into it.
typedef struct {
    HANDLE Ipc; OVERLAPPED Ov, OvW;
    DWORD Node, Port;                                   // VOICE service
    DWORD WmsNode, WmsPort;                             // 1.4: WMS service (0 = not registered)
    DWORD NasNode, NasPort;                             // 1.5: NAS service (0 = not found)
    DWORD UimNode, UimPort;                             // 1.6.2: UIM service, client of SIM 1 only (0 = not found)
    int Sub, Bound, Fails;                              // subscription 0 / 1; VOICE bound to it
    DWORD RetryAt;                                      // SIM 2: next try to open (tick)
} QCLIENT;
static QCLIENT gQ[2];                                   // Ipc set to INVALID_HANDLE_VALUE in ModemThread
static QCLIENT* gC = &gQ[0];
static void Use(int k) { gC = &gQ[k]; }
#define gIpc (gC->Ipc)
#define gOv (gC->Ov)
#define gOvW (gC->OvW)
#define gNode (gC->Node)
#define gPort (gC->Port)
#define gWmsNode (gC->WmsNode)
#define gWmsPort (gC->WmsPort)
static volatile LONG gSmsInd;                           // 1.4: an indication "new SMS" came

// 1.4: the source of a received message is in its first 8 bytes (node, port).
static int FromWms(const BYTE* b) { return gWmsPort && *(const DWORD*)b == gWmsNode && *(const DWORD*)(b + 4) == gWmsPort; }
// 1.6: new SMS of SIM 2 met on the way: stored ones (storage, index) and transfer only ones (the PDU), read by the modem thread.
#define SMS_PEND 8
static struct { BYTE Storage, Sim; DWORD Index; } gSmsPend[SMS_PEND];     // 1.6.6: Sim 1, 2
static int gSmsPendN;
static BYTE gSmsRaw[SMS_PEND][200]; static DWORD gSmsRawLen[SMS_PEND], gSmsRawTxn[SMS_PEND]; static BYTE gSmsRawAck[SMS_PEND], gSmsRawFmt[SMS_PEND], gSmsRawSim[SMS_PEND];
static int gSmsRawN;
// 1.6.7: the TLV types of the last "new SMS" indication (only types and lengths, for the log) and per SIM: it had neither a
// stored message (0x10) nor a transfer only one (0x11) -> the modem thread lists that SIM again. 18.12 21:09 an SMS of SIM 1
// (lifecell, after slotmapping) came as an indication the service did not understand; Windows showed it in Chat.
static char gIndTlv[96]; static int gIndSim, gSmsUnknown[2];
static void NoteInd(const BYTE* b, DWORD got)
{
    unsigned l, o, n = 0, known = 0; const BYTE* t;
    if (got < 15 || b[8] != 4 || !FromWms(b) || (b[11] | b[12] << 8) != 0x0001) return;     // WMS EVENT_REPORT_IND
    gSmsInd = 1;
    for (o = 15; o + 3 <= got && n + 12 < sizeof gIndTlv; o += 3u + (b[o + 1] | b[o + 2] << 8)) {
        static const char hx[] = "0123456789abcdef"; unsigned len = b[o + 1] | b[o + 2] << 8, j;
        if (b[o] == 0x10 || b[o] == 0x11) known = 1;
        gIndTlv[n++] = ' '; gIndTlv[n++] = hx[b[o] >> 4]; gIndTlv[n++] = hx[b[o] & 15]; gIndTlv[n++] = ':';
        for (j = 1000; j > 1; j /= 10) if (len >= j / 10 || j == 10) gIndTlv[n++] = (char)('0' + len / (j / 10) % 10);
    }
    gIndTlv[n] = 0; gIndSim = gC->Sub + 1;
    if (!known && gC->Sub < 2) gSmsUnknown[gC->Sub] = 1;
    // 1.6.6: SIM 1 too (Windows still gets them on its own MBIM path; the service only reads, marks read, deletes)
    if ((t = QmiTlv(b, got, 0x10, &l)) && l >= 5 && gSmsPendN < SMS_PEND) {
        gSmsPend[gSmsPendN].Sim = (BYTE)(gC->Sub + 1); gSmsPend[gSmsPendN].Storage = t[0]; gSmsPend[gSmsPendN].Index = t[1] | t[2] << 8 | t[3] << 16 | (DWORD)t[4] << 24; gSmsPendN++;
    }
    if ((t = QmiTlv(b, got, 0x11, &l)) && l >= 8 && l - 8u >= (unsigned)(t[6] | t[7] << 8) && (t[6] | t[7] << 8) <= 200 && gSmsRawN < SMS_PEND) {
        int k = gSmsRawN++;
        gSmsRawSim[k] = (BYTE)(gC->Sub + 1); gSmsRawAck[k] = t[0]; gSmsRawFmt[k] = t[5]; gSmsRawTxn[k] = t[1] | t[2] << 8 | t[3] << 16 | (DWORD)t[4] << 24; gSmsRawLen[k] = t[6] | t[7] << 8;
        memcpy(gSmsRaw[k], t + 8, gSmsRawLen[k]);
    }
}
static BYTE gInd[1024];                                 // 1.2: last USSD indication (0x3E) met on the way, for the modem thread
static DWORD gIndLen;

static DWORD gWokeMsg;                                  // 1.3.3: the message that ended the last idle wait (0 = none)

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

static void IpcClose(void)
{
    DWORD got;
    if (gIpc == INVALID_HANDLE_VALUE) return;
    Io(0x122023, NULL, 0, NULL, 0, &got, 2000);
    CloseHandle(gIpc); gIpc = INVALID_HANDLE_VALUE; gWmsPort = 0; gC->NasPort = 0; gC->UimPort = 0; gC->Bound = 0;
}

static int RequestTo(DWORD node, DWORD port, WORD msg, const BYTE* tlv, DWORD tlvLen, DWORD ms);
static BYTE gRx[8192];
static DWORD gRxLen;

// 1.5: finds a QMI service (the low byte of the instance is the version, so the versions are tried); 0 = found.
static int FindService(DWORD svc, DWORD* node, DWORD* port)
{
    DWORD got, v;
    for (v = 0; v < 8; v++) {
        DWORD in[4] = { svc, v, 0xFF, 1 }, out[2 + 4] = { 0 };
        if (Io(0x122008, in, sizeof in, out, sizeof out, &got, 5000) && out[1]) { *node = out[4]; *port = out[5]; return 0; }
    }
    return -1;
}
// 1.5: BIND_SUBSCRIPTION of a service to the SIM of the client (VOICE 0x44, NAS 0x45, WMS 0x4C; TLV 0x01 = subscription,
// as m52qmi v6 on the phone 18.12). Returns the QMI result (0 = bound).
static DWORD Bind(DWORD node, DWORD port, WORD msg)
{
    BYTE tlv[4] = { 1, 1, 0, 0 };
    tlv[3] = (BYTE)gC->Sub;
    return RequestTo(node, port, msg, tlv, sizeof tlv, 5000) ? 0xFFFF : QmiResult(gRx, gRxLen);
}

// Opens the router and finds QMI VOICE (service 9; the low byte of the instance is the version, so the versions are tried).
// 1.5: binds VOICE to the SIM of the client. SIM 1 stays unbound if the bind fails (one SIM, as 1.4); SIM 2 needs it.
static BOOL IpcOpen(void)
{
    DWORD got, v, e;
    gIpc = CreateFileW(L"\\\\.\\IPC", GENERIC_READ | GENERIC_WRITE, 3, NULL, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, NULL);
    if (gIpc == INVALID_HANDLE_VALUE) { Log("open \\\\.\\IPC: error %u", GetLastError()); return FALSE; }
    if (!Io(0x12201F, NULL, 0, NULL, 0, &got, 5000)) { Log("IPC client port: error %u", GetLastError()); IpcClose(); return FALSE; }
    for (v = 0; v < 8; v++) {
        DWORD in[4] = { 9, v, 0xFF, 1 }, out[2 + 4] = { 0 };
        if (Io(0x122008, in, sizeof in, out, sizeof out, &got, 5000) && out[1]) {
            gNode = out[4]; gPort = out[5]; Log("SIM %d VOICE: instance %x node %x port %x", gC->Sub + 1, out[3], gNode, gPort);
            e = Bind(gNode, gPort, 0x44);
            gC->Bound = !e;
            Log("SIM %d VOICE bind: result %x error %x", gC->Sub + 1, e >> 16, e & 0xFFFF);
            if (!e || !gC->Sub) return TRUE;
            IpcClose();
            return FALSE;
        }
    }
    Log("SIM %d VOICE not found", gC->Sub + 1);
    IpcClose();
    return FALSE;
}

// One request to VOICE; the response stays in gRx. Indications on the way are skipped (the calls are polled).
static int RequestTo(DWORD node, DWORD port, WORD msg, const BYTE* tlv, DWORD tlvLen, DWORD ms)
{
    static WORD txn = 1;
    BYTE buf[512];                                      // 1.6: an SMS part
    DWORD got, t0 = GetTickCount(), size;
    WORD my = txn++;
    BOOL ok;
    if (!txn) txn = 1;
    if (tlvLen > sizeof buf - 15) return -1;
    memcpy(buf, &node, 4); memcpy(buf + 4, &port, 4);
    buf[8] = 0; buf[9] = (BYTE)my; buf[10] = (BYTE)(my >> 8); buf[11] = (BYTE)msg; buf[12] = (BYTE)(msg >> 8);
    buf[13] = (BYTE)tlvLen; buf[14] = (BYTE)(tlvLen >> 8);
    memcpy(buf + 15, tlv, tlvLen);
    ResetEvent(gOv.hEvent);
    ok = WriteFile(gIpc, buf, 15 + tlvLen, &got, &gOv);
    if (!ok && GetLastError() == ERROR_IO_PENDING) ok = GetOverlappedResult(gIpc, &gOv, &got, TRUE);
    if (!ok) { Log("write msg %x: error %u", msg, GetLastError()); return -1; }
    while (GetTickCount() - t0 < ms) {
        if (!Io(0x122017, NULL, 0, NULL, 0, &size, ms - (GetTickCount() - t0))) { if (GetLastError() != ERROR_TIMEOUT) Log("wait msg %x: error %u", msg, GetLastError()); return -1; }
        if (size < 15 || size > sizeof gRx) continue;
        ResetEvent(gOv.hEvent);
        ok = ReadFile(gIpc, gRx, size, &got, &gOv);
        if (!ok && GetLastError() == ERROR_IO_PENDING) ok = GetOverlappedResult(gIpc, &gOv, &got, TRUE);
        if (!ok) { Log("read: error %u", GetLastError()); return -1; }
        if (got > sizeof gRx) return -1;
        gRxLen = got;
        if (got >= 15 && gRx[8] == 2 && (gRx[9] | gRx[10] << 8) == my) return 0;
        NoteInd(gRx, got);                              // 1.4: "new SMS" met on the way
        if (got >= 15 && got <= sizeof gInd && gRx[8] == 4 && !FromWms(gRx) && (gRx[11] | gRx[12] << 8) == 0x3E) {
            memcpy(gInd, gRx, got); gIndLen = got;
            if (UssdIndStops(msg, gRx, got)) return 1;  // 1.2.2: the answer of a USSD request came as the indication
        }
    }
    Log("msg %x: no response", msg);
    return -1;
}
#define Request(m, t, l, ms) RequestTo(gNode, gPort, m, t, l, ms)

// 1.4: finds QMI WMS (service 5) and asks it for the indication of a new SMS: SET_EVENT_REPORT (0x0001), TLV 0x10 = 1.
// Only the indication: the messages stay for Windows (its modem stack reads them). No WMS = no SMS wake, calls work.
static void WmsRegister(void)
{
    DWORD err, node, port;
    static const BYTE tlv[4] = { 0x10, 1, 0, 1 };
    gWmsPort = 0;
    if (FindService(5, &node, &port)) { Log("SIM %d WMS not found", gC->Sub + 1); return; }
    if (gC->Bound) {                                    // 1.5: the SMS of this SIM (unbound = as 1.4)
        err = Bind(node, port, 0x4C);
        Log("SIM %d WMS bind: result %x error %x", gC->Sub + 1, err >> 16, err & 0xFFFF);
        if (err && gC->Sub) return;
    }
    err = RequestTo(node, port, 0x0001, tlv, sizeof tlv, 5000) ? 0xFFFF : QmiResult(gRx, gRxLen);
    Log("SIM %d WMS event report: result %x error %x", gC->Sub + 1, err >> 16, err & 0xFFFF);
    if (!err) { gWmsNode = node; gWmsPort = port; }
}

// 1.5: QMI NAS (service 3) of the SIM, bound to it, for the network and the bars of the window. No NAS = no "N" line data.
static void NasOpen(void)
{
    DWORD err, node, port;
    gC->NasPort = 0;
    if (FindService(3, &node, &port)) { Log("SIM %d NAS not found", gC->Sub + 1); return; }
    if (gC->Bound) {
        err = Bind(node, port, 0x45);
        Log("SIM %d NAS bind: result %x error %x", gC->Sub + 1, err >> 16, err & 0xFFFF);
        if (err && gC->Sub) return;
    }
    gC->NasNode = node; gC->NasPort = port;
}

// ---- pipe clients --------------------------------------------------------------------------------------------------
#define MAX_CLIENTS 4
static HANDLE gClient[MAX_CLIENTS];
static CRITICAL_SECTION gClientLock;
static char gNetLine[2][32] = { "N 1 -\n", "N 2 -\n" };     // 1.5
static char gStateLine[MAX_LINE + 2] = "S 0\n", gModemLine[8] = "M 0\n", gMuteLine[8] = "U 0\n", gSpkLine[8] = "P 0\n", gVolLine[8] = "V 8\n", gBridgeLine[8] = "B 0\n";

// The pipe is overlapped: a read waiting in one thread must not hold up a write from another (synchronous handles do).
static BOOL PipeIo(HANDLE h, int write, void* b, DWORD n, DWORD* got, DWORD ms)
{
    OVERLAPPED o; BOOL ok; DWORD w = 0;
    memset(&o, 0, sizeof o);
    if (!(o.hEvent = CreateEventW(NULL, TRUE, FALSE, NULL))) return FALSE;
    ok = write ? WriteFile(h, b, n, NULL, &o) : ReadFile(h, b, n, NULL, &o);
    if (ok || GetLastError() == ERROR_IO_PENDING) {
        if (WaitForSingleObject(o.hEvent, ms) != WAIT_OBJECT_0) CancelIoEx(h, &o);
        ok = GetOverlappedResult(h, &o, &w, TRUE);
    }
    CloseHandle(o.hEvent);
    if (got) *got = w;
    return ok;
}
static void Send(HANDLE h, const char* s) { PipeIo(h, 1, (void*)s, (DWORD)PlStrLen(s), NULL, 2000); }
static void Broadcast(const char* s)
{
    int i;
    EnterCriticalSection(&gClientLock);
    for (i = 0; i < MAX_CLIENTS; i++) if (gClient[i]) Send(gClient[i], s);
    LeaveCriticalSection(&gClientLock);
}

// Commands of the clients go to the modem thread through a small queue.
#define QUEUE 8
static struct { char Cmd; char Number[MAX_NUMBER + 1]; unsigned Id; } gQueue[QUEUE];
static int gQHead, gQTail;
static HANDLE gQEvent, gStop;

static int SetTorch(unsigned want);                   // 1.3, below

// 1.6: SMS of SIM 2 known to the service (parts as the modem keeps them), for every window. Under gClientLock.
#define SMS_STORE 160
static SMSPART gSms[SMS_STORE];
static int gSmsN;
static unsigned short gSmsOut[SMS_MAX_UNITS]; static int gSmsOutN, gSmsOutBusy, gSmsOutSim;     // the text and SIM of a "G" in the queue
static void SmsSendAll(HANDLE h)                       // gClientLock held
{
    static char l[SMS_LINE + 2]; int i;
    Send(h, "E\n");
    for (i = 0; i < gSmsN; i++) { FormatSmsLine(&gSms[i], l); Send(h, l); }
}
static void SmsPut(const SMSPART* s)                   // add or replace by id, tell the windows
{
    static char l[SMS_LINE + 2]; int i;
    EnterCriticalSection(&gClientLock);
    for (i = 0; i < gSmsN && gSms[i].Id != s->Id; i++);
    if (i == gSmsN && gSmsN == SMS_STORE) i = -1;       // full: the window shows what it has
    if (i >= 0) { gSms[i] = *s; if (i == gSmsN) gSmsN++; FormatSmsLine(s, l); }
    LeaveCriticalSection(&gClientLock);
    if (i >= 0) Broadcast(l);
}
static void SmsDrop(unsigned id)
{
    char l[16]; int i;
    EnterCriticalSection(&gClientLock);
    for (i = 0; i < gSmsN && gSms[i].Id != id; i++);
    if (i < gSmsN) { gSms[i] = gSms[--gSmsN]; }
    LeaveCriticalSection(&gClientLock);
    l[0] = 'J'; l[1] = ' '; i = 2 + PlPutNum(l + 2, id); l[i++] = '\n'; l[i] = 0;
    Broadcast(l);
}

static DWORD WINAPI ClientThread(void* p)
{
    HANDLE h = p; static char lines[MAX_CLIENTS][MAX_PIPE + 2]; char* line; char buf[64]; int n = 0, slot = -1, i; DWORD got, k;     // 1.6: long lines ("G" an SMS)
    EnterCriticalSection(&gClientLock);
    for (i = 0; i < MAX_CLIENTS && slot < 0; i++) if (!gClient[i]) slot = i;
    if (slot >= 0) { gClient[slot] = h; Send(h, gModemLine); Send(h, gStateLine); Send(h, gMuteLine); Send(h, gSpkLine); Send(h, gVolLine); Send(h, gBridgeLine); Send(h, gNetLine[0]); Send(h, gNetLine[1]); SmsSendAll(h); }
    LeaveCriticalSection(&gClientLock);
    if (slot < 0) { Log("too many windows"); DisconnectNamedPipe(h); CloseHandle(h); return 0; }
    line = lines[slot];
    while (PipeIo(h, 0, buf, sizeof buf, &got, INFINITE) && got) for (k = 0; k < got; k++) {
        char c = buf[k];
        if (c == '\r') continue;
        if (c != '\n') { if (n < MAX_PIPE + 1) line[n++] = c; else n = MAX_PIPE + 2; continue; }
        if (n < MAX_PIPE + 2) {
            char number[MAX_NUMBER + 1]; unsigned id = 0; char cmd;
            line[n] = 0;
            cmd = ParseCommand(line, number, &id);
            if (line[0] == 'G') {                       // 1.6: SMS on SIM 2: the text waits in gSmsOut, the command in the queue
                static unsigned short u[SMS_MAX_UNITS]; int un = 0, sim = 2;
                EnterCriticalSection(&gClientLock);
                cmd = !gSmsOutBusy && ParseSmsSend(line, &sim, number, u, &un) ? 'G' : 0;
                if (cmd) { gSmsOutBusy = 1; gSmsOutN = un; gSmsOutSim = sim; memcpy(gSmsOut, u, (size_t)un * 2); }
                LeaveCriticalSection(&gClientLock);
                if (!cmd) { Log("sms 2: not taken (busy or malformed)"); Send(h, "R G ffff\n"); n = 0; continue; }
            }
            if (!cmd) { Log("bad command from the window"); Send(h, "R ? ffff\n"); }
            else if (cmd == 'L') {                      // 1.3: the torch needs no modem, answered here
                int t = SetTorch(id); char a[8] = "L 0\n";
                if (t < 0) Send(h, "R L ffff\n"); else { a[2] = (char)('0' + t); Send(h, a); }
            } else {
                EnterCriticalSection(&gClientLock);
                if ((gQHead + 1) % QUEUE != gQTail) {
                    gQueue[gQHead].Cmd = cmd; gQueue[gQHead].Id = id;
                    for (i = 0; i <= MAX_NUMBER; i++) gQueue[gQHead].Number[i] = cmd == 'D' || cmd == 'W' || cmd == 'G' ? number[i] : 0;
                    gQHead = (gQHead + 1) % QUEUE;
                } else if (cmd == 'G') gSmsOutBusy = 0;
                LeaveCriticalSection(&gClientLock);
                SetEvent(gQEvent);
            }
        }
        n = 0;
    }
    EnterCriticalSection(&gClientLock);
    gClient[slot] = NULL;
    LeaveCriticalSection(&gClientLock);
    DisconnectNamedPipe(h); CloseHandle(h);
    return 0;
}

// Only SYSTEM, administrators and the user at the screen may open the pipe.
static DWORD WINAPI PipeThread(void* p)
{
    SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, FALSE };
    (void)p;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:P(A;;GA;;;SY)(A;;GA;;;BA)(A;;GRGW;;;IU)", SDDL_REVISION_1, &sa.lpSecurityDescriptor, NULL)) {
        Log("pipe security: error %u", GetLastError()); return 0;
    }
    for (;;) {
        OVERLAPPED o; BOOL ok; DWORD w;
        HANDLE h = CreateNamedPipeW(L"\\\\.\\pipe\\m52phone", PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED, PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
            PIPE_UNLIMITED_INSTANCES, 4096, 4096, 0, &sa);
        if (h == INVALID_HANDLE_VALUE) { Log("pipe: error %u", GetLastError()); if (WaitForSingleObject(gStop, 5000) == WAIT_OBJECT_0) return 0; continue; }
        memset(&o, 0, sizeof o); o.hEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
        ok = ConnectNamedPipe(h, &o);
        if (!ok && GetLastError() == ERROR_IO_PENDING) ok = GetOverlappedResult(h, &o, &w, TRUE);
        else if (!ok && GetLastError() == ERROR_PIPE_CONNECTED) ok = TRUE;
        if (o.hEvent) CloseHandle(o.hEvent);
        if (ok) {
            HANDLE t = CreateThread(NULL, 0, ClientThread, h, 0, NULL);
            if (t) CloseHandle(t); else CloseHandle(h);
        } else CloseHandle(h);
    }
}

// ---- calls ---------------------------------------------------------------------------------------------------------
static int gVoice = -1;                                 // last value written to VoiceCall, -1 = not yet
static void SetVoice(int on)                            // 1.5: 0, or the SIM of the call (1, 2) for m52audio 1.4.2
{
    DWORD v = (DWORD)on; LONG r;
    if (gVoice == on) return;
    r = RegSetKeyValueW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Services\\m52audio\\Parameters", L"VoiceCall", REG_DWORD, &v, sizeof v);
    Log("VoiceCall = %u%s", v, r ? " failed" : "");
    if (!r) gVoice = on;
}

static int gMute = -1;
static void SetMute(int on)
{
    DWORD v = (DWORD)on; LONG r;
    if (gMute == on) return;
    r = RegSetKeyValueW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Services\\m52audio\\Parameters", L"VoiceMute", REG_DWORD, &v, sizeof v);
    Log("VoiceMute = %u%s", v, r ? " failed" : "");
    if (r) return;
    gMute = on; gMuteLine[2] = (char)('0' + on);
    Broadcast(gMuteLine);
}

// 1.1: loud speaker (VoiceSpeaker) and volume levels of the earpiece and the loud speaker (VoiceVolumeEar, VoiceVolumeSpeaker) for m52audio 1.3.3.
// The levels stay in the registry from call to call; "V n" always tells the level of the route in use.
#define AUDIO_PARAMS L"SYSTEM\\CurrentControlSet\\Services\\m52audio\\Parameters"
static int gSpeaker = -1, gVolEar = -1, gVolSpk = -1;
static void VolLine(void)
{
    int v = gSpeaker == 1 ? gVolSpk : gVolEar;
    wsprintfA(gVolLine, "V %d\n", v);
    Broadcast(gVolLine);
}
static int ReadLevel(const WCHAR* name, int def)
{
    DWORD v = 0, n = sizeof v;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, AUDIO_PARAMS, name, RRF_RT_REG_DWORD, NULL, &v, &n)) return def;
    return v > VOL_LEVELS ? VOL_LEVELS : (int)v;
}
static void SetSpeaker(int on)
{
    DWORD v = (DWORD)on; LONG r;
    if (gSpeaker == on) return;
    r = RegSetKeyValueW(HKEY_LOCAL_MACHINE, AUDIO_PARAMS, L"VoiceSpeaker", REG_DWORD, &v, sizeof v);
    Log("VoiceSpeaker = %u%s", v, r ? " failed" : "");
    if (r) return;
    gSpeaker = on; gSpkLine[2] = (char)('0' + on);
    Broadcast(gSpkLine);
    VolLine();
}
static int SetVolume(int level)                     // for the route in use
{
    DWORD v = (DWORD)level; LONG r; const WCHAR* name = gSpeaker == 1 ? L"VoiceVolumeSpeaker" : L"VoiceVolumeEar";
    r = RegSetKeyValueW(HKEY_LOCAL_MACHINE, AUDIO_PARAMS, name, REG_DWORD, &v, sizeof v);
    Log("%s = %u%s", gSpeaker == 1 ? "VoiceVolumeSpeaker" : "VoiceVolumeEar", v, r ? " failed" : "");
    if (r) return -1;
    if (gSpeaker == 1) gVolSpk = level; else gVolEar = level;
    VolLine();
    return 0;
}

// 1.2: headset bridge of m52audio 1.4 (0 off, 1 the other side to the headphones, 2 both directions). The window chooses it by
// the Windows devices; the driver uses it only while the voice path runs on the earpiece route.
static int gBridge = -1;
static void SetBridge(int mode)
{
    DWORD v = (DWORD)mode; LONG r;
    if (gBridge == mode) return;
    r = RegSetKeyValueW(HKEY_LOCAL_MACHINE, AUDIO_PARAMS, L"VoiceBridge", REG_DWORD, &v, sizeof v);
    Log("VoiceBridge = %u%s", v, r ? " failed" : "");
    if (r) return;
    gBridge = mode; gBridgeLine[2] = (char)('0' + mode);
    Broadcast(gBridgeLine);
}

// 1.3: torch of SM5714 v4 (SM5714Pmic\Parameters\TorchOn, read by the driver every poll). Only the service may write HKLM,
// so m52torch.exe (Start menu "Фонарик") asks it with "L 0|1|2" (off, on, toggle); the answer is "L <TorchOn now>".
#define TORCH_PARAMS L"SYSTEM\\CurrentControlSet\\Services\\SM5714Pmic\\Parameters"
static int SetTorch(unsigned want)
{
    DWORD v = 0, n = sizeof v; LONG r;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, TORCH_PARAMS, L"TorchState", RRF_RT_REG_DWORD, NULL, &v, &n)) { Log("torch: no TorchState, SM5714 v4 not running"); return -1; }
    n = sizeof v; v = 0;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, TORCH_PARAMS, L"TorchOn", RRF_RT_REG_DWORD, NULL, &v, &n)) v = 0;
    v = want == 2 ? v != 1 : want;
    r = RegSetKeyValueW(HKEY_LOCAL_MACHINE, TORCH_PARAMS, L"TorchOn", REG_DWORD, &v, sizeof v);
    Log("TorchOn = %u%s", v, r ? " failed" : "");
    return r ? -1 : (int)v;
}

// 1.2: USSD. The answer comes in the response of ORIG_USSD, or later as the indication 0x3E (then also a question of a menu:
// the next "W" is the reply, ANSWER_USSD). Texts never reach the log (a balance is private), only their length.
static int gUssdOpen, gUssdSim;                         // 1.5: the SIM of the open session (0, 1)
static char gUssdLine[MAX_PIPE + 2];
static int UssdShow(const BYTE* m, DWORD n, int ind)
{
    unsigned short u[MAX_USSD]; int k = UssdText(m, n, ind, u, MAX_USSD), wait = ind && UssdWaits(m, n);
    if (!k && !ind) return 0;                           // the answer comes as an indication
    gUssdOpen = wait;
    FormatUssd(wait, u, k, gUssdLine);
    Log("ussd answer: %d characters%s", k, wait ? ", waits for a reply" : "");
    Broadcast(gUssdLine);
    return 1;
}

// ---- 1.6: SMS of SIM 2 on the client of subscription 1 (phone_sms.h) --------------------------------------------------
static int WmsOn(int k, WORD msg, const BYTE* tlv, DWORD len, DWORD ms)    // a request to WMS of SIM k + 1; 0 = answered
{
    QCLIENT *c = &gQ[k], *keep = gC; int r;
    if (c->Ipc == INVALID_HANDLE_VALUE || !c->WmsPort) return -1;
    gC = c; r = RequestTo(c->WmsNode, c->WmsPort, msg, tlv, len, ms); gC = keep;     // on the router handle of SIM 2
    return r;
}
#define Wms2(m, t, l, ms) WmsOn(1, m, t, l, ms)
// Reads one stored message of SIM sim (1, 2); returns 0 if it is shown, 1 if not an SMS of ours, -1 on an error.
static int SmsRead(int sim, BYTE storage, DWORD index)
{
    BYTE t[12] = { 1, 5, 0, 0, 0, 0, 0, 0, 0x10, 1, 0, 1 }; unsigned l; const BYTE* d; SMSPART sp; int r;
    t[3] = storage; memcpy(t + 4, &index, 4);
    if (WmsOn(sim - 1, 0x22, t, sizeof t, 5000) || QmiResult(gRx, gRxLen) || !(d = QmiTlv(gRx, gRxLen, 1, &l)) || l < 4 || 4u + (d[2] | d[3] << 8) > l) {
        Log("sms %d read %u.%u: error", sim, storage, index); return -1;
    }
    r = d[1] == 6 ? SmsDecode(d + 4, (unsigned)(d[2] | d[3] << 8), &sp) : 1;
    if (r) return r;
    sp.Id = SmsStoreId(sim, storage, index); sp.Tag = d[0] == 1; sp.Sim = (unsigned char)sim;     // 1 = MT not read (a sent one is 2 or 3)
    SmsPut(&sp);
    return 0;
}
static void SmsBroadcastAll(void)                       // 1.6.6: after a load: every window gets the whole list again
{
    int i;
    EnterCriticalSection(&gClientLock);
    for (i = 0; i < MAX_CLIENTS; i++) if (gClient[i]) SmsSendAll(gClient[i]);
    LeaveCriticalSection(&gClientLock);
}
// All messages of SIM 2 (UIM and NV storage), at the start of its client.
// 1.6.4: gSmsLoaded = the SIM storage was listed. 18.12 the card of SIM 2 was ready only 2 min after the start ("storage: -1"), so the
// list stayed empty; SmsRetry loads again once the card is in and SIM 2 is on a network.
// 1.6.6: per SIM (k = 0, 1): only the stored messages of that SIM are replaced.
static int gSmsLoaded[2], gSmsRetries[2];
static void SmsLoad(int k)
{
    static unsigned idx[SMS_STORE], tag[SMS_STORE]; BYTE st; int n, i, shown = 0, sim = k + 1;
    if (!gQ[k].WmsPort) return;
    gSmsLoaded[k] = 0;
    EnterCriticalSection(&gClientLock);
    for (i = 0; i < gSmsN; ) { int s2; unsigned a, b; if (!SmsIdWhere(gSms[i].Id, &s2, &a, &b) && s2 == sim) gSms[i] = gSms[--gSmsN]; else i++; }
    LeaveCriticalSection(&gClientLock);
    SmsBroadcastAll();                                  // "E" first: the window takes what follows as old, no notifications
    for (st = 0; st < 2; st++) {
        BYTE t[8] = { 1, 1, 0, 0, 0x11, 1, 0, 1 };
        t[3] = st;
        n = WmsOn(k, 0x31, t, sizeof t, 10000) ? -1 : SmsList(gRx, gRxLen, idx, tag, SMS_STORE);
        Log("sms %d storage %u: %d messages", sim, st, n);
        if (st == 0 && n >= 0) gSmsLoaded[k] = 1;      // 1.7.11: the SIM storage must answer (27.12: 5 s after its session it did not yet, the empty NV one did)
        for (i = 0; i < n; i++) if (!SmsRead(sim, st, idx[i])) shown++;
    }
    Log("sms %d: %d shown", sim, shown);
    SmsBroadcastAll();
}
// New messages noted by NoteInd; a transfer only message is kept in memory (SmsMemId) and acknowledged on SIM 2
// (1.6.6: on SIM 1 the ack is left to Windows, whose MBIM path gets the same message; the log tells if one was asked).
static void SmsNew(void)
{
    static unsigned memId;
    while (gSmsPendN) { gSmsPendN--; SmsRead(gSmsPend[gSmsPendN].Sim, gSmsPend[gSmsPendN].Storage, gSmsPend[gSmsPendN].Index); }
    while (gSmsRawN) {
        int k = --gSmsRawN, r, sim = gSmsRawSim[k]; SMSPART sp;
        r = gSmsRawFmt[k] == 6 ? SmsDecodeAny(gSmsRaw[k], gSmsRawLen[k], &sp) : -2;
        Log("sms %d transfer: format %u, %u bytes, first %x %x, decode %d, ack %s", sim, gSmsRawFmt[k], gSmsRawLen[k], gSmsRaw[k][0], gSmsRaw[k][1], r, gSmsRawAck[k] ? "no" : "asked");     // the kind, not the text
        if (!r) { sp.Id = SmsMemId(sim, memId++); sp.Tag = 1; sp.Sim = (unsigned char)sim; SmsPut(&sp); }
        if (!gSmsRawAck[k] && sim == 2) {
            BYTE t[9] = { 1, 6, 0, 0, 0, 0, 0, 1, 1 }; DWORD e;
            memcpy(t + 3, &gSmsRawTxn[k], 4);
            e = Wms2(0x37, t, sizeof t, 5000) ? 0xFFFF : QmiResult(gRx, gRxLen);
            Log("sms 2 transfer ack: result %x error %x", e >> 16, e & 0xFFFF);
        }
    }
}
static DWORD SmsSendNow(const char* number)              // on the SIM of gSmsOutSim
{
    static unsigned ref = 1;
    static BYTE pdu[256], t[3 + 3 + 256];
    int st[SMS_MAX_PARTS + 1], parts, ucs2, k, n; DWORD err = 0; unsigned l; const BYTE* c;
    unsigned short u[SMS_MAX_UNITS]; int un, sim;
    EnterCriticalSection(&gClientLock); un = gSmsOutN; sim = gSmsOutSim; memcpy(u, gSmsOut, (size_t)un * 2); gSmsOutBusy = 0; LeaveCriticalSection(&gClientLock);
    ucs2 = SmsNeedsUcs2(u, un); parts = SmsSplit(u, un, ucs2, st);
    ref = (ref + 1) & 255;
    for (k = 0; k < parts && !err; k++) {
        n = SmsSubmit(number, u, st[k], st[k + 1], ucs2, parts, k + 1, ref, pdu);
        t[0] = 1; t[1] = (BYTE)(n + 3); t[2] = (BYTE)((n + 3) >> 8); t[3] = 6; t[4] = (BYTE)n; t[5] = (BYTE)(n >> 8); memcpy(t + 6, pdu, (size_t)n);
        err = WmsOn(sim - 1, 0x20, t, 6 + (DWORD)n, 60000) ? 0xFFFF : QmiResult(gRx, gRxLen);
        if (err && err != 0xFFFF && (c = QmiTlv(gRx, gRxLen, 0x12, &l)) && l >= 3) Log("sms %d send: rp cause %u tp cause %u", sim, c[0] | c[1] << 8, c[2]);
    }
    Log("sms %d send: %d parts, %s, result %x error %x", sim, parts, ucs2 ? "ucs2" : "7 bit", err >> 16, err & 0xFFFF);
    return err;
}
static DWORD SmsTag(unsigned id, int del)
{
    unsigned st, ix; DWORD index, e = 0; BYTE storage; int sim;
    if (!SmsIdWhere(id, &sim, &st, &ix) && st < 2) {    // 1.6.6: the SIM of the id
        storage = (BYTE)st; index = ix;
        if (del) { BYTE t[15] = { 1, 1, 0, 0, 0x10, 4, 0, 0, 0, 0, 0, 0x12, 1, 0, 1 }; t[3] = storage; memcpy(t + 7, &index, 4); e = WmsOn(sim - 1, 0x24, t, sizeof t, 10000) ? 0xFFFF : QmiResult(gRx, gRxLen); }
        else { BYTE t[13] = { 1, 6, 0, 0, 0, 0, 0, 0, 0, 0x10, 1, 0, 1 }; t[3] = storage; memcpy(t + 4, &index, 4); t[8] = 0; e = WmsOn(sim - 1, 0x23, t, sizeof t, 10000) ? 0xFFFF : QmiResult(gRx, gRxLen); }
        Log("sms %d %s %u.%u: result %x error %x", sim, del ? "delete" : "read", storage, index, e >> 16, e & 0xFFFF);
    }
    if (e) return e;
    if (del) SmsDrop(id);
    else {
        SMSPART sp; int i, f = 0;
        EnterCriticalSection(&gClientLock);
        for (i = 0; i < gSmsN; i++) if (gSms[i].Id == id) { gSms[i].Tag = 0; sp = gSms[i]; f = 1; }
        LeaveCriticalSection(&gClientLock);
        if (f) SmsPut(&sp);
    }
    return 0;
}

// 1.5: the client of a SIM (0, 1) for a command; NULL (and a log line) if that SIM is not open.
static int UseSim(int k)
{
    if (k < 0 || k > 1 || gQ[k].Ipc == INVALID_HANDLE_VALUE) { Log("SIM %d not open", k + 1); return 0; }
    Use(k);
    return 1;
}

static DWORD gAnsweredAt;                               // 1.6.1: tick of the last answer (0 = none)
static void DoCommand(char cmd, const char* number, unsigned id, const CALLS* calls)
{
    BYTE tlv[3 + MAX_NUMBER]; DWORD err; char line[24]; int i, n, sim = (int)(id >> 8);
    QCLIENT* keep = gC;
    if ((cmd == 'D' || cmd == 'W') && !UseSim(cmd == 'W' && gUssdOpen ? gUssdSim : (int)id)) err = 0xFFFF;
    else if ((cmd == 'A' || cmd == 'T') && !UseSim(sim)) err = 0xFFFF;
    else if (cmd == 'X' && gUssdOpen && !UseSim(gUssdSim)) { err = 0xFFFF; gUssdOpen = 0; }
    else if (cmd == 'D') {
        if (gUssdOpen) {                                // 1.5.1: the menu of the network goes before a call
            QCLIENT* c = gC; DWORD e = 0xFFFF;
            if (UseSim(gUssdSim)) e = Request(0x3C, NULL, 0, 10000) ? 0xFFFF : QmiResult(gRx, gRxLen);
            Log("ussd cancel before the call: result %x error %x", e >> 16, e & 0xFFFF);
            gUssdOpen = 0; gC = c;
        }
        n = PlStrLen(number);
        tlv[0] = 1; tlv[1] = (BYTE)n; tlv[2] = 0;
        for (i = 0; i < n; i++) tlv[3 + i] = (BYTE)number[i];
        err = Request(0x20, tlv, 3 + (DWORD)n, 40000) ? 0xFFFF : QmiResult(gRx, gRxLen);
        Log("dial %s on SIM %d: %x", number, gC->Sub + 1, err);
        if (!err) SetVoice(gC->Sub + 1);                          // the ring back tone comes through the voice path
    } else if (cmd == 'A') {
        tlv[0] = 1; tlv[1] = 1; tlv[2] = 0; tlv[3] = (BYTE)id;
        err = Request(0x22, tlv, 4, 10000) ? 0xFFFF : QmiResult(gRx, gRxLen);
        Log("answer %u on SIM %d: %x", id & 255, gC->Sub + 1, err);
        if (!err) { SetVoice(gC->Sub + 1); gAnsweredAt = GetTickCount(); }    // 1.6.1: kept on while the modem still says "incoming"
    } else if (cmd == 'T') {                            // key tone: start, 150 ms, stop (QMI VOICE START/STOP_CONT_DTMF)
        tlv[0] = 1; tlv[1] = 2; tlv[2] = 0; tlv[3] = (BYTE)id; tlv[4] = (BYTE)number[0];
        err = Request(0x29, tlv, 5, 5000) ? 0xFFFF : QmiResult(gRx, gRxLen);
        Sleep(150);
        tlv[1] = 1;
        if (Request(0x2A, tlv, 4, 5000) && !err) err = 0xFFFF;
        else if (!err) err = QmiResult(gRx, gRxLen);
        Log("tone %u on SIM %d: %x", id & 255, gC->Sub + 1, err);
    } else if (cmd == 'U') {
        SetMute((int)id);
        err = gMute == (int)id ? 0 : 0xFFFF;
    } else if (cmd == 'P') {
        SetSpeaker((int)id);
        err = gSpeaker == (int)id ? 0 : 0xFFFF;
    } else if (cmd == 'V') {
        err = SetVolume((int)id) ? 0xFFFF : 0;
    } else if (cmd == 'B') {
        SetBridge((int)id);
        err = gBridge == (int)id ? 0 : 0xFFFF;
    } else if (cmd == 'W') {                            // USSD: a new request, or the reply in an open session
        BYTE t[5 + MAX_NUMBER]; WORD msg = gUssdOpen ? 0x3B : 0x3A;
        DWORD len = UssdRequest(number, t);
        int r;
        gIndLen = 0; gUssdSim = gC->Sub;
        Log("ussd %s on SIM %d: sent", msg == 0x3B ? "reply" : "request", gC->Sub + 1);
        r = Request(msg, t, len, 40000);
        if (r == 1) {                                   // 1.2.2: the text came as the indication (a menu): no error, shown now
            DWORD k = gIndLen; gIndLen = 0; err = 0;
            Log("ussd %s: answer came as an indication", msg == 0x3B ? "reply" : "request");
            UssdShow(gInd, k, 1);
        } else {
            err = r ? 0xFFFF : QmiResult(gRx, gRxLen);
            Log("ussd %s: result %x error %x", msg == 0x3B ? "reply" : "request", err >> 16, err & 0xFFFF);      // split: the log hides 5 digits in a row
            if (err) gUssdOpen = 0; else if (UssdShow(gRx, gRxLen, 0)) gIndLen = 0;      // the same answer is not shown twice
        }
    } else if (cmd == 'G') {                            // 1.6: SMS on SIM 2
        err = SmsSendNow(number);
    } else if (cmd == 'K' || cmd == 'O') {
        err = SmsTag(id, cmd == 'O');
    } else if (cmd == 'X') {                            // the window closed the question of the network
        err = 0;
        if (gUssdOpen) { err = Request(0x3C, NULL, 0, 10000) ? 0xFFFF : QmiResult(gRx, gRxLen); Log("ussd cancel: result %x error %x", err >> 16, err & 0xFFFF); }
        gUssdOpen = 0;
    } else {                                            // hang up or reject; id 0 = every call (1.5: of both SIMs)
        err = 0;
        for (i = 0; i < calls->Count; i++) {
            DWORD e; int k = calls->Call[i].Sim == 2;
            if (id && (calls->Call[i].Id != (id & 255) || k != sim)) continue;
            if (!UseSim(k)) { err = 0xFFFF; continue; }
            tlv[0] = 1; tlv[1] = 1; tlv[2] = 0; tlv[3] = calls->Call[i].Id;
            e = Request(0x21, tlv, 4, 10000) ? 0xFFFF : QmiResult(gRx, gRxLen);
            Log("end %u on SIM %d: %x", calls->Call[i].Id, k + 1, e);
            if (e) err = e;
        }
    }
    gC = keep;
    FormatResult(cmd, err, line);
    Broadcast(line);
}

// 1.3.2: a call keeps the system out of Modern Standby: a power request (system + display required) besides the old execution state.
// On 14.12 the phone went back to sleep 3 s into a ringing call and the call was lost.
static HANDLE gPowerReq;
static void KeepAwake(int on)
{
    if (!gPowerReq) {
        REASON_CONTEXT rc;
        rc.Version = POWER_REQUEST_CONTEXT_VERSION; rc.Flags = POWER_REQUEST_CONTEXT_SIMPLE_STRING; rc.Reason.SimpleReasonString = L"m52phone: call";
        gPowerReq = PowerCreateRequest(&rc);
        if (gPowerReq == INVALID_HANDLE_VALUE) gPowerReq = NULL;
    }
    SetThreadExecutionState(ES_CONTINUOUS | (on ? ES_SYSTEM_REQUIRED : 0));
    if (gPowerReq) {
        if (on) { PowerSetRequest(gPowerReq, PowerRequestSystemRequired); PowerSetRequest(gPowerReq, PowerRequestDisplayRequired); }
        else { PowerClearRequest(gPowerReq, PowerRequestSystemRequired); PowerClearRequest(gPowerReq, PowerRequestDisplayRequired); }
    }
    Log("keep awake %d%s", on, gPowerReq ? "" : " (no power request)");
}

// 1.3.3: waits up to ms for the stop, a command of a window or a message of the modem. Before, only a timer waited here,
// and in Modern Standby the timers of the service are put off: an incoming call was seen only after the power button.
// Now the IOCTL "size of the next message" (0x122017, it does not take the message) stays pending, so the message of the
// modem completes it and wakes the service. The message is read here (a USSD indication is kept as in Request).
// Returns 1 on the stop.
// 1.5: the wait stays pending on the router handle of each open SIM client; the first message wins, the other wait goes.
static int IdleWait(HANDLE* w, DWORD ms)
{
    HANDLE h[4]; int map[4], nh = 2, k, i, ready = -1; DWORD size[2] = { 0, 0 }, got, r = WAIT_TIMEOUT;
    BOOL ok; QCLIENT* keep = gC;
    h[0] = w[0]; h[1] = w[1];
    gWokeMsg = 0;
    for (k = 0; k < 2 && ready < 0; k++) {
        QCLIENT* c = &gQ[k];
        if (c->Ipc == INVALID_HANDLE_VALUE || !c->OvW.hEvent) continue;
        ResetEvent(c->OvW.hEvent);
        ok = DeviceIoControl(c->Ipc, 0x122017, NULL, 0, NULL, 0, &size[k], &c->OvW);
        if (ok) ready = k;                              // a message waits already
        else if (GetLastError() == ERROR_IO_PENDING) { map[nh] = k; h[nh++] = c->OvW.hEvent; }
    }
    if (ready < 0) {
        r = WaitForMultipleObjects((DWORD)nh, h, FALSE, ms);
        if (r >= WAIT_OBJECT_0 + 2 && r < WAIT_OBJECT_0 + (DWORD)nh) ready = map[r - WAIT_OBJECT_0];
    }
    for (i = 2; i < nh; i++) {                          // stop, command or time: the waits go; a message stays for Request
        QCLIENT* c = &gQ[map[i]];
        if (map[i] == ready) { if (!GetOverlappedResult(c->Ipc, &c->OvW, &size[ready], FALSE)) ready = -1; }
        else { CancelIoEx(c->Ipc, &c->OvW); GetOverlappedResult(c->Ipc, &c->OvW, &got, TRUE); }
    }
    if (ready < 0) return r == WAIT_OBJECT_0;
    Use(ready);
    if (size[ready] >= 15 && size[ready] <= sizeof gRx) {
        ResetEvent(gOv.hEvent);
        ok = ReadFile(gIpc, gRx, size[ready], &got, &gOv);
        if (!ok && GetLastError() == ERROR_IO_PENDING) ok = GetOverlappedResult(gIpc, &gOv, &got, TRUE);
        if (ok && got >= 15) {
            gRxLen = got;
            gWokeMsg = 0x10000u | gRx[8] << 24 | (DWORD)(gRx[11] | gRx[12] << 8);
            NoteInd(gRx, got);                          // 1.4
            if (got <= sizeof gInd && gRx[8] == 4 && !FromWms(gRx) && (gRx[11] | gRx[12] << 8) == 0x3E) { memcpy(gInd, gRx, got); gIndLen = got; gUssdSim = ready; }
        }
    }
    gC = keep;
    return 0;
}

// 1.3.4: the screen for an incoming call. The service (session 0) cannot give input to the screen, and the window of the
// user is frozen in Modern Standby, so a new process m52wake.exe (next to this exe) is started in the console session:
// the token of the service, its session set to the console session (LocalSystem may), on winsta0\default.
// Waits up to 4 s for it and logs its exit code (see m52wake.c).
// 1.3.6: the kernel driver m52wake.sys (\\.\m52wake, IOCTL 0x8000A000 with ULONG flags -> PoSetSystemState): user present
// (ES_USER_PRESENT 4), then display + system required (2 | 1). Logs each result; no driver = one line, nothing else.
static void WakeDriver(void)
{
    static const ULONG flags[2] = { 4, 3 };
    HANDLE h = CreateFileW(L"\\\\.\\m52wake", GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    DWORD got; int i;
    if (h == INVALID_HANDLE_VALUE) {                    // the driver is on demand start (no risk at boot): start it once
        SC_HANDLE m = OpenSCManagerW(NULL, NULL, SC_MANAGER_CONNECT), v = m ? OpenServiceW(m, L"m52wake", SERVICE_START) : NULL;
        BOOL ok = v && StartServiceW(v, 0, NULL);
        Log("wake driver: start %s %u", ok ? "ok" : "error", ok ? 0 : GetLastError());
        if (v) CloseServiceHandle(v);
        if (m) CloseServiceHandle(m);
        h = CreateFileW(L"\\\\.\\m52wake", GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    }
    if (h == INVALID_HANDLE_VALUE) { Log("wake driver: open error %u", GetLastError()); return; }
    for (i = 0; i < 2; i++) {
        BOOL ok = DeviceIoControl(h, 0x8000A000, (void*)&flags[i], sizeof flags[i], NULL, 0, &got, NULL);
        Log("wake driver: flags %u %s %u", flags[i], ok ? "ok" : "error", ok ? 0 : GetLastError());
    }
    CloseHandle(h);
}

static void WakeScreen(void)
{
    wchar_t path[MAX_PATH + 16]; DWORD n, sid, code = 0xFFFFFFFF, t0 = GetTickCount();
    HANDLE tok = NULL, dup = NULL;
    STARTUPINFOW si; PROCESS_INFORMATION pi;
    n = GetModuleFileNameW(NULL, path, MAX_PATH);
    if (!n || n >= MAX_PATH) { Log("wake: no path"); return; }
    while (n && path[n - 1] != L'\\') n--;
    lstrcpyW(path + n, L"m52wake.exe");
    sid = WTSGetActiveConsoleSessionId();
    if (sid == 0xFFFFFFFF) { Log("wake: no console session"); return; }
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_DUPLICATE | TOKEN_QUERY, &tok)) { Log("wake: token error %u", GetLastError()); return; }
    if (!DuplicateTokenEx(tok, TOKEN_ALL_ACCESS, NULL, SecurityImpersonation, TokenPrimary, &dup)) { Log("wake: duplicate error %u", GetLastError()); CloseHandle(tok); return; }
    CloseHandle(tok);
    if (!SetTokenInformation(dup, TokenSessionId, &sid, sizeof sid)) { Log("wake: session %u error %u", sid, GetLastError()); CloseHandle(dup); return; }
    memset(&si, 0, sizeof si); si.cb = sizeof si; si.lpDesktop = L"winsta0\\default";
    if (!CreateProcessAsUserW(dup, path, NULL, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) { Log("wake: start error %u", GetLastError()); CloseHandle(dup); return; }
    CloseHandle(dup);
    if (WaitForSingleObject(pi.hProcess, 4000) == WAIT_OBJECT_0) GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
    Log("wake: session %u, exit %x, %u ms", sid, code, GetTickCount() - t0);
}

// 1.5: network of each SIM for the window: NAS GET_SYS_INFO (0x4D) and GET_SIG_INFO (0x4F) of its client.
static NET gNet[2];
static void NetShow(int k, const NET* n)
{
    char line[32]; int i, same;
    FormatNet(k + 1, n, line);
    EnterCriticalSection(&gClientLock);
    for (i = 0; line[i] && line[i] == gNetLine[k][i]; i++);
    same = line[i] == gNetLine[k][i];
    if (!same) for (i = 0; (gNetLine[k][i] = line[i]) != 0; i++);
    LeaveCriticalSection(&gClientLock);
    if (!same) { Broadcast(line); line[PlStrLen(line) - 1] = 0; Log("net %s", line); }
}
// 1.6.8: the radio. 18.12 21:41 Windows put the modem to low power in Modern Standby ("Austerity Battery Drain Budget
// Exceeded") and after the wake it stayed so (netsh: requested on, current off; DMS operating mode 1), no network on both SIMs.
// With the screen on, not in airplane mode, the service asks Windows itself: netsh mbn set powerstate interface=* state=on.
static const GUID kDisplayState = { 0x6fe69556, 0x704a, 0x47a0, { 0x8f, 0x24, 0xc2, 0x8d, 0x93, 0x6f, 0xda, 0x47 } };     // GUID_CONSOLE_DISPLAY_STATE
static volatile LONG gDisplayOn = 1, gNetNow;          // the screen (1 until told); gNetNow: poll the networks at once
static DWORD gDmsNode, gDmsPort, gRadioAt; static int gRadioTries;
static int gModemMode = -1;                            // 1.7.6: DMS operating mode seen by RadioCheck (0 online, 1 low power)
static int AirplaneOn(void)
{
    DWORD v = 0, n = sizeof v;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\RadioManagement\\SystemRadioState", NULL, RRF_RT_REG_DWORD, NULL, &v, &n)) return 0;
    return v != 0;
}
// netsh with a command line (writable buffer), waits up to 20 s: its exit code, -1 if it did not end, -2 if it did not start
static int RunNetsh(WCHAR* cmd)
{
    STARTUPINFOW si; PROCESS_INFORMATION pi; DWORD code = 0xFFFFFFFF;
    memset(&si, 0, sizeof si); si.cb = sizeof si;
    if (!CreateProcessW(L"C:\\Windows\\System32\\netsh.exe", cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) { Log("netsh start error %u", GetLastError()); return -2; }
    if (WaitForSingleObject(pi.hProcess, 20000) == WAIT_OBJECT_0) GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    return (int)code;
}
static void RadioCheck(void)                            // in the network poll, on the client of SIM 1
{
    QCLIENT* keep = gC; const BYTE* t; unsigned l; int mode = -1;
    Use(0);
    if (gIpc != INVALID_HANDLE_VALUE && !gDmsPort && FindService(2, &gDmsNode, &gDmsPort)) gDmsPort = 0;
    if (gIpc != INVALID_HANDLE_VALUE && gDmsPort && !RequestTo(gDmsNode, gDmsPort, 0x2D, NULL, 0, 5000) && !QmiResult(gRx, gRxLen) && (t = QmiTlv(gRx, gRxLen, 1, &l)) && l >= 1) mode = t[0];
    gC = keep; gModemMode = mode;     // 1.7.6
    if (mode != 1) { if (mode == 0 && gRadioTries) { Log("radio: on again (after %d tries)", gRadioTries); gRadioTries = 0; } return; }     // 1 = low power
    if (!gDisplayOn || AirplaneOn() || (gRadioAt && GetTickCount() - gRadioAt < 120000) || gRadioTries >= 5) return;
    {
        static WCHAR cmd[] = L"netsh.exe mbn set powerstate interface=* state=on";
        int code;
        gRadioAt = GetTickCount(); if (!gRadioAt) gRadioAt = 1; gRadioTries++;
        code = RunNetsh(cmd);
        Log("radio: modem in low power with the screen on, netsh powerstate on (%d): exit %d", gRadioTries, code);
    }
}
// 1.7.6: Windows itself stuck. 20.12 the modem was online (DMS mode 0, Home KYIVSTAR, packet attached) but Windows said
// "Device failure", software radio off, and never connected the data. Restarting WwanSvc did not help, disabling and enabling
// the adapter did (ready, data connected in ~15 s). Checked every 2 min with the screen on, after 3 min uptime, only when the
// modem says online; at most 2 restarts in a row, 6 a boot. The netsh text is matched, never logged (it can hold the IMSI).
static int gDataTries, gDataTotal; static DWORD gDataAt, gDataCheckAt;
// runs exe with a command line (writable), waits up to 20 s, its stdout into out (0 ended): exit code, -1 not ended, -2 not started
static int RunOut(const WCHAR* exe, WCHAR* cmd, char* out, DWORD cap)
{
    STARTUPINFOW si; PROCESS_INFORMATION pi; SECURITY_ATTRIBUTES sa; HANDLE r, w; DWORD code = 0xFFFFFFFF, n = 0, got;
    out[0] = 0; sa.nLength = sizeof sa; sa.lpSecurityDescriptor = NULL; sa.bInheritHandle = TRUE;
    if (!CreatePipe(&r, &w, &sa, 65536)) return -2;
    SetHandleInformation(r, HANDLE_FLAG_INHERIT, 0);
    memset(&si, 0, sizeof si); si.cb = sizeof si; si.dwFlags = STARTF_USESTDHANDLES; si.hStdOutput = w; si.hStdError = w; si.hStdInput = NULL;
    if (!CreateProcessW(exe, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) { CloseHandle(r); CloseHandle(w); return -2; }
    CloseHandle(w);
    if (WaitForSingleObject(pi.hProcess, 20000) == WAIT_OBJECT_0) GetExitCodeProcess(pi.hProcess, &code); else TerminateProcess(pi.hProcess, 1);
    while (n + 1 < cap && PeekNamedPipe(r, NULL, 0, NULL, &got, NULL) && got && ReadFile(r, out + n, cap - 1 - n < got ? cap - 1 - n : got, &got, NULL) && got) n += got;
    out[n] = 0; CloseHandle(r); CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    return (int)code;
}
static int HasText(const char* s, const char* t)
{
    int i, j;
    for (i = 0; s[i]; i++) { j = 0; while (t[j] && s[i + j] == t[j]) j++; if (!t[j]) return 1; }
    return 0;
}
static void DataCheck(void)                             // after RadioCheck in the network poll
{
    static char out[4096];
    if (gModemMode != 0 || !gDisplayOn || AirplaneOn() || GetTickCount() < 180000 || gDataTotal >= 6) return;
    if (gDataCheckAt && GetTickCount() - gDataCheckAt < 120000) return;
    gDataCheckAt = GetTickCount(); if (!gDataCheckAt) gDataCheckAt = 1;
    {
        static WCHAR q[] = L"netsh.exe mbn show readyinfo interface=*";
        int code = RunOut(L"C:\\Windows\\System32\\netsh.exe", q, out, sizeof out);
        if (code != 0 || !HasText(out, "Device failure")) { if (gDataTries && code == 0) { Log("data: Windows ready again (after %d restarts)", gDataTries); gDataTries = 0; } return; }
    }
    if (gDataTries >= 2) return;
    {
        static WCHAR off[] = L"pnputil.exe /disable-device /deviceid \"IPAB\\QCOM0AD7\"", on[] = L"pnputil.exe /enable-device /deviceid \"IPAB\\QCOM0AD7\"";
        int a, b;
        gDataTries++; gDataTotal++; gDataAt = GetTickCount();
        a = RunOut(L"C:\\Windows\\System32\\pnputil.exe", off, out, sizeof out);
        Sleep(5000);
        b = RunOut(L"C:\\Windows\\System32\\pnputil.exe", on, out, sizeof out);
        Log("data: Windows says Device failure with the modem online, mobile adapter off and on (%d): exit %d %d", gDataTries, a, b);
    }
}
static int gCard[2] = { -1, -1 };
static int gSessTries, gMoveTries; static DWORD gSessAt, gMoveAt;      // 1.6.9: gMove = Windows moved to slot 2            // 1.6.5: GW primary sessions opened by the service                       // 1.6.2: a card for SIM 1 / SIM 2 (-1 = not known)
static void CardPoll(void)
{
    QCLIENT* keep = gC; int a = -1, b = -1;
    Use(0);
    if (gIpc != INVALID_HANDLE_VALUE && !gC->UimPort && !FindService(11, &gC->UimNode, &gC->UimPort)) Log("UIM: node %x port %x", gC->UimNode, gC->UimPort);
    if (gIpc != INVALID_HANDLE_VALUE && gC->UimPort && !RequestTo(gC->UimNode, gC->UimPort, 0x2F, NULL, 0, 5000) && !SimCards(gRx, gRxLen, &a, &b)) {
        int slot = SimSessionSlot(gRx, gRxLen);
        if (a != gCard[0] || b != gCard[1]) Log("cards: SIM 1 %s, SIM 2 %s", a ? "present" : "none", b ? "present" : "none");
        // 1.6.5: a card but no session at all (18.12 after netsh slotmapping): open the GW primary one, as by hand 16.12 and 18.12.
        // 1.7.10: from 40 s after boot (before: 3 min), at most 4 times, 60 s apart.
        if (SessDue(slot, GetTickCount(), gSessTries, gSessAt)) {
            BYTE t[10] = { 0x01, 2, 0, 0, 1, 0x10, 2, 0, 0, 0 }; DWORD e;
            t[8] = (BYTE)slot; gSessTries++; gSessAt = GetTickCount();
            e = RequestTo(gC->UimNode, gC->UimPort, 0x38, t, sizeof t, 5000) ? 0xFFFF : QmiResult(gRx, gRxLen);
            Log("card in slot %d without a session: primary session (%d): result %x error %x, %u s after boot", slot, gSessTries, e >> 16, e & 0xFFFF, GetTickCount() / 1000);
        }
        // 1.6.9: no usable card in slot 1 but one in slot 2: Windows (one executor, slot 1 after boot) shows "no SIM". Move it to slot 2
        // as by hand 18.12 16:27 and 23:06; the session is then opened above (1.6.5). After 3 min uptime, at most 2 times, 2 min apart.
        if (SimSlotMove(gRx, gRxLen) == 1 && GetTickCount() > 180000 && gMoveTries < 2 && (!gMoveAt || GetTickCount() - gMoveAt >= 120000)) {
            static WCHAR cmd[] = L"netsh.exe mbn set slotmapping interface=* slotindex=1";
            int code;
            gMoveTries++; gMoveAt = GetTickCount(); if (!gMoveAt) gMoveAt = 1;
            code = RunNetsh(cmd);
            Log("slot: no card in slot 1, a SIM in slot 2: Windows to slot 2, netsh slotmapping 1 (%d): exit %d", gMoveTries, code);
        }
    } else a = b = -1;                                  // not known: the networks decide, as 1.6.1
    gCard[0] = a; gCard[1] = b;
    gC = keep;
}
static void NetPoll(int k)
{
    NET n = { 0 };
    QCLIENT* keep = gC;
    Use(k);
    if (gCard[k] == 0) { gC = keep; gNet[k] = n; NetShow(k, &n); return; }     // 1.6.2: no card: "N k -"
    if (gIpc != INVALID_HANDLE_VALUE && gC->NasPort && !RequestTo(gC->NasNode, gC->NasPort, 0x4D, NULL, 0, 5000) && !NetFromSysInfo(gRx, gRxLen, &n)) {
        n.Known = 1; n.Bars = -1;
        if (n.Rat != RAT_NONE && !RequestTo(gC->NasNode, gC->NasPort, 0x4F, NULL, 0, 5000)) n.Bars = SigBars(gRx, gRxLen, n.Rat);
    }
    gC = keep;
    gNet[k] = n;
    NetShow(k, &n);
}

// 1.5: calls of one client, tagged with its SIM, added to *all. Returns 0, or -1 if the modem did not answer.
static int PollCalls(int k, CALLS* all)
{
    CALLS one; int i, r = -1;
    QCLIENT* keep = gC;
    Use(k);
    if (gIpc != INVALID_HANDLE_VALUE && !Request(0x2F, NULL, 0, 5000) && !ParseCalls(gRx, gRxLen, &one)) {
        r = 0;
        for (i = 0; i < one.Count && all->Count < MAX_CALLS; i++) { one.Call[i].Sim = (unsigned char)(k + 1); all->Call[all->Count++] = one.Call[i]; }
    }
    gC = keep;
    return r;
}

// 1.5: the client of SIM 2: opened after SIM 1, again every 60 s if it fails (no second SIM = one log line a minute at most).
static void Sim2Open(void)
{
    static int tries;
    QCLIENT* keep = gC;
    if (!gQ[0].Bound) return;                           // SIM 1 unbound sees the calls of both SIMs: no second client
    if (gQ[1].Ipc != INVALID_HANDLE_VALUE || (gQ[1].RetryAt && (int)(GetTickCount() - gQ[1].RetryAt) < 0)) return;
    Use(1);
    if (IpcOpen()) { gC->Fails = 0; tries = 0; WmsRegister(); NasOpen(); gC = keep; SmsLoad(1); Use(1); }
    else { gC->RetryAt = GetTickCount() + 60000; if (!gC->RetryAt) gC->RetryAt = 1; if (++tries == 3) Log("SIM 2: no client, tries every minute"); }
    gC = keep;
    if (gQ[1].Ipc != INVALID_HANDLE_VALUE) NetPoll(1);
}

static DWORD WINAPI ModemThread(void* p)
{
    CALLS calls = { 0 }, now; int awake = 0; HANDLE w[2] = { gStop, gQEvent };
    DWORD lastPoll = 0, gap, lastWake = 0, lastSms = 0, lastNet = 0; int wakes = 0, k;
    (void)p;
    gQ[0].Sub = 0; gQ[1].Sub = 1; gQ[0].Ipc = gQ[1].Ipc = INVALID_HANDLE_VALUE;
    for (k = 0; k < 2; k++) { gQ[k].Ov.hEvent = CreateEventW(NULL, TRUE, FALSE, NULL); gQ[k].OvW.hEvent = CreateEventW(NULL, TRUE, FALSE, NULL); }
    gVolEar = ReadLevel(L"VoiceVolumeEar", 8); gVolSpk = ReadLevel(L"VoiceVolumeSpeaker", 10);
    SetVoice(0); SetMute(0); SetSpeaker(0); SetBridge(0);   // no call is known at the start
    for (;;) {
        Use(0);
        if (gIpc == INVALID_HANDLE_VALUE) {
            if (!IpcOpen()) { if (WaitForSingleObject(gStop, 5000) == WAIT_OBJECT_0) break; continue; }
            memcpy(gModemLine, "M 1\n", 5); Broadcast(gModemLine); gC->Fails = 0;
            WmsRegister();                              // 1.4
            NasOpen();                                  // 1.5
            lastNet = 0;
            SmsLoad(0);                                 // 1.6.6: SMS of SIM 1 too
        }
        Sim2Open();                                     // 1.5
        for (;;) {                                      // commands of the windows
            char cmd, number[MAX_NUMBER + 1]; unsigned id; int i;
            EnterCriticalSection(&gClientLock);
            cmd = gQHead != gQTail ? gQueue[gQTail].Cmd : 0;
            if (cmd) { id = gQueue[gQTail].Id; for (i = 0; i <= MAX_NUMBER; i++) number[i] = gQueue[gQTail].Number[i]; gQTail = (gQTail + 1) % QUEUE; }
            LeaveCriticalSection(&gClientLock);
            if (!cmd) break;
            DoCommand(cmd, number, id, &calls);
        }
        if (gSmsInd) {                                  // 1.4: a new SMS: the screen on (at most every 10 s), Windows takes it
            gSmsInd = 0;
            if (!lastSms || GetTickCount() - lastSms >= 10000) { lastSms = GetTickCount(); Log("sms indication"); WakeDriver(); WakeScreen(); }
            Log("sms %d indication tlv%s", gIndSim, gIndTlv);     // 1.6.7: types and lengths only
        }
        for (k = 0; k < 2; k++) if (gSmsUnknown[k]) { gSmsUnknown[k] = 0; Log("sms %d: indication without a message, list again", k + 1); SmsLoad(k); }     // 1.6.7
        if (gIndLen) { DWORD n = gIndLen; gIndLen = 0; UssdShow(gInd, n, 1); }     // 1.2: an answer of the network that came on its own
        if (gSmsPendN || gSmsRawN) SmsNew();            // 1.6
        gap = lastPoll ? GetTickCount() - lastPoll : 0; lastPoll = GetTickCount();
        if (gap > 5000) {                               // 1.3.3: the service slept (Modern Standby); what woke it
            if (gWokeMsg) Log("poll gap %u s, woken by modem message type %u msg %x", gap / 1000, gWokeMsg >> 24, gWokeMsg & 0xFFFF);
            else Log("poll gap %u s", gap / 1000);
        }
        if (gNetNow) { gNetNow = 0; lastNet = 0; }     // 1.6.8: the screen came on
        if (!lastNet || GetTickCount() - lastNet >= NetGap(GetTickCount(), gCard[0], gCard[1], calls.Count)) {    // 1.5: networks every 30 s (60 s in a call), 1.7.10: 5 s until a card is ready
            lastNet = GetTickCount(); RadioCheck(); if (!calls.Count) DataCheck(); CardPoll(); NetPoll(0);     // 1.6.8: RadioCheck, 1.7.6: DataCheck
            if (gQ[1].Ipc != INVALID_HANDLE_VALUE) NetPoll(1); else { NET none = { 0 }; NetShow(1, &none); }
            for (k = 0; k < 2; k++)                     // 1.6.4 (1.6.6: both SIMs)
                if (!gSmsLoaded[k] && gQ[k].WmsPort && gCard[k] != 0 && gNet[k].Known && gNet[k].Service && gSmsRetries[k] < 10) {
                    gSmsRetries[k]++; Log("sms %d: load again (%d)", k + 1, gSmsRetries[k]); SmsLoad(k);
                }
        }
        now.Count = 0;
        if (PollCalls(0, &now)) {
            if (++gQ[0].Fails >= 3) { Log("modem does not answer: reopening"); IpcClose(); memcpy(gModemLine, "M 0\n", 5); Broadcast(gModemLine); }
        } else {
            gQ[0].Fails = 0;
            if (gQ[1].Ipc != INVALID_HANDLE_VALUE) {    // 1.5: SIM 2; its calls are kept while it does not answer
                if (PollCalls(1, &now)) {
                    int i;
                    for (i = 0; i < calls.Count && now.Count < MAX_CALLS; i++) if (calls.Call[i].Sim == 2) now.Call[now.Count++] = calls.Call[i];
                    if (++gQ[1].Fails >= 3) { Log("SIM 2 does not answer: reopening in a minute"); Use(1); IpcClose(); gC->RetryAt = GetTickCount() + 60000; Use(0); }
                } else gQ[1].Fails = 0;
            }
            if (!PlSame(&now, &calls)) {
                int i;
                for (i = 0; i < now.Count; i++) Log("call %u SIM %u: state %u dir %u number %s", now.Call[i].Id, now.Call[i].Sim, now.Call[i].State, now.Call[i].Dir, now.Call[i].Number[0] ? now.Call[i].Number : "-");
                if (!now.Count) Log("no calls");
                calls = now;
                EnterCriticalSection(&gClientLock); FormatCalls(&calls, gStateLine); LeaveCriticalSection(&gClientLock);
                Broadcast(gStateLine);
            }
            {   int v = VoiceWanted(&calls);            // 1.6.1: an answered call reads "incoming" a moment longer
                if (!v && gAnsweredAt && GetTickCount() - gAnsweredAt < 3000 && FindState(&calls, CS_INCOMING) >= 0) v = gVoice > 0 ? gVoice : 0;
                else if (v || GetTickCount() - gAnsweredAt >= 3000) gAnsweredAt = 0;
                SetVoice(v); }
            if (!calls.Count) { SetMute(0); SetSpeaker(0); SetBridge(0); }    // the next call starts with the microphone on, at the earpiece
            if (!!calls.Count != awake) { awake = !!calls.Count; KeepAwake(awake); }
            if (FindState(&calls, CS_INCOMING) < 0) wakes = 0;                    // 1.3.4: the screen while it rings: at once,
            else if (wakes < 4 && (!wakes || GetTickCount() - lastWake >= 5000)) {  // then every 5 s, 4 times at most
                wakes++; lastWake = GetTickCount(); WakeDriver(); WakeScreen();
            }
        }
        if (IdleWait(w, calls.Count ? 500 : 1000)) break;     // 1.3.3: a message of the modem ends the wait at once
    }
    SetVoice(0); SetMute(0); SetSpeaker(0); SetBridge(0);
    Use(1); IpcClose(); Use(0); IpcClose();
    return 0;
}

// ---- service -------------------------------------------------------------------------------------------------------
static SERVICE_STATUS_HANDLE gSs;
static SERVICE_STATUS gStatus = { SERVICE_WIN32_OWN_PROCESS, SERVICE_START_PENDING, 0, 0, 0, 0, 3000 };
static HANDLE gModem;

static DWORD WINAPI Control(DWORD c, DWORD type, void* data, void* ctx)
{
    (void)ctx;
    if (c == SERVICE_CONTROL_POWEREVENT && type == PBT_POWERSETTINGCHANGE && data) {     // 1.6.8: the screen on or off
        const POWERBROADCAST_SETTING* p = (const POWERBROADCAST_SETTING*)data;
        if (p->PowerSetting.Data1 == kDisplayState.Data1 && p->PowerSetting.Data2 == kDisplayState.Data2 && p->PowerSetting.Data3 == kDisplayState.Data3 && p->DataLength >= 4) {     // no CRT memcmp
            LONG on = *(const DWORD*)p->Data != 0;     // 0 off, 1 on, 2 dimmed
            if (InterlockedExchange(&gDisplayOn, on) != on && on && gQEvent) { gNetNow = 1; SetEvent(gQEvent); }     // the modem thread looks now
        }
        return NO_ERROR;
    }
    if (c == SERVICE_CONTROL_STOP || c == SERVICE_CONTROL_SHUTDOWN) {
        gStatus.dwCurrentState = SERVICE_STOP_PENDING; gStatus.dwWaitHint = 15000; SetServiceStatus(gSs, &gStatus);
        SetEvent(gStop);
        return NO_ERROR;
    }
    return c == SERVICE_CONTROL_INTERROGATE ? NO_ERROR : ERROR_CALL_NOT_IMPLEMENTED;
}

static void Start(void)
{
    HANDLE t;
    gStop = CreateEventW(NULL, TRUE, FALSE, NULL);
    gQEvent = CreateEventW(NULL, FALSE, FALSE, NULL);
    gModem = CreateThread(NULL, 0, ModemThread, NULL, 0, NULL);
    t = CreateThread(NULL, 0, PipeThread, NULL, 0, NULL);
    if (t) CloseHandle(t);
}

static void WINAPI ServiceMain(DWORD argc, WCHAR** argv)
{
    (void)argc; (void)argv;
    gSs = RegisterServiceCtrlHandlerExW(L"m52phone", Control, NULL);
    if (!gSs) return;
    Start();
    gStatus.dwCurrentState = SERVICE_RUNNING; gStatus.dwControlsAccepted = SERVICE_ACCEPT_STOP | SERVICE_ACCEPT_SHUTDOWN | SERVICE_ACCEPT_POWEREVENT; SetServiceStatus(gSs, &gStatus);
    if (!RegisterPowerSettingNotification(gSs, &kDisplayState, DEVICE_NOTIFY_SERVICE_HANDLE)) Log("display notification: error %u", GetLastError());     // 1.6.8
    WaitForSingleObject(gStop, INFINITE);
    WaitForSingleObject(gModem, 12000);                 // VoiceCall back to 0, router closed
    Log("stopped");
    gStatus.dwCurrentState = SERVICE_STOPPED; gStatus.dwControlsAccepted = 0; SetServiceStatus(gSs, &gStatus);
}

void __cdecl mainCRTStartup(void)
{
    static SERVICE_TABLE_ENTRYW table[] = { { L"m52phone", ServiceMain }, { NULL, NULL } };
    LARGE_INTEGER size; const WCHAR* cmd = GetCommandLineW(); int console = 0, i;
    InitializeCriticalSection(&gLogLock); InitializeCriticalSection(&gClientLock);
    CreateDirectoryW(L"C:\\m52phone", NULL);
    gLog = CreateFileW(L"C:\\m52phone\\m52phone.log", FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (gLog != INVALID_HANDLE_VALUE && GetFileSizeEx(gLog, &size) && size.QuadPart > 1024 * 1024) {      // keep the log small
        CloseHandle(gLog);
        gLog = CreateFileW(L"C:\\m52phone\\m52phone.log", GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    }
    if (gLog == INVALID_HANDLE_VALUE) gLog = NULL;
    Log("---- m52phone 1.7.11");
    for (i = 0; cmd[i]; i++) if (cmd[i] == L'-' && cmd[i + 1] == L'-' && cmd[i + 2] == L'c') console = 1;
    if (console) { Start(); WaitForSingleObject(gModem, INFINITE); ExitProcess(0); }
    if (!StartServiceCtrlDispatcherW(table)) Log("not started by the service manager: error %u", GetLastError());
    ExitProcess(0);
}
