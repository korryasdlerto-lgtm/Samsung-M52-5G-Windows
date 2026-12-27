// SPDX-License-Identifier: BSD-2-Clause
// m52phone 1.6: SMS of SIM 2 (3GPP TS 23.040 PDUs, GSM 7 bit / UCS-2, concatenated parts). Plain C, tested on the PC.
// The modem keeps the messages (QMI WMS storage UIM 0 / NV 1); the service reads them on the client bound to subscription 1
// (WMS BIND 0x4C, README of the Linux port: SMSC per subscription), the window shows them. Texts and numbers never reach a log.
//   WMS LIST_MESSAGES 0x31: TLV 0x01 storage u8, TLV 0x11 mode u8 (1 = GW) -> TLV 0x01 u32 count, count x {u32 index, u8 tag}
//   WMS RAW_READ 0x22: TLV 0x01 {u8 storage, u32 index}, TLV 0x10 mode -> TLV 0x01 {u8 tag, u8 format, u16 length, PDU with SMSC}
//   WMS MODIFY_TAG 0x23: TLV 0x01 {u8 storage, u32 index, u8 tag}, TLV 0x10 mode;  DELETE 0x24: TLV 0x01 storage, 0x10 index, 0x12 mode
//   WMS RAW_SEND 0x20: TLV 0x01 {u8 format 6 (GW point to point), u16 length, PDU with SMSC (0 = the one of the SIM)}
//   WMS EVENT_REPORT_IND 0x01: TLV 0x10 {u8 storage, u32 index} stored message; TLV 0x11 {u8 ack, u32 transaction, u8 format,
//     u16 length, PDU} transfer only (then SEND_ACK 0x37 {u32 transaction, u8 protocol 1, u8 success 1} if ack is 0)
// Pipe (phone_logic.h): service -> window "E" list cleared, "Q <id> <tag> <time> <from hex> <ref> <total> <seq> <text hex> <sim> <out>"
//   a part, "J <id>" part removed; window -> service "G <sim> <number> <text hex>" send (1.6.1: SIM 1 or 2), "K <id>" read,
//   "O <id>" delete. id = 100000 * storage + index (300000 + n: a message the modem did not store, kept in memory; 500000 and
//   more: the history file of the window; 1.6.6: SIM 1 = 200000 + 50000 * storage + index, not stored 350000 + n, see SmsStoreId);
//   tag 0 read, 1 not read; time yymmddhhmmss; hex = UTF-16, 4 digits a unit;
//   out 1 = sent (From is then the recipient).
#define SMS_PART      160                               // units of one part
#define SMS_MAX_UNITS 400                               // longest text the window sends (UTF-16 units)
#define SMS_MAX_PARTS 7
#define SMS_FROM      24

typedef struct {
    unsigned Id, Tag, Ref, Total, Seq;                  // Total 1 = a single message
    unsigned Sim, Out;                                  // 1.6.1: SIM 1 or 2; 1 = a sent message (From = to whom)
    char Time[13];                                      // yymmddhhmmss
    unsigned short From[SMS_FROM]; int FromLen;
    unsigned short Text[SMS_PART]; int Len;
} SMSPART;

static const unsigned short Gsm7[128] = {
    0x40, 0xA3, 0x24, 0xA5, 0xE8, 0xE9, 0xF9, 0xEC, 0xF2, 0xC7, 0x0A, 0xD8, 0xF8, 0x0D, 0xC5, 0xE5,
    0x394, 0x5F, 0x3A6, 0x393, 0x39B, 0x3A9, 0x3A0, 0x3A8, 0x3A3, 0x398, 0x39E, 0xA0, 0xC6, 0xE6, 0xDF, 0xC9,
    0x20, 0x21, 0x22, 0x23, 0xA4, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x2B, 0x2C, 0x2D, 0x2E, 0x2F,
    0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E, 0x3F,
    0xA1, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4A, 0x4B, 0x4C, 0x4D, 0x4E, 0x4F,
    0x50, 0x51, 0x52, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5A, 0xC4, 0xD6, 0xD1, 0xDC, 0xA7,
    0xBF, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6A, 0x6B, 0x6C, 0x6D, 0x6E, 0x6F,
    0x70, 0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7A, 0xE4, 0xF6, 0xF1, 0xFC, 0xE0 };
static const unsigned char Gsm7ExtCode[10] = { 0x0A, 0x14, 0x28, 0x29, 0x2F, 0x3C, 0x3D, 0x3E, 0x40, 0x65 };
static const unsigned short Gsm7ExtChar[10] = { 0x0C, 0x5E, 0x7B, 0x7D, 0x5C, 0x5B, 0x7E, 0x5D, 0x7C, 0x20AC };

