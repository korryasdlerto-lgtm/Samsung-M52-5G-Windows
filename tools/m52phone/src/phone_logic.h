// SPDX-License-Identifier: BSD-2-Clause
// m52phone: the parts shared by the service (m52phone.c), the window (m52phone-ui.c) and the host test (test/test_logic.c).
// No Windows headers: plain C on byte buffers, so the PC can test it.
//
// QMI VOICE GET_ALL_CALL_INFO (0x2F) response, as the M52 modem sends it (13.12.2026, call logs of m52qmi v5):
//   TLV 0x10 call information: count, then per call 7 bytes {id, state, type, direction (1 out, 2 in), mode, multiparty, ALS}
//   TLV 0x11 remote party number: count, then per call {id, presentation, length, digits}
// Pipe \\.\pipe\m52phone between the service and the window, lines of ASCII ending in '\n':
//   service -> window   "M 0|1"  modem reachable;  "S <n> <id>,<state>,<dir>,<number> ..." the calls (number "-" if none);
//                       "R <cmd> <error hex>" result of a command (0 = done)
//                       "U 0|1" microphone of the call muted;  "P 0|1" loud speaker;  "V <0..10>" volume of the route (1.1)
//                       "B 0|1|2" headset bridge of m52audio 1.4 (0 off, 1 listen, 2 both directions) (1.2)
//                       "Y <0|1> <hex>" USSD answer of the network: 1 = it waits for a reply; text as UTF-16, 4 hex digits a unit (1.2)
//   window -> service   "D <number>" dial;  "A <id>" answer;  "H <id>" hang up or reject (id 0 = every call);
//                       "T <id> <key>" tone of a key (DTMF, 0-9 * #) in a call;  "U 0|1" mute the microphone of the call
//                       "P 0|1" loud speaker;  "V <0..10>" volume (1.1);  "B 0|1|2" headset bridge (1.2)
//                       "W <code>" USSD request, or the reply in an open USSD session;  "X 0" close the USSD session (1.2)
// 1.5 (dual SIM, 18.12.2026): a call of the second SIM ends with ",2" in "S" (id,state,dir,number,2); "D <number> 2" and
//   "W <code> 2" go out on SIM 2; "A"/"H"/"T" take 256 * (SIM - 1) + call id; "N <sim> <service> <rat> <bars> <name>" or
//   "N <sim> -" (no such SIM): network of each SIM (rat RAT_*, bars 0..4, 9 = not known).

#define VOL_LEVELS 10                                   // volume levels of a call 0..10 (m52audio 1.3.3)
#define MAX_CALLS   4
#define MAX_NUMBER  40
#define MAX_LINE    (8 + MAX_CALLS * (16 + MAX_NUMBER))
#define MAX_USSD    182                                 // characters of a USSD text (3GPP 23.038: 182 of 7 bit)
#define MAX_PIPE    1700                                // longest line of the pipe (1.6: "G <number> <400 units hex>", "Q ..." of an SMS part; 1.2: "Y 1 <hex>")

enum { CS_NONE, CS_ORIGINATING, CS_INCOMING, CS_CONVERSATION, CS_CC_IN_PROGRESS, CS_ALERTING, CS_HOLD, CS_WAITING,
       CS_DISCONNECTING, CS_END, CS_SETUP };

typedef struct { unsigned char Id, State, Dir; char Number[MAX_NUMBER + 1]; unsigned char Sim; } CALL;     // 1.5: Sim 2 = second SIM (0, 1 = first)
typedef struct { int Count; CALL Call[MAX_CALLS]; } CALLS;

static int PlStrLen(const char* s) { int n = 0; while (s[n]) n++; return n; }
static int PlSame(const CALLS* a, const CALLS* b)
{
    int i, k;
    if (a->Count != b->Count) return 0;
    for (i = 0; i < a->Count; i++) {
        const CALL *x = &a->Call[i], *y = &b->Call[i];
        if (x->Id != y->Id || x->State != y->State || x->Dir != y->Dir || (x->Sim == 2) != (y->Sim == 2)) return 0;
        for (k = 0; k <= MAX_NUMBER && (x->Number[k] || y->Number[k]); k++) if (x->Number[k] != y->Number[k]) return 0;
    }
    return 1;
}

// A number the modem may dial: digits, * and #, a + only in front; 1 to MAX_NUMBER characters.
static int ValidNumber(const char* s)
{
    int i;
    for (i = 0; s[i]; i++) {
        char c = s[i];
        if (i >= MAX_NUMBER) return 0;
        if (!((c >= '0' && c <= '9') || c == '*' || c == '#' || (c == '+' && i == 0))) return 0;
    }
    return i > (s[0] == '+');                        // something after the +
}

// TLV 'type' of a QMI message with the 8 byte router header in front; NULL if missing or cut.
static const unsigned char* QmiTlv(const unsigned char* m, unsigned n, unsigned char type, unsigned* len)
{
    unsigned i;
    if (n < 15) return 0;
    for (i = 15; i + 3 <= n; ) {
        unsigned l = m[i + 1] | (unsigned)m[i + 2] << 8;
        if (i + 3 + l > n) return 0;
        if (m[i] == type) { *len = l; return m + i + 3; }
        i += 3 + l;
    }
    return 0;
}

// QMI error of a response: 0 success, 0x10000 | error otherwise, 0xFFFF if there is no result TLV.
static unsigned QmiResult(const unsigned char* m, unsigned n)
{
    unsigned l; const unsigned char* r = QmiTlv(m, n, 2, &l);
    return r && l >= 4 ? ((unsigned)(r[2] | r[3] << 8) | (r[0] ? 0x10000u : 0)) : 0xFFFF;
}

// GET_ALL_CALL_INFO response -> calls. Calls in state END are left out. Returns 0, or -1 if the message is not usable.
static int ParseCalls(const unsigned char* m, unsigned n, CALLS* c)
{
    unsigned l, i, k; const unsigned char* t;
    c->Count = 0;
    if (QmiResult(m, n)) return -1;
    t = QmiTlv(m, n, 0x10, &l);
    if (!t || !l) return 0;
    for (i = 0; i < t[0] && 1 + 7 * (i + 1) <= l && c->Count < MAX_CALLS; i++) {
        const unsigned char* e = t + 1 + 7 * i;
        CALL* x = &c->Call[c->Count];
        if (e[1] == CS_END || e[1] > CS_SETUP) continue;
        x->Id = e[0]; x->State = e[1]; x->Dir = e[3]; x->Number[0] = 0; x->Sim = 1;
        c->Count++;
    }
    t = QmiTlv(m, n, 0x11, &l);
    if (t && l) {
        unsigned p = 1;
        for (i = 0; i < t[0] && p + 3 <= l; i++) {
            unsigned id = t[p], len = t[p + 2], j, o = 0;
            if (p + 3 + len > l) break;
            for (k = 0; k < (unsigned)c->Count; k++) {
                if (c->Call[k].Id != id) continue;
                for (j = 0; j < len && o < MAX_NUMBER; j++) {
                    char ch = (char)t[p + 3 + j];
                    if ((ch >= '0' && ch <= '9') || ch == '*' || ch == '#' || (ch == '+' && o == 0)) c->Call[k].Number[o++] = ch;
                }
                c->Call[k].Number[o] = 0;
            }
            p += 3 + len;
        }
    }
    return 0;
}

// The voice path of m52audio (Parameters\VoiceCall) runs while a call is being set up or talked: the ring back tone of an
// outgoing call comes through it too. An incoming call that rings is not answered yet: the window plays the ring tone.
// 1.5: the value is the SIM of that call (1 or 2): m52audio 1.4.2 takes the voice session of that SIM.
static int VoiceWanted(const CALLS* c)
{
    int i;
    for (i = 0; i < c->Count; i++)
        switch (c->Call[i].State) { case CS_ORIGINATING: case CS_CONVERSATION: case CS_CC_IN_PROGRESS: case CS_ALERTING: case CS_HOLD: return c->Call[i].Sim == 2 ? 2 : 1; }
    return 0;
}

// 1.7: the screen goes black at the ear: only while a call speaks through the earpiece
static int ProxWanted(const CALLS* c, int speaker, int headset) { return VoiceWanted(c) && !speaker && !(headset & 1); }
// 1.7.1: brightness levels worth keeping (policy 1 AC, 2 DC, 3 both; levels 0..100, not both 0)
static int DimValid(const unsigned char* b) { return b[0] >= 1 && b[0] <= 3 && b[1] <= 100 && b[2] <= 100 && (b[1] || b[2]); }
// 1.7.4: the way back: set = the old levels (0 and 1 become 2: the driver keeps the panel off at them), near1 = a neighbour of each,
// never below 2, so that the same level can be sent once more and is not ignored as "no change".
static void DimBack(const unsigned char* old, unsigned char* set, unsigned char* near1)
{
    int i;
    set[0] = near1[0] = 3;
    for (i = 1; i < 3; i++) { set[i] = old[i] < 2 ? 2 : old[i]; near1[i] = (unsigned char)(set[i] > 2 ? set[i] - 1 : 3); }
}
#define PROX_MISSES 2                                   // openings of the sensor in a row without an event: nothing is near
typedef struct { int Near, Miss; } PROX;
static int ProxStep(PROX* p, int ev)                    // ev: 1 near, 0 far, -1 no event in this opening; returns near
{
    if (ev > 0) { p->Near = 1; p->Miss = 0; }
    else if (!ev) p->Near = p->Miss = 0;
    else if (p->Near && ++p->Miss >= PROX_MISSES) p->Near = p->Miss = 0;
    return p->Near;
}

static int FindState(const CALLS* c, int state) { int i; for (i = 0; i < c->Count; i++) if (c->Call[i].State == state) return i; return -1; }

// Screen of the window: a ringing call first, then a call that is set up, talked or ending, otherwise the keypad.
enum { SCR_DIAL, SCR_INCOMING, SCR_CALL };
static int ScreenFor(const CALLS* c)
{
    int i;
    if (FindState(c, CS_INCOMING) >= 0) return SCR_INCOMING;
    for (i = 0; i < c->Count; i++) if (c->Call[i].State != CS_WAITING) return SCR_CALL;
    return SCR_DIAL;
}