static unsigned Septet(const unsigned char* p, unsigned i) { unsigned b = i * 7, v = p[b / 8] >> (b % 8); if (b % 8 > 1) v |= p[b / 8 + 1] << (8 - b % 8); return v & 0x7F; }

// septets from..count-1 of p (p has (count * 7 + 7) / 8 bytes) -> UTF-16; returns units.
static int Gsm7Unpack(const unsigned char* p, unsigned from, unsigned count, unsigned short* out, int max)
{
    unsigned i; int n = 0, k;
    for (i = from; i < count && n < max; i++) {
        unsigned c = Septet(p, i);
        if (c == 0x1B && i + 1 < count) {
            unsigned e = Septet(p, ++i);
            for (k = 0; k < 10 && Gsm7ExtCode[k] != e; k++);
            out[n++] = k < 10 ? Gsm7ExtChar[k] : Gsm7[e];
        } else out[n++] = Gsm7[c];
    }
    return n;
}

// Semi-octet digits of an address -> characters ('*' '#' too); returns the count.
static int BcdDigits(const unsigned char* p, unsigned digits, unsigned short* out, int max)
{
    unsigned i; int n = 0;
    for (i = 0; i < digits && n < max; i++) { unsigned d = i & 1 ? p[i / 2] >> 4 : p[i / 2] & 15; out[n++] = (unsigned short)(d < 10 ? '0' + d : d == 10 ? '*' : d == 11 ? '#' : '?'); }
    return n;
}

// A stored or received PDU (SMSC first) -> part. 0 (an SMS-DELIVER, or 1.6.1 an SMS-SUBMIT with Out 1 and no time),
// 1 if it is something else (a status report), -1 if malformed.
static int SmsDecode(const unsigned char* d, unsigned n, SMSPART* s)
{
    unsigned p, al, toa, dcs, udl, udhl = 0, k, bytes, mti; int alpha;
    s->Ref = 0; s->Total = 1; s->Seq = 1; s->FromLen = 0; s->Len = 0; s->Time[0] = 0; s->Out = 0;
    if (n < 1 || (p = 1u + d[0]) >= n) return -1;
    mti = d[p] & 3;
    if (mti > 1) return 1;                              // MTI 0 = DELIVER, 1 = SUBMIT
    {   unsigned first = d[p++];
        if (mti == 1) { s->Out = 1; p++; }              // message reference
        if (p + 2 > n) return -1;
        al = d[p++]; toa = d[p++];
        if (al > 20 || p + (al + 1) / 2 > n) return -1;
        if ((toa & 0x70) == 0x50) s->FromLen = Gsm7Unpack(d + p, 0, al * 4 / 7, s->From, SMS_FROM - 1);
        else { if ((toa & 0x70) == 0x10) s->From[s->FromLen++] = '+'; s->FromLen += BcdDigits(d + p, al, s->From + s->FromLen, SMS_FROM - 1 - s->FromLen); }
        p += (al + 1) / 2;
        if (p + 2 > n) return -1;
        p++; dcs = d[p++];                              // PID, DCS
        if (mti == 0) {                                 // the time of the service centre
            if (p + 7 + 1 > n) return -1;
            for (k = 0; k < 6; k++) { s->Time[2 * k] = (char)('0' + (d[p + k] & 15)); s->Time[2 * k + 1] = (char)('0' + (d[p + k] >> 4 & 15)); }
            s->Time[12] = 0; p += 7;
        } else {                                        // validity period: none, 1 byte or 7 bytes
            unsigned vpf = first >> 3 & 3;
            for (k = 0; k < 12; k++) s->Time[k] = '0';
            s->Time[12] = 0;
            p += vpf == 2 ? 1 : vpf ? 7 : 0;
            if (p + 1 > n) return -1;
        }
        udl = d[p++];
        alpha = (dcs & 0xC0) == 0 ? (dcs >> 2 & 3) : (dcs & 0xF0) == 0xF0 ? (dcs >> 2 & 1) : (dcs & 0xF0) == 0xE0 ? 2 : 0;   // 0 GSM 7, 1 8 bit, 2 UCS-2
        bytes = alpha ? udl : (udl * 7 + 7) / 8;
        if (p + bytes > n) return -1;
        if (first & 0x40) {                             // user data header: concatenation
            unsigned i;
            udhl = d[p];
            if (1 + udhl > bytes) return -1;
            for (i = 1; i + 1 < 1 + udhl; i += 2u + d[p + i + 1]) {
                const unsigned char* e = d + p + i + 2; unsigned l = d[p + i + 1];
                if (i + 2 + l > 1 + udhl) return -1;
                if (d[p + i] == 0 && l == 3) { s->Ref = e[0]; s->Total = e[1]; s->Seq = e[2]; }
                if (d[p + i] == 8 && l == 4) { s->Ref = (unsigned)e[0] << 8 | e[1]; s->Total = e[2]; s->Seq = e[3]; }
            }
            if (!s->Total || !s->Seq || s->Seq > s->Total) { s->Total = 1; s->Seq = 1; s->Ref = 0; }
            udhl++;
        }
        if (alpha == 0) s->Len = Gsm7Unpack(d + p, (udhl * 8 + 6) / 7, udl, s->Text, SMS_PART);
        else if (alpha == 2) { for (k = udhl; k + 1 < udl && s->Len < SMS_PART; k += 2) s->Text[s->Len++] = (unsigned short)(d[p + k] << 8 | d[p + k + 1]); }
        else for (k = udhl; k < udl && s->Len < SMS_PART; k++) s->Text[s->Len++] = d[p + k];
    }
    return 0;
}