// ---- lines of the pipe ---------------------------------------------------------------------------------------------
static int PlPutNum(char* o, unsigned v) { char t[12]; int k = 0, n = 0; do t[k++] = (char)('0' + v % 10), v /= 10; while (v); while (k) o[n++] = t[--k]; return n; }
static int PlPutHex(char* o, unsigned v) { int d = 7, n = 0; while (d > 0 && !(v >> (4 * d))) d--; for (; d >= 0; d--) o[n++] = "0123456789abcdef"[v >> (4 * d) & 15]; return n; }

// "S <n> id,state,dir,number ..." with a '\n'; returns the length.
static int FormatCalls(const CALLS* c, char* o)
{
    int n = 0, i, k;
    o[n++] = 'S'; o[n++] = ' '; n += PlPutNum(o + n, (unsigned)c->Count);
    for (i = 0; i < c->Count; i++) {
        const CALL* x = &c->Call[i];
        o[n++] = ' '; n += PlPutNum(o + n, x->Id); o[n++] = ','; n += PlPutNum(o + n, x->State); o[n++] = ','; n += PlPutNum(o + n, x->Dir); o[n++] = ',';
        if (!x->Number[0]) o[n++] = '-';
        for (k = 0; x->Number[k]; k++) o[n++] = x->Number[k];
        if (x->Sim == 2) { o[n++] = ','; o[n++] = '2'; }      // 1.5
    }
    o[n++] = '\n'; o[n] = 0;
    return n;
}

static int FormatResult(char cmd, unsigned err, char* o)
{
    int n = 0;
    o[n++] = 'R'; o[n++] = ' '; o[n++] = cmd; o[n++] = ' '; n += PlPutHex(o + n, err); o[n++] = '\n'; o[n] = 0;
    return n;
}

static const char* PlNum(const char* s, unsigned* v) { unsigned r = 0; int any = 0; while (*s >= '0' && *s <= '9') { r = r * 10 + (unsigned)(*s++ - '0'); any = 1; if (r > 1000000) return 0; } *v = r; return any ? s : 0; }

// A line "S ..." (without '\n') -> calls. Returns 0, or -1 if malformed (then *c is empty).
static int ParseCallsLine(const char* s, CALLS* c)
{
    unsigned n, i, v[3], k;
    c->Count = 0;
    if (s[0] != 'S' || s[1] != ' ' || !(s = PlNum(s + 2, &n)) || n > MAX_CALLS) return -1;
    for (i = 0; i < n; i++) {
        CALL* x = &c->Call[i]; int o = 0;
        if (*s++ != ' ') goto bad;
        for (k = 0; k < 3; k++) { if (!(s = PlNum(s, &v[k])) || *s++ != ',' || v[k] > 255) goto bad; }
        x->Id = (unsigned char)v[0]; x->State = (unsigned char)v[1]; x->Dir = (unsigned char)v[2];
        if (*s == '-') s++;
        else while (*s && *s != ' ' && *s != ',') { if (o >= MAX_NUMBER) goto bad; x->Number[o++] = *s++; }
        x->Number[o] = 0;
        x->Sim = 1;
        if (*s == ',') { s++; if (*s != '1' && *s != '2') goto bad; x->Sim = (unsigned char)(*s++ - '0'); }     // 1.5
        if (o && !ValidNumber(x->Number)) goto bad;
        c->Count++;
    }
    if (*s) goto bad;
    return 0;
bad:
    c->Count = 0;
    return -1;
}

// A command line of the window (without '\n'): 'D' with the number, 'A'/'H' with the call id, 'T' with the call id and the
// key in number[0], 'U' with 0 or 1 in *id; 0 if malformed.
static char ParseCommand(const char* s, char* number, unsigned* id)
{
    int i; char cmd = s[0];
    if ((cmd != 'D' && cmd != 'A' && cmd != 'H' && cmd != 'T' && cmd != 'U' && cmd != 'P' && cmd != 'V' && cmd != 'B' && cmd != 'W' && cmd != 'X' && cmd != 'L' && cmd != 'K' && cmd != 'O') || s[1] != ' ') return 0;
    if (cmd == 'T') {
        char k;
        if (!(s = PlNum(s + 2, id)) || *id > 511 || !(*id & 255) || *s++ != ' ') return 0;     // 1.5: 256 * (SIM - 1) + call id
        k = *s++;
        if (*s || !((k >= '0' && k <= '9') || k == '*' || k == '#')) return 0;
        number[0] = k; number[1] = 0;
        return 'T';
    }
    if (cmd == 'U' || cmd == 'P') { if ((s[2] != '0' && s[2] != '1') || s[3]) return 0; *id = (unsigned)(s[2] - '0'); return cmd; }   // P: loud speaker (1.1)
    if (cmd == 'V') { s = PlNum(s + 2, id); return s && !*s && *id <= VOL_LEVELS ? 'V' : 0; }                                  // V: volume level 0..10 (1.1)
    if (cmd == 'B') { if (s[2] < '0' || s[2] > '2' || s[3]) return 0; *id = (unsigned)(s[2] - '0'); return 'B'; }               // B: headset bridge (1.2)
    if (cmd == 'L') { if (s[2] < '0' || s[2] > '2' || s[3]) return 0; *id = (unsigned)(s[2] - '0'); return 'L'; }               // L: torch off, on, toggle (1.3)
    if (cmd == 'X') { if (s[2] != '0' || s[3]) return 0; *id = 0; return 'X'; }
    if (cmd == 'K' || cmd == 'O') { s = PlNum(s + 2, id); return s && !*s && *id < 400000 ? cmd : 0; }     // 1.6: SMS of SIM 2 read, delete
    if (cmd == 'D' || cmd == 'W') {                    // 1.5: "<number> 2" = on SIM 2 (*id 1), else *id 0
        for (i = 0; s[2 + i] && s[2 + i] != ' ' && i < MAX_NUMBER; i++) number[i] = s[2 + i];
        number[i] = 0; *id = 0;
        if (s[2 + i] == ' ' && (s[3 + i] == '1' || s[3 + i] == '2') && !s[4 + i]) { *id = (unsigned)(s[3 + i] - '1'); i += 2; }
        return s[2 + i] == 0 && ValidNumber(number) ? cmd : 0;
    }
    s = PlNum(s + 2, id);
    return s && !*s && *id < 512 && (*id < 256 || (*id & 255)) ? cmd : 0;     // 1.5: 256 * (SIM - 1) + call id
}

#include <stddef.h>                                     // wchar_t (1.3.2)
// 1.3.2: words for an error of the service ("R <cmd> <hex>": QMI result << 16 | QMI error; 0xFFFF = the modem did not answer).
// QMI_ERR_NO_NETWORK_FOUND 0x0D came for *111# 2.5 min after a start, before the phone was on the network. NULL: show the code.
static const wchar_t* ErrorWords(unsigned v)
{
    switch (v) {
    case 0x1000D: return L"Нет сети, повторите позже";
    case 0x1000E: return L"Вызов не прошёл";
    case 0xFFFF: return L"Модем не ответил";
    }
    return 0;
}

// Phone numbers never reach the log: runs of 5 or more digits (with an optional + in front) become x.
static void MaskDigits(char* b, int n)
{
    int i = 0, j;
    while (i < n) {
        for (j = i; j < n && ((b[j] >= '0' && b[j] <= '9') || (b[j] == '+' && j == i)); j++);
        if (j - i >= 5) { for (; i < j; i++) b[i] = 'x'; } else i = j > i ? j : i + 1;
    }
}

// ---- 1.2: USSD -----------------------------------------------------------------------------------------------------
// A code for the network, not a number to call: * or # in front and # at the end (3GPP 22.030), e.g. *111#.
static int IsUssdCode(const char* s)
{
    int n = PlStrLen(s);
    return n >= 2 && (s[0] == '*' || s[0] == '#') && s[n - 1] == '#' && ValidNumber(s);
}
// 1.5.1: what the call button sends: 'W' = USSD (a code *...# or #...#, or a short reply of up to MAX_USSD_REPLY characters
// to an open menu of the network), 'D' = a call. *cancel = 1: a menu is open but this is a number (1.7.4: or a new code): close the menu first.
// On 18.12 the numbers 5433 and 466 went to an open menu as replies and the network showed the balance again and again.
#define MAX_USSD_REPLY 2
static char DialKind(const char* s, int menuOpen, int* cancel)
{
    *cancel = 0;
    if (IsUssdCode(s)) { *cancel = !!menuOpen; return 'W'; }     // 1.7.4: a new code is not a reply to the open menu (it may be of the other SIM)
    if (menuOpen && s[0] != '+' && PlStrLen(s) <= MAX_USSD_REPLY) return 'W';
    *cancel = !!menuOpen;
    return 'D';
}

// TLV 0x01 "USS data" of QMI VOICE ORIG_USSD (0x3A) / ANSWER_USSD (0x3B): {type 1, length, scheme 1 = ASCII, count, text}.
static unsigned UssdRequest(const char* code, unsigned char* tlv)
{
    unsigned n = (unsigned)PlStrLen(code), i;
    tlv[0] = 1; tlv[1] = (unsigned char)(n + 2); tlv[2] = 0; tlv[3] = 1; tlv[4] = (unsigned char)n;
    for (i = 0; i < n; i++) tlv[5 + i] = (unsigned char)code[i];
    return 5 + n;
}