// ---- sending -------------------------------------------------------------------------------------------------------
static int Gsm7Code(unsigned short c, int* ext)        // septet of a character, -1 if not in the GSM 7 bit alphabet
{
    int k;
    *ext = 0;
    if (c == 0xA0) return -1;                           // the escape slot
    for (k = 0; k < 128; k++) if (Gsm7[k] == c) return k;
    for (k = 0; k < 10; k++) if (Gsm7ExtChar[k] == c) { *ext = 1; return Gsm7ExtCode[k]; }
    return -1;
}
static int SmsNeedsUcs2(const unsigned short* u, int n) { int i, e; for (i = 0; i < n; i++) if (Gsm7Code(u[i], &e) < 0) return 1; return 0; }

// Where each part starts (start[0..total], start[total] = n); returns the parts (0 if more than SMS_MAX_PARTS or empty).
static int SmsSplit(const unsigned short* u, int n, int ucs2, int* start)
{
    int one = ucs2 ? 70 : 160, multi = ucs2 ? 67 : 153, i, used = 0, parts = 1, e, w;
    for (i = 0, w = 0; i < n; i++) { if (!ucs2) { Gsm7Code(u[i], &e); w += 1 + e; } else w++; }
    start[0] = 0;
    if (!n) return 0;
    if (w <= one) { start[1] = n; return 1; }
    for (i = 0; i < n; i++) {
        int c = ucs2 ? 1 : (Gsm7Code(u[i], &e), 1 + e);
        if (used + c > multi || (ucs2 && used + 1 == multi && u[i] >= 0xD800 && u[i] < 0xDC00)) {
            if (parts == SMS_MAX_PARTS) return 0;
            start[parts++] = i; used = 0;
        }
        used += c;
    }
    start[parts] = n;
    return parts;
}

// SMS-SUBMIT of the part seq (1..total) of u[a..b), SMSC of the SIM, no validity period. Returns the PDU length.
static int SmsSubmit(const char* number, const unsigned short* u, int a, int b, int ucs2, int total, int seq, unsigned ref, unsigned char* o)
{
    int n = 0, i, digits = 0, udh = total > 1 ? 6 : 0, lenAt;
    const char* s = number[0] == '+' ? number + 1 : number;
    o[n++] = 0;                                         // SMSC: the one of the SIM
    o[n++] = (unsigned char)(0x01 | (udh ? 0x40 : 0)); o[n++] = 0;      // SUBMIT, message reference by the modem
    while (s[digits]) digits++;
    o[n++] = (unsigned char)digits; o[n++] = number[0] == '+' ? 0x91 : 0x81;
    for (i = 0; i < digits; i += 2) {
        unsigned lo = s[i] == '*' ? 10 : s[i] == '#' ? 11 : (unsigned)(s[i] - '0'), hi = i + 1 < digits ? (s[i + 1] == '*' ? 10u : s[i + 1] == '#' ? 11u : (unsigned)(s[i + 1] - '0')) : 15;
        o[n++] = (unsigned char)(lo | hi << 4);
    }
    o[n++] = 0; o[n++] = ucs2 ? 8 : 0;                  // PID, DCS
    lenAt = n++;
    if (udh) { o[n++] = 5; o[n++] = 0; o[n++] = 3; o[n++] = (unsigned char)ref; o[n++] = (unsigned char)total; o[n++] = (unsigned char)seq; }
    if (ucs2) {
        for (i = a; i < b; i++) { o[n++] = (unsigned char)(u[i] >> 8); o[n++] = (unsigned char)u[i]; }
        o[lenAt] = (unsigned char)(n - lenAt - 1);
    } else {
        unsigned sept = udh ? 7 : 0, base = (unsigned)lenAt + 1, k; int e, c;
        for (k = base + (unsigned)udh; k < base + 160; k++) o[k] = 0;
        for (i = a; i < b; i++) {
            c = Gsm7Code(u[i], &e);
            if (e) { unsigned bit = sept * 7; o[base + bit / 8] |= (unsigned char)(0x1B << (bit % 8)); if (bit % 8 > 1) o[base + bit / 8 + 1] |= (unsigned char)(0x1B >> (8 - bit % 8)); sept++; }
            { unsigned bit = sept * 7; o[base + bit / 8] |= (unsigned char)(c << (bit % 8)); if (bit % 8 > 1) o[base + bit / 8 + 1] |= (unsigned char)(c >> (8 - bit % 8)); sept++; }
        }
        o[lenAt] = (unsigned char)sept;
        n = (int)(base + (sept * 7 + 7) / 8);
    }
    return n;
}