// Text of a USSD answer as UTF-16, from the ORIG_USSD response (ind = 0) or the USSD indication 0x3E (ind = 1).
// The UTF-16 TLV (response 0x15, indication 0x11: count, then little-endian units) is taken if the modem gives it;
// otherwise the USS data (response 0x12, indication 0x10: scheme, count, bytes): 1 ASCII, 2 8 bit, 3 UCS-2 big-endian.
// Returns the number of units (0 = no text); control characters other than line feed become spaces.
static int UssdText(const unsigned char* m, unsigned n, int ind, unsigned short* out, int max)
{
    unsigned l, i; int o = 0; const unsigned char* t = QmiTlv(m, n, ind ? 0x11 : 0x15, &l);
    if (t && l >= 1 && l == 1 + 2u * t[0]) for (i = 0; i < t[0] && o < max; i++) out[o++] = (unsigned short)(t[1 + 2 * i] | t[2 + 2 * i] << 8);
    else if ((t = QmiTlv(m, n, ind ? 0x10 : 0x12, &l)) && l >= 2 && l == 2u + t[1] && t[0] >= 1 && t[0] <= 3) {
        if (t[0] == 3) { if (t[1] & 1) return 0; for (i = 0; i + 1 < t[1] && o < max; i += 2) out[o++] = (unsigned short)(t[2 + i] << 8 | t[3 + i]); }
        else for (i = 0; i < t[1] && o < max; i++) out[o++] = t[2 + i];
    }
    for (i = 0; i < (unsigned)o; i++) if (out[i] < 0x20 && out[i] != '\n') out[i] = ' ';
    return o;
}
// USSD indication: 1 if the network waits for a reply (TLV 0x01 user action = 2).
// 1.2.2: m is the USSD indication 0x3E while ORIG_USSD 0x3A / ANSWER_USSD 0x3B waits: the text of the network is here, stop
// waiting. When the network answers with a menu, the modem sends the response of the request only when the session ends.
static int UssdIndStops(unsigned short sent, const unsigned char* m, unsigned n)
{
    return (sent == 0x3A || sent == 0x3B) && n >= 15 && m[8] == 4 && (m[11] | m[12] << 8) == 0x3E;
}
static int UssdWaits(const unsigned char* m, unsigned n) { unsigned l; const unsigned char* t = QmiTlv(m, n, 1, &l); return t && l == 1 && t[0] == 2; }

// "Y <wait> <hex>\n" for the window; returns the length (at most MAX_PIPE + 1).
static int FormatUssd(int wait, const unsigned short* u, int n, char* o)
{
    int k = 0, i, d;
    o[k++] = 'Y'; o[k++] = ' '; o[k++] = (char)('0' + !!wait); o[k++] = ' ';
    for (i = 0; i < n && i < MAX_USSD; i++) for (d = 3; d >= 0; d--) o[k++] = "0123456789abcdef"[u[i] >> (4 * d) & 15];
    o[k++] = '\n'; o[k] = 0;
    return k;
}
// A line "Y ..." (without '\n') -> text; returns the number of units, -1 if malformed.
static int ParseUssdLine(const char* s, int* wait, unsigned short* u, int max)
{
    int n = 0, d;
    if (s[0] != 'Y' || s[1] != ' ' || (s[2] != '0' && s[2] != '1') || s[3] != ' ') return -1;
    *wait = s[2] == '1'; s += 4;
    while (*s) {
        unsigned v = 0;
        for (d = 0; d < 4; d++, s++) { char c = *s; if (c >= '0' && c <= '9') v = v * 16 + (unsigned)(c - '0'); else if (c >= 'a' && c <= 'f') v = v * 16 + (unsigned)(c - 'a' + 10); else return -1; }
        if (n >= max) return -1;
        u[n++] = (unsigned short)v;
    }
    return n;
}

// ---- 1.2: headset bridge (m52audio 1.4, Parameters\VoiceBridge) ---------------------------------------------------------
// Mode for a call, chosen by itself as in the Linux port: off without a call that carries voice, on the loud speaker (its
// button wins) or without headphones; 2 if the headset has a microphone (USB headset), 1 if not (A2DP headphones: the phone listens).
static int BridgeMode(int voice, int speaker, int out, int mic)
{
    if (!voice || speaker || !out) return 0;
    return mic ? 2 : 1;
}

// Sound between two Windows devices: a ring of 4 byte frames (48 kHz, 16 bit stereo), the oldest are dropped when full.
#define RING_FRAMES 32768                               // 0.68 s; a power of two, so the counters may wrap
typedef struct { unsigned Get, Put; unsigned Frames[RING_FRAMES]; unsigned Dropped; } RING;
static unsigned RingCount(const RING* r) { return r->Put - r->Get; }
static void RingPut(RING* r, const unsigned* f, unsigned n)      // f NULL: silence
{
    unsigned i;
    for (i = 0; i < n; i++) {
        if (RingCount(r) == RING_FRAMES) { r->Get++; r->Dropped++; }
        r->Frames[r->Put++ % RING_FRAMES] = f ? f[i] : 0;
    }
}
static void RingKeep(RING* r, unsigned n) { if (RingCount(r) > n) { r->Dropped += RingCount(r) - n; r->Get = r->Put - n; } }    // keeps the newest n
// 1.2.1: loudest sample of n frames of 16 bit stereo (0..32768), for the bridge log
static unsigned PcmPeak(const short* s, unsigned n)
{
    unsigned i, m = 0, a;
    for (i = 0; i < 2 * n; i++) { a = s[i] < 0 ? (unsigned)(-(int)s[i]) : (unsigned)s[i]; if (a > m) m = a; }
    return m;
}
// 1.7.9: automatic gain for the microphone of a headset (26.12: already at 5 cm hardly heard, its Windows volume is at the maximum).
// 48 kHz 16 bit stereo in blocks of at most AGC_BLOCK frames (10 ms). Quiet speech is raised up to AGC_MAX, never above AGC_LIMIT;
// between the words the gate closes, so that the noise is not raised. The gain is remembered for the next word.
#define AGC_BLOCK 480
#define AGC_MAX 16.f                                    // +24 dB
#define AGC_TARGET 12000.f                              // loudest samples of speech after the gain
#define AGC_LIMIT 30000.f
typedef struct { float Gain, Env, Noise, Gate, Last; int Hold; } AGC;
static void AgcReset(AGC* a) { a->Gain = 4; a->Env = 0; a->Noise = 40; a->Gate = 0; a->Last = 1; a->Hold = 0; }
static void AgcBlock(AGC* a, const short* in, short* out, unsigned n)
{
    float peak = (float)PcmPeak(in, n), open = a->Noise * 3.5f, g, from, v; unsigned i;
    if (!n) return;
    if (open < 120) open = 120;
    if (peak < a->Noise) a->Noise += (peak - a->Noise) * 0.05f; else a->Noise *= 1.0005f;       // the quiet moments; slowly up again (4 dB in 10 s)
    if (a->Noise < 5) a->Noise = 5;
    if (a->Noise > 200) a->Noise = 200;
    if (peak > open) {
        a->Hold = 30; a->Gate = 1;                      // 0.3 s
        a->Env = peak > a->Env ? peak : a->Env * 0.992f;
        g = AGC_TARGET / a->Env; if (g < 1) g = 1; if (g > AGC_MAX) g = AGC_MAX;
        if (g < a->Gain) a->Gain = g; else { a->Gain *= 1.02f; if (a->Gain > g) a->Gain = g; }
    } else if (a->Hold) a->Hold--; else a->Gate *= 0.9f;
    g = 1 + (a->Gain - 1) * a->Gate;
    if (peak * g > AGC_LIMIT) g = AGC_LIMIT / peak;
    from = a->Last; if (peak * from > AGC_LIMIT) from = AGC_LIMIT / peak;      // no sample of the ramp is over the limit
    for (i = 0; i < n; i++) {
        v = from + (g - from) * (float)i / (float)n;
        out[2 * i] = (short)((float)in[2 * i] * v); out[2 * i + 1] = (short)((float)in[2 * i + 1] * v);
    }
    a->Last = g;
}
static unsigned RingTake(RING* r, unsigned* f, unsigned n)
{
    unsigned i, c = RingCount(r);
    if (n > c) n = c;
    for (i = 0; i < n; i++) f[i] = r->Frames[r->Get++ % RING_FRAMES];
    return n;
}

// ---- 1.5: network of each SIM (QMI NAS bound to a subscription) ------------------------------------------------------
// GET_SYS_INFO (0x4D): service status TLVs {srv_status (2 = service), true status, preferred data path}: GSM 0x12, WCDMA 0x13,
// LTE 0x14, NR5G 0x4A; system info GSM 0x17, WCDMA 0x18, LTE 0x19: 8 bytes common info, LAC (3), cell id (5), reject (3),
// then network id valid at 19, MCC 3 ASCII digits, MNC 3 (0xFF after a 2 digit MNC). Seen on the phone 18.12 (m52qmi v6).
// GET_SIG_INFO (0x4F): GSM 0x12 rssi (int8), WCDMA 0x13 rssi (int8) ecio, LTE 0x14 rssi, rsrq (int8), rsrp (int16), snr.
enum { RAT_NONE, RAT_GSM, RAT_UMTS, RAT_LTE, RAT_NR };
typedef struct { int Known, Service, Rat, Bars; char Name[16]; } NET;

static void PlmnName(const unsigned char* mcc, const unsigned char* mnc, char* o)
{
    static const struct { const char *Plmn, *Name; } t[] = { { "25501", "Vodafone" }, { "25502", "Kyivstar" }, { "25503", "Kyivstar" },
        { "25506", "lifecell" }, { "25507", "3Mob" }, { "25599", "Phoenix" } };
    char p[7]; int i, k, n = 0;
    for (i = 0; i < 3; i++) if (mcc[i] >= '0' && mcc[i] <= '9') p[n++] = (char)mcc[i];
    for (i = 0; i < 3; i++) if (mnc[i] >= '0' && mnc[i] <= '9') p[n++] = (char)mnc[i];
    p[n] = 0;
    for (i = 0; i < (int)(sizeof t / sizeof t[0]); i++) {
        for (k = 0; t[i].Plmn[k] && t[i].Plmn[k] == p[k]; k++);
        if (!t[i].Plmn[k] && !p[k]) { for (k = 0; t[i].Name[k]; k++) o[k] = t[i].Name[k]; o[k] = 0; return; }
    }
    for (k = 0; k <= n; k++) o[k] = p[k];                // unknown network: its code
}