// ---- pipe lines ----------------------------------------------------------------------------------------------------
static int PutHex16(char* o, const unsigned short* u, int n) { int i, d, k = 0; for (i = 0; i < n; i++) for (d = 3; d >= 0; d--) o[k++] = "0123456789abcdef"[u[i] >> (4 * d) & 15]; return k; }
static const char* GetHex16(const char* s, unsigned short* u, int max, int* n)
{
    *n = 0;
    if (*s == '-') return s + 1;
    while ((*s >= '0' && *s <= '9') || (*s >= 'a' && *s <= 'f')) {
        unsigned v = 0; int d;
        for (d = 0; d < 4; d++, s++) { if (*s >= '0' && *s <= '9') v = v * 16 + (unsigned)(*s - '0'); else if (*s >= 'a' && *s <= 'f') v = v * 16 + (unsigned)(*s - 'a' + 10); else return 0; }
        if (*n >= max) return 0;
        u[(*n)++] = (unsigned short)v;
    }
    return s;
}
#define SMS_LINE (32 + 13 + 4 * SMS_FROM + 4 * SMS_PART)

// "Q <id> <tag> <time> <from> <ref> <total> <seq> <text>\n"; returns the length.
static int FormatSmsLine(const SMSPART* s, char* o)
{
    int n = 0;
    o[n++] = 'Q'; o[n++] = ' '; n += PlPutNum(o + n, s->Id); o[n++] = ' '; n += PlPutNum(o + n, s->Tag); o[n++] = ' ';
    { int k; for (k = 0; k < 12; k++) o[n++] = s->Time[k] >= '0' && s->Time[k] <= '9' ? s->Time[k] : '0'; }
    o[n++] = ' '; if (s->FromLen) n += PutHex16(o + n, s->From, s->FromLen); else o[n++] = '-';
    o[n++] = ' '; n += PlPutNum(o + n, s->Ref); o[n++] = ' '; n += PlPutNum(o + n, s->Total); o[n++] = ' '; n += PlPutNum(o + n, s->Seq);
    o[n++] = ' '; if (s->Len) n += PutHex16(o + n, s->Text, s->Len); else o[n++] = '-';
    o[n++] = ' '; o[n++] = s->Sim == 1 ? '1' : '2'; o[n++] = ' '; o[n++] = s->Out ? '1' : '0';     // 1.6.1
    o[n++] = '\n'; o[n] = 0;
    return n;
}
static int ParseSmsLine(const char* s, SMSPART* p)
{
    unsigned v[3]; int k;
    if (s[0] != 'Q' || s[1] != ' ' || !(s = PlNum(s + 2, &p->Id)) || *s++ != ' ' || !(s = PlNum(s, &p->Tag)) || *s++ != ' ') return -1;
    for (k = 0; k < 12; k++) { if (s[k] < '0' || s[k] > '9') return -1; p->Time[k] = s[k]; }
    p->Time[12] = 0; s += 12;
    if (*s++ != ' ' || !(s = GetHex16(s, p->From, SMS_FROM - 1, &p->FromLen)) || *s++ != ' ') return -1;
    for (k = 0; k < 3; k++) if (!(s = PlNum(s, &v[k])) || *s++ != ' ') return -1;
    p->Ref = v[0]; p->Total = v[1]; p->Seq = v[2];
    if (!p->Total || !p->Seq || p->Seq > p->Total || p->Total > 255) return -1;
    if (!(s = GetHex16(s, p->Text, SMS_PART, &p->Len)) || s[0] != ' ' || (s[1] != '1' && s[1] != '2') || s[2] != ' ' || (s[3] != '0' && s[3] != '1') || s[4]) return -1;
    p->Sim = (unsigned)(s[1] - '0'); p->Out = (unsigned)(s[3] - '0');
    return 0;
}
// "G <sim> <number> <hex>" -> SIM (1, 2), number and text; 0 if malformed (also text longer than SMS_MAX_UNITS, or too many parts).
static int ParseSmsSend(const char* s, int* sim, char* number, unsigned short* u, int* n)
{
    int i, st[SMS_MAX_PARTS + 1];
    if (s[0] != 'G' || s[1] != ' ' || (s[2] != '1' && s[2] != '2') || s[3] != ' ') return 0;
    *sim = s[2] - '0'; s += 2;
    for (i = 0; s[2 + i] && s[2 + i] != ' ' && i < MAX_NUMBER; i++) number[i] = s[2 + i];
    number[i] = 0;
    if (s[2 + i] != ' ' || !ValidNumber(number) || !(s = GetHex16(s + 3 + i, u, SMS_MAX_UNITS, n)) || *s || !*n) return 0;
    return SmsSplit(u, *n, SmsNeedsUcs2(u, *n), st) > 0;
}
// 1.6.1: a PDU that came only as an indication: with the SMSC first, or (some modems) without it.
static int SmsDecodeAny(const unsigned char* d, unsigned n, SMSPART* s)
{
    unsigned char t[256]; unsigned i; int r = SmsDecode(d, n, s);
    if (r == 0 || n + 1 > sizeof t) return r;
    t[0] = 0; for (i = 0; i < n; i++) t[1 + i] = d[i];
    return SmsDecode(t, n + 1, s) == 0 ? 0 : r;
}
// 1.6.1: the same part (a message kept by the window and sent again by the service)?
static int SmsSame(const SMSPART* a, const SMSPART* b)
{
    int i;
    if (a->Ref != b->Ref || a->Total != b->Total || a->Seq != b->Seq || a->Len != b->Len || a->FromLen != b->FromLen || a->Out != b->Out || a->Sim != b->Sim) return 0;
    for (i = 0; i < 12; i++) if (a->Time[i] != b->Time[i]) return 0;
    for (i = 0; i < a->Len; i++) if (a->Text[i] != b->Text[i]) return 0;
    for (i = 0; i < a->FromLen; i++) if (a->From[i] != b->From[i]) return 0;
    return 1;
}

// LIST_MESSAGES response -> indexes and tags; returns the count, -1 if not usable.
// 1.6.6: ids of both SIMs. SIM 2 as before (100000 * storage + index, 300000.. not stored), SIM 1 in the free ranges
// 200000 + 50000 * storage + index and 350000.. (the window takes 300000 and more as "not stored", K/O only below 400000).
static unsigned SmsStoreId(int sim, unsigned storage, unsigned index)
{
    return sim == 1 ? 200000u + storage * 50000u + index % 50000u : storage * 100000u + index % 100000u;
}
static unsigned SmsMemId(int sim, unsigned n) { return (sim == 1 ? 350000u : 300000u) + n % 50000u; }
// The SIM (1, 2) of an id, and for a stored one its storage and index: 0; -1 if not stored by the modem (or not ours).
static int SmsIdWhere(unsigned id, int* sim, unsigned* storage, unsigned* index)
{
    *sim = id < 200000 || (id >= 300000 && id < 350000) ? 2 : 1;
    if (id < 200000) { *storage = id / 100000; *index = id % 100000; return 0; }
    if (id < 300000) { *storage = (id - 200000) / 50000; *index = (id - 200000) % 50000; return 0; }
    return -1;
}
static int SmsList(const unsigned char* m, unsigned n, unsigned* index, unsigned* tag, int max)
{
    unsigned l, c, i; const unsigned char* t;
    if (QmiResult(m, n) || !(t = QmiTlv(m, n, 1, &l)) || l < 4) return -1;
    c = t[0] | t[1] << 8 | t[2] << 16 | (unsigned)t[3] << 24;
    for (i = 0; i < c && (int)i < max && 4 + 5 * (i + 1) <= l; i++) {
        const unsigned char* e = t + 4 + 5 * i;
        index[i] = e[0] | e[1] << 8 | e[2] << 16 | (unsigned)e[3] << 24; tag[i] = e[4];
    }
    return (int)i;
}