// GET_SYS_INFO response -> service, radio and the name of the network. 0, or -1 if not usable.
static int NetFromSysInfo(const unsigned char* m, unsigned n, NET* net)
{
    static const unsigned char srv[4] = { 0x4A, 0x14, 0x13, 0x12 }, rat[4] = { RAT_NR, RAT_LTE, RAT_UMTS, RAT_GSM }, sys[4] = { 0x19, 0x19, 0x18, 0x17 };
    unsigned l, i, best = 4, lim = 4; const unsigned char* t;
    net->Service = 0; net->Rat = RAT_NONE; net->Name[0] = 0;
    if (QmiResult(m, n)) return -1;
    for (i = 0; i < 4; i++) {
        t = QmiTlv(m, n, srv[i], &l);
        if (!t || !l) continue;
        if (t[0] == 2 && best == 4) best = i;
        if (t[0] && lim == 4) lim = i;                  // limited service (emergency only) counts as a radio, not as service
    }
    if (best == 4) best = lim;
    if (best == 4) return 0;
    net->Service = best != 4 && (t = QmiTlv(m, n, srv[best], &l)) && l && t[0] == 2;
    net->Rat = rat[best];
    t = QmiTlv(m, n, sys[best], &l);
    if (t && l >= 26 && t[19] == 1) PlmnName(t + 20, t + 23, net->Name);
    return 0;
}

// GET_SIG_INFO response -> 0..4 bars for the radio in use, -1 if not known.
static int SigBars(const unsigned char* m, unsigned n, int rat)
{
    unsigned l; const unsigned char* t; int v;
    if (QmiResult(m, n)) return -1;
    if (rat == RAT_LTE || rat == RAT_NR) {
        if (!(t = QmiTlv(m, n, 0x14, &l)) || l < 4) return -1;
        v = (short)(t[2] | t[3] << 8);                  // RSRP dBm
        return v >= -95 ? 4 : v >= -105 ? 3 : v >= -115 ? 2 : v >= -125 ? 1 : 0;
    }
    if (!(t = QmiTlv(m, n, rat == RAT_UMTS ? 0x13 : 0x12, &l)) || l < 1) return -1;
    v = (signed char)t[0];                              // RSSI dBm
    return v >= -73 ? 4 : v >= -83 ? 3 : v >= -93 ? 2 : v >= -103 ? 1 : 0;
}

// "N <sim> <service> <rat> <bars> <name>\n" or "N <sim> -\n"; returns the length.
static int FormatNet(int sim, const NET* net, char* o)
{
    int n = 0, k;
    o[n++] = 'N'; o[n++] = ' '; o[n++] = (char)('0' + sim); o[n++] = ' ';
    if (!net->Known) o[n++] = '-';
    else {
        o[n++] = (char)('0' + !!net->Service); o[n++] = ' '; o[n++] = (char)('0' + net->Rat); o[n++] = ' ';
        o[n++] = (char)(net->Bars < 0 || net->Bars > 4 ? '9' : '0' + net->Bars); o[n++] = ' ';
        if (!net->Name[0]) o[n++] = '-';
        for (k = 0; net->Name[k] && k < 15; k++) o[n++] = net->Name[k];
    }
    o[n++] = '\n'; o[n] = 0;
    return n;
}
// A line "N ..." (without '\n') -> the SIM (1 or 2) and its network; -1 if malformed.
static int ParseNetLine(const char* s, NET* net)
{
    int sim, k = 0;
    if (s[0] != 'N' || s[1] != ' ' || (s[2] != '1' && s[2] != '2') || s[3] != ' ') return -1;
    sim = s[2] - '0'; s += 4;
    net->Known = 0; net->Service = 0; net->Rat = RAT_NONE; net->Bars = -1; net->Name[0] = 0;
    if (s[0] == '-' && !s[1]) return sim;
    if ((s[0] != '0' && s[0] != '1') || s[1] != ' ' || s[2] < '0' || s[2] > '4' || s[3] != ' ' || s[4] < '0' || s[4] > '9' || (s[4] > '4' && s[4] != '9') || s[5] != ' ' || !s[6]) return -1;
    net->Service = s[0] == '1'; net->Rat = s[2] - '0'; net->Bars = s[4] == '9' ? -1 : s[4] - '0';
    s += 6;
    if (s[0] == '-' && !s[1]) s++;
    for (; *s; s++) { char c = *s; if (k >= 15 || !((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == ':' || c == ')')) return -1; net->Name[k++] = c; }
    net->Name[k] = 0; net->Known = 1;
    return sim;
}

// ---- 1.6.2: is there a card for each SIM? UIM GET_CARD_STATUS (service 0x0B, msg 0x2F), as ModemManager of the Linux port --
// TLV 0x10: u16 session index GW primary, 1x primary, GW secondary, 1x secondary (0xFFFF none; high byte = slot, low = app),
// u8 cards, per card {u8 state (0 absent, 1 present, 2 error), u8 upin state, u8 upin retries, u8 upuk retries, u8 error,
// u8 apps, per app {u8 type, u8 state, u8 perso state, u8 perso feature, u8 perso retries, u8 perso unblock retries,
// u8 aid length, aid, u8 universal pin, u8 pin1 state, pin1 retries, puk1 retries, pin2 state, pin2 retries, puk2 retries}}.
// SIM 1 = the card of the GW primary session (subscription 0), SIM 2 = of the GW secondary one. A card in "error" (Linux,
// 03.11: "error: poll" of a bad contact) counts as none. Other TLVs (0x17 has the ICCIDs) are not read. 0, or -1 if not usable.
static int SimCards(const unsigned char* m, unsigned n, int* sim1, int* sim2)
{
    unsigned l, p, c, k, a, cards, idx[2], st[8]; const unsigned char* t;
    *sim1 = *sim2 = 0;
    if (QmiResult(m, n) || !(t = QmiTlv(m, n, 0x10, &l)) || l < 9) return -1;
    idx[0] = t[0] | t[1] << 8; idx[1] = t[4] | t[5] << 8; cards = t[8]; p = 9;
    for (c = 0; c < cards; c++) {
        if (p + 6 > l) return -1;
        if (c < 8) st[c] = t[p];
        a = t[p + 5]; p += 6;
        for (k = 0; k < a; k++) { if (p + 7 > l || p + 7 + t[p + 6] + 7 > l) return -1; p += 7u + t[p + 6] + 7; }
    }
    for (k = 0; k < 2; k++) {
        unsigned slot = idx[k] >> 8;
        int on = idx[k] != 0xFFFF && slot < cards && slot < 8 && st[slot] == 1;
        if (k) *sim2 = on; else *sim1 = on;
    }
    return 0;
}

// 1.6.5: the slot (1, 2) whose card should get a GW primary session, 0 = none to open, -1 = not usable. Only when the modem has
// NO session at all (all four indexes 0xFFFF) and a card is "present" with a SIM or USIM application (type 1, 2): 18.12 after
// Windows moved to the other slot (netsh slotmapping) the card stayed "detected" with no session, nothing worked; UIM
// CHANGE_PROVISIONING_SESSION primary GW on slot 1 made it ready (16.12 too). With any session the modem chose itself: no change.
static int SimSessionSlot(const unsigned char* m, unsigned n);

// 1.7.10: when the service may open the session of a card that has none: from 40 s after boot (before: 3 min; on both cold boots
// of 26.12 and 27.12 the modem never opened it itself, and Chat said "Cellular unavailable" until then), 4 times, 60 s apart.
// now = ms since boot, at = time of the last try.
#define SESS_FROM 40000u
#define SESS_TRIES 4
static int SessDue(int slot, unsigned now, int tries, unsigned at)
{
    return slot > 0 && now >= SESS_FROM && tries < SESS_TRIES && (!tries || now - at >= 60000u);
}
// 1.7.10: ms between two polls of card and networks: 5 s in the first 5 min while no card is ready (c1, c2: 1 = ready), so that
// the 40 s are not followed by up to 30 s of waiting; else as before 30 s, 60 s in a call.
static unsigned NetGap(unsigned now, int c1, int c2, int calls)
{
    if (calls) return 60000u;
    return now < 300000u && c1 != 1 && c2 != 1 ? 5000u : 30000u;
}

static int SimSessionSlot(const unsigned char* m, unsigned n)
{
    unsigned l, p, c, k, a, cards, want = 0; const unsigned char* t;
    if (QmiResult(m, n) || !(t = QmiTlv(m, n, 0x10, &l)) || l < 9) return -1;
    for (k = 0; k < 8; k++) if (t[k] != 0xFF) return 0;
    cards = t[8]; p = 9;
    for (c = 0; c < cards; c++) {
        unsigned present;
        if (p + 6 > l) return -1;
        present = t[p] == 1; a = t[p + 5]; p += 6;
        for (k = 0; k < a; k++) {
            if (p + 7 > l || p + 7 + t[p + 6] + 7 > l) return -1;
            if (present && !want && c < 2 && (t[p] == 1 || t[p] == 2)) want = c + 1;
            p += 7u + t[p + 6] + 7;
        }
    }
    return (int)want;
}

// 1.6.9: Windows should move to slot 2 (netsh mbn set slotmapping slotindex=1): card 1 is not usable (absent, or "error":
// 18.12 Kyivstar in the physical slot 1 gives no ATR) and card 2 is "present" with a SIM or USIM application. After each boot
// Windows takes slot 1 again and shows "no SIM" while the modem keeps lifecell of slot 2 (18.12 22:58). After the move the
// card of slot 2 becomes card 1, so this is 0 then. 1 = move, 0 = no, -1 = not usable.
static int SimSlotMove(const unsigned char* m, unsigned n)
{
    unsigned l, p, c, k, a, cards, st[2] = { 0, 0 }, app[2] = { 0, 0 }; const unsigned char* t;
    if (QmiResult(m, n) || !(t = QmiTlv(m, n, 0x10, &l)) || l < 9) return -1;
    cards = t[8]; p = 9;
    for (c = 0; c < cards; c++) {
        if (p + 6 > l) return -1;
        if (c < 2) st[c] = t[p];
        a = t[p + 5]; p += 6;
        for (k = 0; k < a; k++) {
            if (p + 7 > l || p + 7 + t[p + 6] + 7 > l) return -1;
            if (c < 2 && (t[p] == 1 || t[p] == 2)) app[c] = 1;
            p += 7u + t[p + 6] + 7;
        }
    }
    return cards >= 2 && st[0] != 1 && st[1] == 1 && app[1];
}
