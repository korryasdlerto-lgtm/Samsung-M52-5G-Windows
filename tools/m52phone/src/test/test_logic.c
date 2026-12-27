// Host test of phone_logic.h and phone_layout.h: gcc -fsanitize=address,undefined; run.sh builds and runs it.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../phone_logic.h"
#include "../phone_layout.h"
#include "../phone_touch.h"
#include "../phone_sms.h"

// A QMI response: 8 byte router header, type 2, txn, msg 0x2F, length, then the TLVs given as (type, length, bytes).
static unsigned Msg(unsigned char* m, const unsigned char* tlvs, unsigned tl)
{
    memset(m, 0, 15); m[8] = 2; m[9] = 7; m[11] = 0x2F; m[13] = (unsigned char)tl; m[14] = (unsigned char)(tl >> 8);
    memcpy(m + 15, tlvs, tl);
    return 15 + tl;
}

static void TestParse(void)
{
    unsigned char m[512]; CALLS c; unsigned n;
    // incoming call as on the phone 13.12: result ok, call 1 INCOMING (2) direction 2, number "+380000000001"
    static const unsigned char in[] = { 2, 4, 0, 0, 0, 0, 0,
        0x10, 8, 0, 1, 1, 2, 0, 2, 3, 0, 0,
        0x11, 17, 0, 1, 1, 0, 13, '+', '3', '8', '0', '0', '0', '0', '0', '0', '0', '0', '0', '1',
        0x25, 4, 0, 1, 2, 3, 4 };
    n = Msg(m, in, sizeof in);
    assert(ParseCalls(m, n, &c) == 0 && c.Count == 1 && c.Call[0].Id == 1 && c.Call[0].State == CS_INCOMING && c.Call[0].Dir == 2);
    assert(!strcmp(c.Call[0].Number, "+380000000001"));
    assert(ScreenFor(&c) == SCR_INCOMING && !VoiceWanted(&c));
    // the same while talking
    { unsigned char t[sizeof in]; memcpy(t, in, sizeof in); t[12] = CS_CONVERSATION; n = Msg(m, t, sizeof t);
      assert(ParseCalls(m, n, &c) == 0 && c.Call[0].State == CS_CONVERSATION && ScreenFor(&c) == SCR_CALL && VoiceWanted(&c)); }
    // no calls: result only
    { static const unsigned char none[] = { 2, 4, 0, 0, 0, 0, 0 }; n = Msg(m, none, sizeof none);
      assert(ParseCalls(m, n, &c) == 0 && c.Count == 0 && ScreenFor(&c) == SCR_DIAL && !VoiceWanted(&c)); }
    // error result
    { static const unsigned char err[] = { 2, 4, 0, 1, 0, 0x1a, 0 }; n = Msg(m, err, sizeof err);
      assert(ParseCalls(m, n, &c) == -1 && c.Count == 0 && QmiResult(m, n) == 0x1001a); }
    // outgoing, ended call left out, cut TLV
    { static const unsigned char two[] = { 2, 4, 0, 0, 0, 0, 0,
        0x10, 15, 0, 2, 1, CS_END, 0, 1, 3, 0, 0, 2, CS_ALERTING, 0, 1, 3, 0, 0 };
      n = Msg(m, two, sizeof two);
      assert(ParseCalls(m, n, &c) == 0 && c.Count == 1 && c.Call[0].Id == 2 && c.Call[0].State == CS_ALERTING && !c.Call[0].Number[0] && VoiceWanted(&c));
      n = Msg(m, two, sizeof two - 3);  // the TLV says 15 bytes, the message has 12
      assert(ParseCalls(m, n, &c) == 0 && c.Count == 0); }
    // number with junk and a + in the middle: only allowed characters stay
    { static const unsigned char j[] = { 2, 4, 0, 0, 0, 0, 0, 0x10, 8, 0, 1, 5, CS_CONVERSATION, 0, 1, 3, 0, 0,
        0x11, 10, 0, 1, 5, 0, 6, '1', '2', '+', 'a', '*', '#' };
      n = Msg(m, j, sizeof j);
      assert(ParseCalls(m, n, &c) == 0 && !strcmp(c.Call[0].Number, "12*#")); }
    // number TLV longer than the message: ignored
    { static const unsigned char j[] = { 2, 4, 0, 0, 0, 0, 0, 0x10, 8, 0, 1, 5, CS_CONVERSATION, 0, 1, 3, 0, 0,
        0x11, 6, 0, 1, 5, 0, 9, '1', '2' };
      n = Msg(m, j, sizeof j);
      assert(ParseCalls(m, n, &c) == 0 && c.Count == 1 && !c.Call[0].Number[0]); }
    // short message
    assert(ParseCalls(m, 10, &c) == -1);
    // 5 calls reported: only MAX_CALLS kept
    { unsigned char b[7 + 3 + 1 + 35]; unsigned k; memcpy(b, (unsigned char[]){ 2, 4, 0, 0, 0, 0, 0 }, 7);
      b[7] = 0x10; b[8] = 36; b[9] = 0; b[10] = 5; for (k = 0; k < 5; k++) { unsigned char* e = b + 11 + 7 * k; e[0] = (unsigned char)(k + 1); e[1] = CS_HOLD; e[2] = 0; e[3] = 1; e[4] = 3; e[5] = e[6] = 0; }
      n = Msg(m, b, sizeof b); assert(ParseCalls(m, n, &c) == 0 && c.Count == MAX_CALLS); }
}

// 1.6: SMS of SIM 2
static int HexBytes(const char* h, unsigned char* o) { int n = 0; unsigned v; while (h[0] && h[1] && sscanf(h, "%2x", &v) == 1) { o[n++] = (unsigned char)v; h += 2; } return n; }
static int U16Eq(const unsigned short* u, int n, const char* a) { int i; if ((int)strlen(a) != n) return 0; for (i = 0; i < n; i++) if (u[i] != (unsigned char)a[i]) return 0; return 1; }
static int ToDeliver(const unsigned char* sub, int n, unsigned char* d)    // SUBMIT (our encoder) -> DELIVER with a fixed time
{
    int i = 0, k = 0, al = sub[3], dl = 2 + (al + 1) / 2;
    d[k++] = 0; d[k++] = (unsigned char)(sub[1] & 0x40);
    for (i = 3; i < 3 + dl; i++) d[k++] = sub[i];
    d[k++] = sub[i++]; d[k++] = sub[i++];               // PID, DCS
    { static const unsigned char t[7] = { 0x62, 0x21, 0x81, 0x71, 0x95, 0x30, 0x80 }; memcpy(d + k, t, 7); k += 7; }
    while (i < n) d[k++] = sub[i++];
    return k;
}
static void TestSms(void)
{
    unsigned char d[300], o[300], e[300]; SMSPART s, q; int n, k, st[SMS_MAX_PARTS + 1], parts, i; char line[SMS_LINE + 2];
    unsigned short u[600];
    // 3GPP example: from +31641600986, 26.08.02 19:37:41, "How are you?"
    n = HexBytes("07911326040000F0040B911346610089F60000208062917314080CC8F71D14969741F977FD07", d);
    assert(SmsDecode(d, (unsigned)n, &s) == 0 && U16Eq(s.From, s.FromLen, "+31641600986") && U16Eq(s.Text, s.Len, "How are you?") && !strcmp(s.Time, "020826193741") && s.Total == 1);
    assert(!s.Out);
    d[8] = 0x02; assert(SmsDecode(d, (unsigned)n, &s) == 1);                 // a status report is not shown
    // 1.6.1: without the SMSC (as an indication may bring it): SmsDecodeAny takes it too
    d[8] = 0x04; assert(SmsDecodeAny(d + 8, (unsigned)n - 8, &s) == 0 && U16Eq(s.Text, s.Len, "How are you?") && SmsDecodeAny(d, (unsigned)n, &s) == 0);
    d[8] = 0x04; assert(SmsDecode(d, 12, &s) == -1 && SmsDecode(d, 0, &s) == -1 && SmsDecode(d, (unsigned)n - 1, &s) == -1);
    // the known packing of "hellohello"
    { unsigned short h[10]; for (i = 0; i < 10; i++) h[i] = (unsigned short)"hellohello"[i];
      assert(SmsSplit(h, 10, 0, st) == 1 && st[1] == 10 && !SmsNeedsUcs2(h, 10));
      n = SmsSubmit("123", h, 0, 10, 0, 1, 1, 0, o);
      assert(n == 10 + 9 && o[0] == 0 && o[1] == 1 && o[3] == 3 && o[4] == 0x81 && o[5] == 0x21 && o[6] == 0xF3 && o[9] == 10);
      { static const unsigned char want[9] = { 0xE8, 0x32, 0x9B, 0xFD, 0x46, 0x97, 0xD9, 0xEC, 0x37 }; assert(!memcmp(o + 10, want, 9)); }
      // 1.6.1: a SUBMIT kept on the SIM is shown as sent: the recipient, no time
      assert(SmsDecode(o, (unsigned)n, &s) == 0 && s.Out == 1 && U16Eq(s.From, s.FromLen, "123") && U16Eq(s.Text, s.Len, "hellohello") && !strcmp(s.Time, "000000000000"));
      { unsigned char v[64]; memcpy(v, o, 9); v[1] |= 0x10; v[9] = 0xA7; memcpy(v + 10, o + 9, (size_t)n - 9);     // relative validity period
        assert(SmsDecode(v, (unsigned)n + 1, &s) == 0 && s.Out == 1 && U16Eq(s.Text, s.Len, "hellohello")); } }
    // Cyrillic: UCS-2, round trip through a DELIVER
    { static const unsigned short ru[6] = { 0x41F, 0x440, 0x438, 0x432, 0x435, 0x442 };
      assert(SmsNeedsUcs2(ru, 6) && SmsSplit(ru, 6, 1, st) == 1);
      n = SmsSubmit("+380000000001", ru, 0, 6, 1, 1, 1, 0, o); assert(o[4] == 0x91 && o[3] == 12);
      k = ToDeliver(o, n, e); assert(SmsDecode(e, (unsigned)k, &s) == 0 && s.Len == 6 && !memcmp(s.Text, ru, 12) && U16Eq(s.From, s.FromLen, "+380000000001") && !strcmp(s.Time, "261218175903")); }
    // long text with GSM extension characters: 3 parts of 7 bit, each decodes back
    { int len = 0, got = 0; static unsigned short back[SMS_MAX_UNITS];
      for (i = 0; i < 330; i++) u[len++] = (unsigned short)(i % 37 == 5 ? 0x20AC : i % 41 == 7 ? '[' : 'a' + i % 26);
      parts = SmsSplit(u, len, 0, st); assert(parts == 3 && st[parts] == len);
      for (k = 0; k < parts; k++) {
          int w = 0, j, x; for (j = st[k]; j < st[k + 1]; j++) { Gsm7Code(u[j], &x); w += 1 + x; } assert(w <= 153);
          n = SmsSubmit("100", u, st[k], st[k + 1], 0, parts, k + 1, 77, o); assert(n <= 140 + 1 + 3 + 2 + 2 + 3);
          i = ToDeliver(o, n, e); assert(SmsDecode(e, (unsigned)i, &s) == 0 && s.Ref == 77 && (int)s.Total == parts && (int)s.Seq == k + 1);
          memcpy(back + got, s.Text, (size_t)s.Len * 2); got += s.Len;
      }
      assert(got == len && !memcmp(back, u, (size_t)len * 2)); }
    // UCS-2 split: 67 a part, no part over 7
    for (i = 0; i < 200; i++) u[i] = 0x430;
    assert(SmsSplit(u, 70, 1, st) == 1 && SmsSplit(u, 71, 1, st) == 2 && st[1] == 67 && SmsSplit(u, 200, 1, st) == 3);
    for (i = 0; i < 600; i++) u[i] = 0x430;
    assert(SmsSplit(u, SMS_MAX_UNITS, 1, st) == 6 && SmsSplit(u, 7 * 67, 1, st) == 7 && SmsSplit(u, 7 * 67 + 1, 1, st) == 0 && SmsSplit(u, 0, 0, st) == 0);
    n = SmsSubmit("1", u, 0, 67, 1, 3, 2, 9, o); k = ToDeliver(o, n, e);
    assert(SmsDecode(e, (unsigned)k, &s) == 0 && s.Len == 67 && s.Ref == 9 && s.Total == 3 && s.Seq == 2);
    // alphanumeric sender "Kyivstar" (TOA 0xD0, 7 bit packed)
    n = HexBytes("00040ED0CB7CDA3EA787E5000062218171953080026937", d);
    assert(SmsDecode(d, (unsigned)n, &s) == 0 && U16Eq(s.From, s.FromLen, "Kyivstar") && s.Len == 2 && s.Text[0] == 'i' && s.Text[1] == 'n');
    // lines
    s.Id = 100003; s.Tag = 1; s.Ref = 0; s.Total = 1; s.Seq = 1; s.Sim = 2; s.Out = 0;
    n = FormatSmsLine(&s, line); assert(n <= SMS_LINE && line[n - 1] == '\n');
    line[n - 1] = 0; assert(ParseSmsLine(line, &q) == 0 && q.Id == 100003 && q.Tag == 1 && U16Eq(q.From, q.FromLen, "Kyivstar") && q.Len == 2 && !strcmp(q.Time, s.Time) && q.Sim == 2 && !q.Out && SmsSame(&s, &q));
    q.Text[1]++; assert(!SmsSame(&s, &q));
    s.Sim = 1; s.Out = 1; n = FormatSmsLine(&s, line); line[n - 1] = 0; assert(ParseSmsLine(line, &q) == 0 && q.Sim == 1 && q.Out == 1);
    { SMSPART big = s; big.Sim = 2; big.Len = SMS_PART; big.FromLen = SMS_FROM - 1; for (i = 0; i < SMS_PART; i++) big.Text[i] = 0xffff; for (i = 0; i < SMS_FROM - 1; i++) big.From[i] = '9';
      n = FormatSmsLine(&big, line); assert(n <= SMS_LINE && n <= MAX_PIPE && 3 + MAX_NUMBER + 4 * SMS_MAX_UNITS <= MAX_PIPE); line[n - 1] = 0; assert(ParseSmsLine(line, &q) == 0 && q.Len == SMS_PART); }
    assert(ParseSmsLine("Q 1 0 261218175903 - 0 1 1 - 2 0", &q) == 0 && !q.Len && !q.FromLen);
    assert(ParseSmsLine("Q 1 0 261218175903 - 0 1 1 -", &q) == -1 && ParseSmsLine("Q 1 0 261218175903 - 0 1 1 - 3 0", &q) == -1 && ParseSmsLine("Q 1 0 261218175903 - 0 1 1 - 2 2", &q) == -1);
    assert(ParseSmsLine("Q 1 0 26121817590 - 0 1 1 - 2 0", &q) == -1 && ParseSmsLine("Q 1 0 261218175903 - 0 1 2 - 2 0", &q) == -1 && ParseSmsLine("Q 1 0 261218175903 00 0 1 1 - 2 0", &q) == -1);
    { char num[MAX_NUMBER + 1]; int m, sim;
      assert(ParseSmsSend("G 2 +380000000001 041f0440", &sim, num, u, &m) && sim == 2 && !strcmp(num, "+380000000001") && m == 2 && u[0] == 0x41f);
      assert(ParseSmsSend("G 1 123 0041", &sim, num, u, &m) && sim == 1 && m == 1);
      {   // 1.6.6: ids of both SIMs, apart from each other, from the window history (500000..) and below 400000 (K/O)
          int s1; unsigned st, ix, cmdId; unsigned stv, inv;
          for (st = 0; st < 2; st++) for (ix = 0; ix < 300; ix += 37) {
              unsigned a1 = SmsStoreId(1, st, ix), a2 = SmsStoreId(2, st, ix);
              assert(a1 != a2 && a1 >= 200000 && a1 < 300000 && a2 < 200000);
              assert(!SmsIdWhere(a1, &s1, &stv, &inv) && s1 == 1 && stv == st && inv == ix);
              assert(!SmsIdWhere(a2, &s1, &stv, &inv) && s1 == 2 && stv == st && inv == ix);
              { char cmd[24]; sprintf(cmd, "O %u", a1); assert(ParseCommand(cmd, num, &cmdId) == 'O' && cmdId == a1); }
          }
          assert(SmsMemId(2, 7) == 300007 && SmsMemId(1, 7) == 350007 && SmsMemId(1, 50007) == 350007);
          assert(SmsIdWhere(300007, &s1, &stv, &inv) == -1 && s1 == 2 && SmsIdWhere(350007, &s1, &stv, &inv) == -1 && s1 == 1);
      }
      assert(!ParseSmsSend("G 123 0041", &sim, num, u, &m) && !ParseSmsSend("G 3 123 0041", &sim, num, u, &m));
      assert(!ParseSmsSend("G 2 123 ", &sim, num, u, &m) && !ParseSmsSend("G 2 12a 0041", &sim, num, u, &m) && !ParseSmsSend("G 2 123 004", &sim, num, u, &m) && !ParseSmsSend("G 2 123", &sim, num, u, &m)); }
    // LIST_MESSAGES
    { static const unsigned char l[] = { 2, 4, 0, 0, 0, 0, 0, 0x01, 14, 0, 2, 0, 0, 0, 5, 0, 0, 0, 1, 7, 1, 0, 0, 0 }; unsigned idx[4], tg[4]; unsigned char m[64];
      n = Msg(m, l, sizeof l); assert(SmsList(m, (unsigned)n, idx, tg, 4) == 2 && idx[0] == 5 && tg[0] == 1 && idx[1] == 263 && tg[1] == 0);
      assert(SmsList(m, (unsigned)n, idx, tg, 1) == 1); }
    printf("sms ok\n");
}

// 1.5: NAS GET_SYS_INFO / GET_SIG_INFO and the "N" lines
static void TestNet(void)
{
    unsigned char m[256], sys[26]; unsigned n; NET net; char o[32]; int k;
    // LTE in service on 255 03 (Kyivstar), WCDMA none; MNC as 2 digits and 0xFF
    memset(sys, 0, sizeof sys); sys[19] = 1; memcpy(sys + 20, "255", 3); sys[23] = '0'; sys[24] = '3'; sys[25] = 0xFF;
    { unsigned char b[7 + 6 + 6 + 3 + 26]; unsigned p = 0;
      memcpy(b, (unsigned char[]){ 2, 4, 0, 0, 0, 0, 0 }, 7); p = 7;
      b[p++] = 0x14; b[p++] = 3; b[p++] = 0; b[p++] = 2; b[p++] = 2; b[p++] = 1;
      b[p++] = 0x13; b[p++] = 3; b[p++] = 0; b[p++] = 0; b[p++] = 0; b[p++] = 0;
      b[p++] = 0x19; b[p++] = 26; b[p++] = 0; memcpy(b + p, sys, 26); p += 26;
      n = Msg(m, b, p); }
    assert(NetFromSysInfo(m, n, &net) == 0 && net.Service && net.Rat == RAT_LTE && !strcmp(net.Name, "Kyivstar"));
    // GSM limited (1) only on 255 06: radio GSM, no service, lifecell
    memcpy(sys + 20, "255", 3); sys[23] = '0'; sys[24] = '6';
    { unsigned char b[7 + 6 + 29]; unsigned p = 7;
      memcpy(b, (unsigned char[]){ 2, 4, 0, 0, 0, 0, 0 }, 7);
      b[p++] = 0x12; b[p++] = 3; b[p++] = 0; b[p++] = 1; b[p++] = 1; b[p++] = 0;
      b[p++] = 0x17; b[p++] = 26; b[p++] = 0; memcpy(b + p, sys, 26); p += 26;
      n = Msg(m, b, p); }
    assert(NetFromSysInfo(m, n, &net) == 0 && !net.Service && net.Rat == RAT_GSM && !strcmp(net.Name, "lifecell"));
    // unknown network: its code; no network id: no name
    memcpy(sys + 20, "260", 3); sys[23] = '0'; sys[24] = '1'; sys[25] = '5';
    { unsigned char b[7 + 6 + 29]; unsigned p = 7;
      memcpy(b, (unsigned char[]){ 2, 4, 0, 0, 0, 0, 0 }, 7);
      b[p++] = 0x13; b[p++] = 3; b[p++] = 0; b[p++] = 2; b[p++] = 2; b[p++] = 1;
      b[p++] = 0x18; b[p++] = 26; b[p++] = 0; memcpy(b + p, sys, 26); p += 26;
      n = Msg(m, b, p);
      assert(NetFromSysInfo(m, n, &net) == 0 && net.Service && net.Rat == RAT_UMTS && !strcmp(net.Name, "260015"));
      b[7 + 6 + 3 + 19] = 0; n = Msg(m, b, p);
      assert(NetFromSysInfo(m, n, &net) == 0 && net.Rat == RAT_UMTS && !net.Name[0]); }
    // nothing: no radio; error: -1
    { static const unsigned char none[] = { 2, 4, 0, 0, 0, 0, 0, 0x14, 3, 0, 0, 0, 0 }; n = Msg(m, none, sizeof none);
      assert(NetFromSysInfo(m, n, &net) == 0 && !net.Service && net.Rat == RAT_NONE); }
    { static const unsigned char err[] = { 2, 4, 0, 1, 0, 0x1a, 0 }; n = Msg(m, err, sizeof err); assert(NetFromSysInfo(m, n, &net) == -1 && SigBars(m, n, RAT_LTE) == -1); }
    // bars: LTE by RSRP, WCDMA/GSM by RSSI
    { unsigned char b[] = { 2, 4, 0, 0, 0, 0, 0, 0x14, 6, 0, (unsigned char)-70, (unsigned char)-10, 0, 0, 10, 0,
                            0x13, 2, 0, (unsigned char)-80, 0, 0x12, 1, 0, (unsigned char)-110 };
      static const short rsrp[] = { -80, -100, -110, -120, -130 }; static const int want[] = { 4, 3, 2, 1, 0 };
      for (k = 0; k < 5; k++) { b[12] = (unsigned char)(rsrp[k] & 255); b[13] = (unsigned char)(rsrp[k] >> 8 & 255); n = Msg(m, b, sizeof b); assert(SigBars(m, n, RAT_LTE) == want[k] && SigBars(m, n, RAT_NR) == want[k]); }
      assert(SigBars(m, n, RAT_UMTS) == 3 && SigBars(m, n, RAT_GSM) == 0);
      n = Msg(m, b, 7); assert(SigBars(m, n, RAT_LTE) == -1 && SigBars(m, n, RAT_GSM) == -1); }
    // lines
    net.Known = 1; net.Service = 1; net.Rat = RAT_LTE; net.Bars = 3; strcpy(net.Name, "Kyivstar");
    k = FormatNet(1, &net, o); assert(!strcmp(o, "N 1 1 3 3 Kyivstar\n") && k == (int)strlen(o));
    o[k - 1] = 0; { NET b; assert(ParseNetLine(o, &b) == 1 && b.Known && b.Service && b.Rat == RAT_LTE && b.Bars == 3 && !strcmp(b.Name, "Kyivstar")); }
    net.Service = 0; net.Bars = -1; net.Name[0] = 0; net.Rat = RAT_NONE;
    FormatNet(2, &net, o); assert(!strcmp(o, "N 2 0 0 9 -\n"));
    { NET b; assert(ParseNetLine("N 2 0 0 9 -", &b) == 2 && b.Known && b.Bars == -1 && !b.Name[0]); }
    net.Known = 0; FormatNet(2, &net, o); assert(!strcmp(o, "N 2 -\n"));
    { NET b; assert(ParseNetLine("N 2 -", &b) == 2 && !b.Known);
      assert(ParseNetLine("N 3 -", &b) == -1 && ParseNetLine("N 1 1 3 5 x", &b) == -1 && ParseNetLine("N 1 1 5 3 x", &b) == -1 && ParseNetLine("N 1 1 3 3 ", &b) == -1);
      assert(ParseNetLine("N 1 1 3 3 a b", &b) == -1 && ParseNetLine("N 1 1 3 3 0123456789abcdef", &b) == -1 && ParseNetLine("N 1 2 3 3 x", &b) == -1); }
    { NET b; memcpy(net.Name, "0123456789abcdef", 16); net.Known = 1; k = FormatNet(1, &net, o); assert(k < 32); o[k - 1] = 0; assert(ParseNetLine(o, &b) == 1 && strlen(b.Name) == 15); }
    // 1.6.2: cards, TLV 0x10 of the phone 18.12 (Kyivstar USIM in slot 1 = GW primary, lifecell SIM in slot 2 = GW secondary)
    { static const unsigned char cs[] = { 2, 4, 0, 0, 0, 0, 0, 0x10, 65, 0,
        0x00, 0x00, 0xff, 0xff, 0x00, 0x01, 0xff, 0xff, 0x02, 0x01, 0x00, 0x00, 0x00, 0x00, 0x01, 0x02,
        0x07, 0x02, 0x0b, 0x00, 0x00, 0x10, 0xa0, 0x00, 0x00, 0x00, 0x87, 0x10, 0x02, 0xff, 0xff, 0xf0,
        0x01, 0x89, 0x00, 0x00, 0x01, 0xff, 0x00, 0x03, 0x03, 0x0a, 0x01, 0x03, 0x0a, 0x01, 0x00, 0x00,
        0x00, 0x00, 0x01, 0x01, 0x07, 0x02, 0x0b, 0x00, 0x00, 0x00, 0x00, 0x03, 0x03, 0x0a, 0x01, 0x01, 0x0a };
      unsigned char mm[128], v[sizeof cs]; int a1, a2; unsigned nn;
      nn = Msg(mm, cs, sizeof cs); assert(SimCards(mm, nn, &a1, &a2) == 0 && a1 && a2);
      memcpy(v, cs, sizeof cs); v[10 + 4] = 0xff; v[10 + 5] = 0xff; nn = Msg(mm, v, sizeof v); assert(SimCards(mm, nn, &a1, &a2) == 0 && a1 && !a2);   // no secondary session
      memcpy(v, cs, sizeof cs); v[10 + 45] = 2; nn = Msg(mm, v, sizeof v); assert(SimCards(mm, nn, &a1, &a2) == 0 && a1 && !a2);                      // card 2 "error"
      memcpy(v, cs, sizeof cs); v[10 + 9] = 0; v[10 + 0] = 0x00; v[10 + 1] = 0x01; nn = Msg(mm, v, sizeof v); assert(SimCards(mm, nn, &a1, &a2) == 0 && a1 && a2);  // slot 1 empty, the other card primary
      nn = Msg(mm, cs, sizeof cs - 5); assert(SimCards(mm, nn, &a1, &a2) == -1);
      // 1.6.5: a session to open only when there is none at all
      nn = Msg(mm, cs, sizeof cs); assert(SimSessionSlot(mm, nn) == 0);
      memcpy(v, cs, sizeof cs); memset(v + 10, 0xff, 8); nn = Msg(mm, v, sizeof v); assert(SimSessionSlot(mm, nn) == 1);          // both cards, no session: slot 1
      v[10 + 9] = 0; nn = Msg(mm, v, sizeof v); assert(SimSessionSlot(mm, nn) == 2);                                                 // slot 1 empty: slot 2
      v[10 + 45] = 2; nn = Msg(mm, v, sizeof v); assert(SimSessionSlot(mm, nn) == 0);                                                // slot 2 "error" too: none
      memcpy(v, cs, sizeof cs); memset(v + 10, 0xff, 8); v[10 + 0] = 0x00; v[10 + 1] = 0x01; nn = Msg(mm, v, sizeof v); assert(SimSessionSlot(mm, nn) == 0);   // a session: the modem chose
      memcpy(v, cs, sizeof cs); memset(v + 10, 0xff, 8); v[10 + 15] = 5; v[10 + 51] = 5; nn = Msg(mm, v, sizeof v); assert(SimSessionSlot(mm, nn) == 0);       // no SIM/USIM app
      nn = Msg(mm, cs, sizeof cs - 5); assert(SimSessionSlot(mm, nn) == -1);
      // 1.6.9: move Windows to slot 2 only when card 1 is not usable and card 2 has a SIM/USIM app
      nn = Msg(mm, cs, sizeof cs); assert(SimSlotMove(mm, nn) == 0);                                                                 // both cards
      memcpy(v, cs, sizeof cs); v[10 + 9] = 2; nn = Msg(mm, v, sizeof v); assert(SimSlotMove(mm, nn) == 1);                         // card 1 "error" (no ATR)
      v[10 + 9] = 0; nn = Msg(mm, v, sizeof v); assert(SimSlotMove(mm, nn) == 1);                                                     // card 1 absent
      v[10 + 45] = 2; nn = Msg(mm, v, sizeof v); assert(SimSlotMove(mm, nn) == 0);                                                    // card 2 "error" too
      memcpy(v, cs, sizeof cs); v[10 + 9] = 2; v[10 + 51] = 5; nn = Msg(mm, v, sizeof v); assert(SimSlotMove(mm, nn) == 0);         // card 2 without SIM/USIM
      memcpy(v, cs, sizeof cs); v[8] = 45; v[10 + 8] = 1; v[10 + 9] = 2; nn = Msg(mm, v, 10 + 45); assert(SimSlotMove(mm, nn) == 0);            // one card only
      nn = Msg(mm, cs, sizeof cs - 5); assert(SimSlotMove(mm, nn) == -1);
      { static const unsigned char err[] = { 2, 4, 0, 1, 0, 0x1a, 0 }; nn = Msg(mm, err, sizeof err); assert(SimCards(mm, nn, &a1, &a2) == -1); } }
    printf("net ok\n");
}

static void TestLines(void)
{
    CALLS a = { 2, { { 1, CS_CONVERSATION, 1, "+380000000001", 1 }, { 3, CS_WAITING, 2, "", 1 } } }, b;
    char o[MAX_LINE + 2], num[MAX_NUMBER + 1]; unsigned id; int n;
    n = FormatCalls(&a, o);
    assert(!strcmp(o, "S 2 1,3,1,+380000000001 3,7,2,-\n") && n == (int)strlen(o) && n <= MAX_LINE);
    o[n - 1] = 0;
    assert(ParseCallsLine(o, &b) == 0 && PlSame(&a, &b));
    assert(ParseCallsLine("S 0", &b) == 0 && b.Count == 0);
    assert(ParseCallsLine("S 1 1,3,1,12a", &b) == -1 && b.Count == 0);
    assert(ParseCallsLine("S 1 1,3,1,-x", &b) == -1);
    assert(ParseCallsLine("S 5", &b) == -1);
    assert(ParseCallsLine("S 1 1,300,1,-", &b) == -1);
    assert(ParseCallsLine("S 2 1,3,1,-", &b) == -1);
    assert(ParseCallsLine("X", &b) == -1);
    { CALLS full; int i; memset(&full, 0, sizeof full); full.Count = MAX_CALLS; for (i = 0; i < MAX_CALLS; i++) { full.Call[i].Id = 255; full.Call[i].State = 10; full.Call[i].Dir = 2; memset(full.Call[i].Number, '9', MAX_NUMBER); full.Call[i].Number[MAX_NUMBER] = 0; }
      n = FormatCalls(&full, o); assert(n <= MAX_LINE); o[n - 1] = 0; assert(ParseCallsLine(o, &b) == 0 && PlSame(&full, &b)); }
    n = FormatResult('D', 0x1001a, o); assert(!strcmp(o, "R D 1001a\n"));
    n = FormatResult('H', 0, o); assert(!strcmp(o, "R H 0\n"));
    assert(ParseCommand("D +380000000001", num, &id) == 'D' && !strcmp(num, "+380000000001"));
    assert(ParseCommand("D *100#", num, &id) == 'D');
    assert(ParseCommand("D ", num, &id) == 0);
    assert(ParseCommand("D 12 3", num, &id) == 0);
    assert(ParseCommand("D 1+2", num, &id) == 0);
    assert(ParseCommand("D 12345678901234567890123456789012345678901", num, &id) == 0);   // 41 characters
    assert(ParseCommand("A 1", num, &id) == 'A' && id == 1);
    assert(ParseCommand("H 0", num, &id) == 'H' && id == 0);
    assert(ParseCommand("H 256", num, &id) == 0);
    assert(ParseCommand("H x", num, &id) == 0);
    // 1.5: dual SIM: ",2" after the number of a call of SIM 2; "D <number> 2"; ids 256 + call id for SIM 2
    { CALLS d = { 2, { { 1, CS_HOLD, 1, "+380000000001", 1 }, { 1, CS_INCOMING, 2, "", 2 } } };
      n = FormatCalls(&d, o); assert(!strcmp(o, "S 2 1,6,1,+380000000001 1,2,2,-,2\n"));
      o[n - 1] = 0; assert(ParseCallsLine(o, &b) == 0 && PlSame(&d, &b) && b.Call[0].Sim == 1 && b.Call[1].Sim == 2);
      assert(VoiceWanted(&d) == 1); d.Call[0].Sim = 2; assert(VoiceWanted(&d) == 2); d.Call[0].State = CS_INCOMING; assert(VoiceWanted(&d) == 0);
      d.Call[0].Sim = 1; assert(!PlSame(&d, &b)); }
    assert(ParseCallsLine("S 1 1,3,1,123,2", &b) == 0 && b.Call[0].Sim == 2 && !strcmp(b.Call[0].Number, "123"));
    assert(ParseCallsLine("S 1 1,3,1,123,1", &b) == 0 && b.Call[0].Sim == 1);
    assert(ParseCallsLine("S 1 1,3,1,123,3", &b) == -1 && ParseCallsLine("S 1 1,3,1,123,", &b) == -1 && ParseCallsLine("S 1 1,3,1,123,22", &b) == -1);
    assert(ParseCommand("D +380000000001 2", num, &id) == 'D' && !strcmp(num, "+380000000001") && id == 1);
    assert(ParseCommand("D 123 1", num, &id) == 'D' && !strcmp(num, "123") && id == 0);
    assert(ParseCommand("D 123", num, &id) == 'D' && id == 0);
    assert(ParseCommand("D 123 2 ", num, &id) == 0 && ParseCommand("D 123  2", num, &id) == 0 && ParseCommand("D 123 0", num, &id) == 0);
    assert(ParseCommand("W *111# 2", num, &id) == 'W' && !strcmp(num, "*111#") && id == 1);
    assert(ParseCommand("A 257", num, &id) == 'A' && id == 257 && ParseCommand("H 300", num, &id) == 'H' && id == 300);
    assert(ParseCommand("H 512", num, &id) == 0 && ParseCommand("A 256", num, &id) == 0);
    assert(ParseCommand("T 257 #", num, &id) == 'T' && id == 257);
    assert(ParseCommand("V 257", num, &id) == 0 && ParseCommand("X 1", num, &id) == 0);
    // 1.5.1: the call button: numbers are calls even with a menu open, short replies and codes are USSD
    { int c;
      assert(DialKind("5433", 1, &c) == 'D' && c == 1 && DialKind("466", 1, &c) == 'D' && c == 1 && DialKind("1", 1, &c) == 'W' && !c && DialKind("00", 1, &c) == 'W' && !c);
      assert(DialKind("5433", 0, &c) == 'D' && !c && DialKind("466", 0, &c) == 'D' && !c && DialKind("+38", 1, &c) == 'D' && c);
      assert(DialKind("*111#", 0, &c) == 'W' && !c && DialKind("*111#", 1, &c) == 'W' && c == 1 && DialKind("#", 0, &c) == 'D');
      assert(DialKind("+380000000001", 1, &c) == 'D' && c == 1); }
    // 1.1: loud speaker and volume
    assert(ParseCommand("P 1", num, &id) == 'P' && id == 1 && ParseCommand("P 0", num, &id) == 'P' && id == 0);
    assert(ParseCommand("P 2", num, &id) == 0 && ParseCommand("P 10", num, &id) == 0 && ParseCommand("P ", num, &id) == 0);
    assert(ParseCommand("V 0", num, &id) == 'V' && id == 0 && ParseCommand("V 10", num, &id) == 'V' && id == 10);
    assert(ParseCommand("V 11", num, &id) == 0 && ParseCommand("V -1", num, &id) == 0 && ParseCommand("V ", num, &id) == 0 && ParseCommand("V 5x", num, &id) == 0);
    assert(ParseCommand("H 1 ", num, &id) == 0);
    assert(ParseCommand("Q 1", num, &id) == 0);
    assert(ParseCommand("T 1 5", num, &id) == 'T' && id == 1 && !strcmp(num, "5"));
    assert(ParseCommand("T 2 #", num, &id) == 'T' && id == 2 && num[0] == '#');
    assert(ParseCommand("T 1 A", num, &id) == 0 && ParseCommand("T 1 55", num, &id) == 0 && ParseCommand("T 1", num, &id) == 0 && ParseCommand("T 600 1", num, &id) == 0 && ParseCommand("T 256 1", num, &id) == 0);
    assert(ParseCommand("U 1", num, &id) == 'U' && id == 1 && ParseCommand("U 0", num, &id) == 'U' && id == 0);
    assert(ParseCommand("U 2", num, &id) == 0 && ParseCommand("U 1 ", num, &id) == 0 && ParseCommand("U ", num, &id) == 0);
    { char s[] = "dial +380000000001 id 12 *100#"; MaskDigits(s, (int)strlen(s)); assert(!strcmp(s, "dial xxxxxxxxxxxxx id 12 *100#")); }
    assert(ValidNumber("0") && ValidNumber("+1") && !ValidNumber("") && !ValidNumber("+") && !ValidNumber("1+"));
}

static void TestLayout(int w, int h)
{
    LAYOUT l; int s, i, j, dual;
    for (dual = 1; dual >= 0; dual--) {                 // 1.5: with two SIMs, then one (the asserts below see the one)
    memset(&l, 0, sizeof l); l.Dual = dual;
    Layout(&l, w, h);
    for (s = SCR_DIAL; s <= SCR_SMS_NEW; s++) {
        const int* b = ScreenButtons(s, dual);
        for (i = 0; b[i] >= 0; i++) {
            const CIRCLE* c = &l.Btn[b[i]];
            if (!c->R) continue;                         // 1.6.3: a send button without its card
            assert(c->R >= l.Min * 3 / 100 && c->X - c->R >= 0 && c->X + c->R <= w && c->Y - c->R >= l.Banner.B && c->Y + c->R <= h);
            assert(HitButton(&l, s, c->X, c->Y) == b[i]);
            for (j = i + 1; b[j] >= 0; j++) {
                const CIRCLE* d = &l.Btn[b[j]]; long dx = c->X - d->X, dy = c->Y - d->Y, rr = c->R + d->R;
                assert(dx * dx + dy * dy > rr * rr);
            }
        }
    }
    for (i = 0; i < 2; i++) assert(l.CallName[i].T >= l.Btn[B_CALL].Y + l.Btn[B_CALL].R && l.CallName[i].B <= h && l.CallName[i].L >= 0 && l.CallName[i].Rt <= w);
    assert(!dual || l.CallName[0].Rt <= l.CallName[1].L);
    // 1.6: SMS screens: the title right of "back", boxes in order, the send button under the counter
    assert(l.SmsTitle.L > l.Btn[B_SMS_BACK].X + l.Btn[B_SMS_BACK].R && l.SmsList.T > l.Btn[B_SMS_BACK].Y + l.Btn[B_SMS_BACK].R && l.SmsList.B <= h);
    assert(l.SmsTo.B < l.SmsText.T && l.SmsText.B < l.SmsInfo.T && l.SmsInfo.B < l.Btn[B_SMS_SEND].Y - l.Btn[B_SMS_SEND].R && l.SendName[0].Rt <= l.SendName[1].L && l.SendName[1].B <= h && l.SmsText.B - l.SmsText.T > h / 6);
    assert(l.Nets.T >= l.Banner.B && l.Nets.B <= l.Number.T && l.Nets.Rt < l.Btn[B_CLOSE].X - l.Btn[B_CLOSE].R);
    assert(HitButton(&l, SCR_DIAL, l.Btn[B_CALL2].X, l.Btn[B_CALL2].Y) == (dual ? B_CALL2 : B_CALL));
    }
    for (i = 0; i < 12; i++) assert(l.Btn[i].Y - l.Btn[i].R >= l.Number.B && l.Btn[i].Y + l.Btn[i].R < l.Btn[B_CALL].Y - l.Btn[B_CALL].R);
    assert(l.Btn[B_BACK].X - l.Btn[B_BACK].R >= l.Number.Rt);
    assert(l.Status.T >= l.Name.B && l.Btn[B_HANGUP].Y - l.Btn[B_HANGUP].R > l.Status.B);
    assert(l.Hint.T > l.Btn[B_ANSWER].Y + l.Btn[B_ANSWER].R);
    for (i = 0; i < 12; i++) assert(l.Btn[B_TONE0 + i].Y - l.Btn[B_TONE0 + i].R >= l.Status.B && l.Btn[B_TONE0 + i].Y + l.Btn[B_TONE0 + i].R < l.Btn[B_PAD].Y - l.Btn[B_PAD].R);
    assert(l.Labels.T > l.Btn[B_MUTE].Y + l.Btn[B_MUTE].R && l.Labels.B < l.Btn[B_HANGUP].Y - l.Btn[B_HANGUP].R);
    assert(l.Btn[B_ANSWER].Y + l.Btn[B_ANSWER].R < l.Hint.T && l.Status.B < l.Btn[B_ANSWER].Y - l.Btn[B_ANSWER].R);
    assert(HitButton(&l, SCR_DIAL, 0, h - 1) == -1);
    // 1.1: volume of a call between the status and the toolbar, only with the keypad closed; the bar between - and +
    for (i = B_VOLDN; i <= B_VOLUP; i++) assert(l.Btn[i].Y - l.Btn[i].R > l.Status.B && l.Btn[i].Y + l.Btn[i].R < l.Btn[B_PAD].Y - l.Btn[B_PAD].R);
    assert(l.Volume.L > l.Btn[B_VOLDN].X + l.Btn[B_VOLDN].R && l.Volume.Rt < l.Btn[B_VOLUP].X - l.Btn[B_VOLUP].R && l.Volume.Rt - l.Volume.L >= 10 * 3 && l.Volume.B > l.Volume.T);
    assert(l.Volume.B + (l.Volume.B - l.Volume.T) * 4 < l.Btn[B_PAD].Y - l.Btn[B_PAD].R);
    assert(HitButton(&l, SCR_CALL, l.Btn[B_VOLUP].X, l.Btn[B_VOLUP].Y) == B_VOLUP && HitButton(&l, SCR_CALL_PAD, l.Btn[B_VOLUP].X, l.Btn[B_VOLUP].Y) != B_VOLUP);
    // 1.6.3: the keypad hint between the keys and the call button; send buttons only of the cards, one in the middle
    assert(l.DialHint.T >= l.Btn[11].Y + l.Btn[11].R && l.DialHint.B <= l.Btn[B_CALL].Y - l.Btn[B_CALL].R && l.DialHint.B - l.DialHint.T >= h / 40);
    for (dual = 1; dual <= 3; dual++) {
        LAYOUT m; memset(&m, 0, sizeof m); m.SendHide = dual; Layout(&m, w, h);
        assert(!(dual & 1) == !!m.Btn[B_SMS_SEND].R && !(dual & 2) == !!m.Btn[B_SMS_SEND2].R);
        assert(HitButton(&m, SCR_SMS_NEW, l.Btn[B_SMS_SEND].X, l.Btn[B_SMS_SEND].Y) == -1 && HitButton(&m, SCR_SMS_NEW, l.Btn[B_SMS_SEND2].X, l.Btn[B_SMS_SEND2].Y) == -1);
        if (dual == 1) assert(m.Btn[B_SMS_SEND2].X == w / 2 && HitButton(&m, SCR_SMS_NEW, w / 2, m.Btn[B_SMS_SEND2].Y) == B_SMS_SEND2);
        if (dual == 2) assert(m.Btn[B_SMS_SEND].X == w / 2 && HitButton(&m, SCR_SMS_NEW, w / 2, m.Btn[B_SMS_SEND].Y) == B_SMS_SEND);
    }
    printf("layout %dx%d: key r %d, call r %d\n", w, h, l.Btn[0].R, l.Btn[B_CALL].R);
}

// 1.2: USSD and the headset bridge
static unsigned Ind(unsigned char* m, const unsigned char* tlvs, unsigned tl) { unsigned n = Msg(m, tlvs, tl); m[8] = 4; m[11] = 0x3E; return n; }
static void TestUssd(void)
{
    unsigned char m[600], t[64]; unsigned short u[MAX_USSD + 4]; char o[MAX_PIPE + 4], num[MAX_NUMBER + 1]; unsigned id, n; int w, k;
    assert(IsUssdCode("*111#") && IsUssdCode("#100#") && IsUssdCode("*100*1#") && IsUssdCode("*#"));
    assert(!IsUssdCode("111#") && !IsUssdCode("*111") && !IsUssdCode("0501234567") && !IsUssdCode("#") && !IsUssdCode("*1a1#") && !IsUssdCode("+*1#"));
    n = UssdRequest("*111#", t); { unsigned char e[] = { 1, 7, 0, 1, 5, '*', '1', '1', '1', '#' }; assert(n == sizeof e && !memcmp(t, e, n)); }
    assert(ParseCommand("W *111#", num, &id) == 'W' && !strcmp(num, "*111#") && ParseCommand("W 1", num, &id) == 'W');
    assert(ParseCommand("W ", num, &id) == 0 && ParseCommand("W *1a#", num, &id) == 0);
    assert(ParseCommand("X 0", num, &id) == 'X' && ParseCommand("X 1", num, &id) == 0 && ParseCommand("X ", num, &id) == 0);
    assert(ParseCommand("B 0", num, &id) == 'B' && id == 0 && ParseCommand("B 2", num, &id) == 'B' && id == 2);
    assert(ParseCommand("L 0", num, &id) == 'L' && id == 0 && ParseCommand("L 2", num, &id) == 'L' && id == 2 && ParseCommand("L 3", num, &id) == 0 && ParseCommand("L 1 ", num, &id) == 0 && ParseCommand("L", num, &id) == 0);     // 1.3
    assert(ParseCommand("B 3", num, &id) == 0 && ParseCommand("B 1 ", num, &id) == 0 && ParseCommand("B ", num, &id) == 0);
    // response: result OK, ASCII USS data
    { unsigned char b[] = { 2, 4, 0, 0, 0, 0, 0, 0x12, 7, 0, 1, 5, 'B', 'a', 'l', '\r', '1' }; n = Msg(m, b, sizeof b);
      k = UssdText(m, n, 0, u, MAX_USSD); assert(k == 5 && u[0] == 'B' && u[3] == ' ' && u[4] == '1'); }
    // UCS-2 big-endian "Ба" and the UTF-16 TLV preferred over it
    { unsigned char b[] = { 2, 4, 0, 0, 0, 0, 0, 0x12, 6, 0, 3, 4, 0x04, 0x11, 0x04, 0x30 }; n = Msg(m, b, sizeof b);
      k = UssdText(m, n, 0, u, MAX_USSD); assert(k == 2 && u[0] == 0x411 && u[1] == 0x430); }
    { unsigned char b[] = { 2, 4, 0, 0, 0, 0, 0, 0x12, 4, 0, 1, 2, 'x', 'y', 0x15, 5, 0, 2, 0x11, 0x04, 0x0a, 0 }; n = Msg(m, b, sizeof b);
      k = UssdText(m, n, 0, u, MAX_USSD); assert(k == 2 && u[0] == 0x411 && u[1] == '\n'); }
    // malformed: odd UCS-2, wrong count, unknown scheme, nothing
    { unsigned char b[] = { 2, 4, 0, 0, 0, 0, 0, 0x12, 5, 0, 3, 3, 0x04, 0x11, 0x04 }; n = Msg(m, b, sizeof b); assert(UssdText(m, n, 0, u, MAX_USSD) == 0); }
    { unsigned char b[] = { 2, 4, 0, 0, 0, 0, 0, 0x12, 4, 0, 1, 5, 'a', 'b' }; n = Msg(m, b, sizeof b); assert(UssdText(m, n, 0, u, MAX_USSD) == 0); }
    { unsigned char b[] = { 2, 4, 0, 0, 0, 0, 0, 0x12, 4, 0, 7, 2, 'a', 'b' }; n = Msg(m, b, sizeof b); assert(UssdText(m, n, 0, u, MAX_USSD) == 0); }
    { unsigned char b[] = { 2, 4, 0, 0, 0, 0, 0, 0x15, 4, 0, 2, 0x11, 0x04, 0 }; n = Msg(m, b, sizeof b); assert(UssdText(m, n, 0, u, MAX_USSD) == 0); }
    { unsigned char b[] = { 2, 4, 0, 0, 0, 0, 0 }; n = Msg(m, b, sizeof b); assert(UssdText(m, n, 0, u, MAX_USSD) == 0); }
    // indication: user action 2 = waits for a reply; its data TLVs are 0x10 and 0x11
    { unsigned char b[] = { 1, 1, 0, 2, 0x10, 4, 0, 1, 2, '1', '2' }; n = Ind(m, b, sizeof b); assert(UssdWaits(m, n) && UssdText(m, n, 1, u, MAX_USSD) == 2 && u[1] == '2'); }
    { unsigned char b[] = { 1, 1, 0, 1, 0x11, 3, 0, 1, 0x41, 0 }; n = Ind(m, b, sizeof b); assert(!UssdWaits(m, n) && UssdText(m, n, 1, u, MAX_USSD) == 1 && u[0] == 'A'); }
    // the longest text: cut to MAX_USSD, the line fits the window buffer and comes back the same
    { unsigned char b[3 + 1 + 2 * 255]; unsigned short v[MAX_USSD + 4]; int i; b[0] = 0x15; b[1] = (unsigned char)((1 + 2 * 255) & 255); b[2] = (unsigned char)((1 + 2 * 255) >> 8); b[3] = 255;
      for (i = 0; i < 255; i++) { b[4 + 2 * i] = (unsigned char)(0x10 + i); b[5 + 2 * i] = 0x04; }
      n = Msg(m, b, sizeof b); k = UssdText(m, n, 0, u, MAX_USSD); assert(k == MAX_USSD);
      w = FormatUssd(1, u, k, o); assert(w <= MAX_PIPE + 1 && o[w - 1] == '\n'); o[w - 1] = 0;
      assert(ParseUssdLine(o, &i, v, MAX_USSD) == MAX_USSD && i == 1 && !memcmp(u, v, sizeof u[0] * MAX_USSD)); }
    w = FormatUssd(0, u, 0, o); assert(!strcmp(o, "Y 0 \n"));
    assert(ParseUssdLine("Y 0 0411", &w, u, 4) == 1 && u[0] == 0x411 && !w);
    assert(ParseUssdLine("Y 2 0411", &w, u, 4) == -1 && ParseUssdLine("Y 0 041", &w, u, 4) == -1 && ParseUssdLine("Y 0 04G1", &w, u, 4) == -1 && ParseUssdLine("Y 0 00410042", &w, u, 1) == -1);
    { char s[] = "ussd *111#: 12 units"; MaskDigits(s, (int)strlen(s)); assert(!strcmp(s, "ussd *111#: 12 units")); }
    // 1.2.2: the menu came as the indication while ORIG_USSD waits (no response until the session ends): stop waiting
    { unsigned char b[] = { 1, 1, 0, 2, 0x10, 4, 0, 1, 2, '1', '2' }; n = Ind(m, b, sizeof b);
      assert(UssdIndStops(0x3A, m, n) && UssdIndStops(0x3B, m, n) && !UssdIndStops(0x2F, m, n) && !UssdIndStops(0x20, m, n) && !UssdIndStops(0x3A, m, 14)); }
    { unsigned char b[] = { 2, 4, 0, 0, 0, 0, 0 }; n = Msg(m, b, sizeof b); assert(!UssdIndStops(0x3A, m, n)); m[8] = 4; assert(!UssdIndStops(0x3A, m, n)); }      // a response; an other indication (0x2F)
    assert(ErrorWords(0x1000D) && ErrorWords(0x1000D)[0] == L'Н' && ErrorWords(0xFFFF) && ErrorWords(0x1000E) && !ErrorWords(0) && !ErrorWords(0x1005C) && !ErrorWords(0xD));     // 1.3.2
    puts("ussd OK");
}
static void TestBridge(void)
{
    static RING r; unsigned f[8], g[RING_FRAMES], i;
    assert(BridgeMode(1, 0, 1, 1) == 2 && BridgeMode(1, 0, 1, 0) == 1);
    assert(!BridgeMode(0, 0, 1, 1) && !BridgeMode(1, 1, 1, 1) && !BridgeMode(1, 0, 0, 1) && !BridgeMode(1, 0, 0, 0));
    for (i = 0; i < 8; i++) f[i] = i + 1;
    RingPut(&r, f, 8); RingPut(&r, NULL, 2); assert(RingCount(&r) == 10);
    assert(RingTake(&r, g, 4) == 4 && g[0] == 1 && g[3] == 4 && RingTake(&r, g, 100) == 6 && g[3] == 8 && g[4] == 0 && g[5] == 0 && !RingCount(&r));
    for (i = 0; i < RING_FRAMES + 5; i++) { unsigned v = i; RingPut(&r, &v, 1); }
    assert(RingCount(&r) == RING_FRAMES && r.Dropped == 5 && RingTake(&r, g, RING_FRAMES) == RING_FRAMES && g[0] == 5 && g[RING_FRAMES - 1] == RING_FRAMES + 4);
    for (i = 0; i < 100; i++) RingPut(&r, &i, 1);
    RingKeep(&r, 30); assert(RingCount(&r) == 30 && r.Dropped == 75 && RingTake(&r, g, 1) == 1 && g[0] == 70); RingKeep(&r, 50); assert(RingCount(&r) == 29 && r.Dropped == 75);
    RingTake(&r, g, 100);
    r.Get = r.Put = 0xFFFFFFF0u; for (i = 0; i < 40; i++) RingPut(&r, &i, 1);       // the counters wrap
    assert(RingCount(&r) == 40 && RingTake(&r, g, 40) == 40 && g[0] == 0 && g[39] == 39);
    { short a[8] = { 0, 5, -7, 3, 32767, -32768, 1, -1 }; assert(PcmPeak(a, 0) == 0 && PcmPeak(a, 2) == 7 && PcmPeak(a, 4) == 32768 && PcmPeak(a + 6, 1) == 1); }      // 1.2.1
    puts("bridge OK");
}

static void TestProx(void)                              // 1.7
{
    PROX p = { 0, 0 }; CALLS c; int i;
    memset(&c, 0, sizeof c);
    assert(!ProxWanted(&c, 0, 0));
    c.Count = 1; c.Call[0].State = CS_INCOMING; assert(!ProxWanted(&c, 0, 0));           // ringing: the screen stays
    c.Call[0].State = CS_CONVERSATION; assert(ProxWanted(&c, 0, 0) && !ProxWanted(&c, 1, 0) && !ProxWanted(&c, 0, 1) && !ProxWanted(&c, 0, 3) && ProxWanted(&c, 0, 2));
    c.Call[0].State = CS_ALERTING; c.Call[0].Sim = 2; assert(ProxWanted(&c, 0, 0));
    for (i = 0; i < 5; i++) assert(!ProxStep(&p, -1));
    assert(ProxStep(&p, 1) && ProxStep(&p, -1) && ProxStep(&p, 1) && ProxStep(&p, -1) && !ProxStep(&p, -1));    // one miss does not flicker
    assert(ProxStep(&p, 1) && !ProxStep(&p, 0) && !ProxStep(&p, -1) && ProxStep(&p, 1));
    { unsigned char a[3] = { 2, 53, 53 }, b[3] = { 3, 0, 0 }, d[3] = { 0, 50, 50 }, e[3] = { 2, 101, 5 }, f[3] = { 1, 0, 7 };     // 1.7.1
      assert(DimValid(a) && !DimValid(b) && !DimValid(d) && !DimValid(e) && DimValid(f)); }
    { int v; for (v = 0; v <= 100; v++) { unsigned char o[3] = { 1, 0, 0 }, a[3], b[3]; o[1] = (unsigned char)v; o[2] = (unsigned char)(100 - v); DimBack(o, a, b);   // 1.7.4
        assert(DimValid(a) && DimValid(b) && a[0] == 3 && b[0] == 3 && a[1] >= 2 && b[1] >= 2 && a[1] != b[1] && a[2] >= 2 && b[2] >= 2 && a[2] != b[2] && (v < 2 ? a[1] == 2 : a[1] == v)); } }
    puts("prox OK");
}

static void TestTouch(void)
{
    TOUCHES t; int i;
    memset(&t, 0, sizeof t);
    // fast typing with two fingers: 5 down, 8 down before 5 is lifted, then both up -> 5 and 8 typed at touch down, nothing on lift
    assert(TouchDown(&t, 1, 4, 1) == 4 && TouchIsDown(&t, 4));
    assert(TouchDown(&t, 2, 7, 0) == 7 && TouchIsDown(&t, 7));
    assert(TouchUp(&t, 1, 4) == -1 && !TouchIsDown(&t, 4) && TouchIsDown(&t, 7));
    assert(TouchUp(&t, 2, 7) == -1 && !TouchIsDown(&t, 7));
    // a digit counts even if the finger slides off before lifting
    assert(TouchDown(&t, 3, 1, 0) == 1 && TouchUp(&t, 3, 2) == -1);
    // call button: acts on lift over the same button only
    assert(TouchDown(&t, 4, B_CALL, 0) == -1 && TouchUp(&t, 4, B_CALL) == B_CALL);
    assert(TouchDown(&t, 5, B_CALL, 0) == -1 && TouchUp(&t, 5, -1) == -1);
    assert(TouchDown(&t, 5, B_HANGUP, 0) == -1 && TouchUp(&t, 5, B_MUTE) == -1);
    // "0" with an empty number waits (long press gives +): typed on lift, or nothing after the long press acted
    assert(TouchDown(&t, 6, B_KEY0 + 10, 1) == -1 && TouchUp(&t, 6, B_KEY0 + 10) == B_KEY0 + 10);
    assert(TouchDown(&t, 6, B_KEY0 + 10, 1) == -1); TouchHeld(&t, B_KEY0 + 10); assert(TouchUp(&t, 6, B_KEY0 + 10) == -1);
    assert(TouchDown(&t, 6, B_KEY0 + 10, 0) == B_KEY0 + 10 && TouchUp(&t, 6, B_KEY0 + 10) == -1);   // not empty: 0 at once
    // backspace: tap on lift, long press cancels the lift
    assert(TouchDown(&t, 7, B_BACK, 0) == -1 && TouchUp(&t, 7, B_BACK) == B_BACK);
    assert(TouchDown(&t, 7, B_BACK, 0) == -1 && TouchCount(&t, B_BACK) == 1); TouchHeld(&t, B_BACK); assert(TouchUp(&t, 7, B_BACK) == -1);
    // volume keys of a call act at once (fast taps), nothing on lift
    assert(TouchDown(&t, 11, B_VOLUP, 0) == B_VOLUP && TouchUp(&t, 11, B_VOLUP) == -1 && TouchDown(&t, 12, B_VOLDN, 1) == B_VOLDN && TouchUp(&t, 12, -1) == -1);
    assert(TouchDown(&t, 13, B_SPEAKER, 0) == -1 && TouchUp(&t, 13, B_SPEAKER) == B_SPEAKER);
    // tones in a call act at once
    assert(TouchDown(&t, 8, B_TONE0 + 3, 0) == B_TONE0 + 3 && TouchUp(&t, 8, B_TONE0 + 3) == -1);
    // cancelled touch: no action, released
    assert(TouchDown(&t, 9, B_ANSWER, 0) == -1); TouchCancel(&t, 9); assert(!TouchIsDown(&t, B_ANSWER) && TouchUp(&t, 9, B_ANSWER) == -1);
    // unknown lift, nothing pressed (-1) never shows as down
    assert(TouchUp(&t, 77, 3) == -1 && TouchDown(&t, 10, -1, 0) == -1 && !TouchIsDown(&t, -1) && TouchUp(&t, 10, -1) == -1);
    // 10 fingers max, the 11th is ignored, slots come back
    for (i = 0; i < MAX_TOUCH; i++) assert(TouchDown(&t, 100 + i, B_CALL, 0) == -1);
    assert(TouchDown(&t, 200, 4, 0) == -1 && TouchCount(&t, B_CALL) == MAX_TOUCH);
    assert(TouchUp(&t, 100, B_CALL) == B_CALL && TouchDown(&t, 200, 4, 0) == 4);
    TouchClear(&t); assert(TouchCount(&t, B_CALL) == 0 && TouchCount(&t, 4) == 0);
    // the same id down twice (lost lift): reuses its slot
    assert(TouchDown(&t, 5, B_CALL, 0) == -1 && TouchDown(&t, 5, B_REJECT, 0) == -1 && TouchCount(&t, B_CALL) == 0 && TouchUp(&t, 5, B_REJECT) == B_REJECT);
    puts("touch OK");
}

// 1.7.9: blocks of a 300 Hz square-like tone of a given peak, returns the peak that comes out of the last one
static unsigned AgcRun(AGC* a, int peak, int blocks, unsigned n)
{
    static short in[AGC_BLOCK * 2], out[AGC_BLOCK * 2]; unsigned m = 0; int b; unsigned i;
    for (b = 0; b < blocks; b++) {
        for (i = 0; i < n; i++) in[2 * i] = in[2 * i + 1] = (short)(i / 80 & 1 ? (peak > 32767 ? 32767 : peak) : -peak);
        AgcBlock(a, in, out, n); m = PcmPeak(out, n);
        assert(m <= 30000);                             // never over the limit, no wrap to the other sign
        for (i = 0; i < 2 * n; i++) assert(!in[i] || !out[i] || (in[i] < 0) == (out[i] < 0));
    }
    return m;
}
static void TestAgc(void)
{
    AGC a; unsigned m; int k;
    AgcReset(&a); AgcRun(&a, 40, 200, 480);
    m = AgcRun(&a, 400, 300, 480); assert(m > 6000 && m <= 6400);                  // speech at 5 cm: x16
    m = AgcRun(&a, 40, 100, 480); assert(m < 60);                                  // the pause: noise stays noise
    m = AgcRun(&a, 400, 1, 480); assert(m > 5500);                                 // the next word is loud at once
    m = AgcRun(&a, 32768, 1, 480); assert(m >= 29000);                             // straight into the microphone: held at the limit
    m = AgcRun(&a, 32768, 50, 480); assert(m >= 29000);
    m = AgcRun(&a, 3000, 800, 480); assert(m > 10000 && m < 12500);                // normal speech ends at the target
    AgcReset(&a); m = AgcRun(&a, 0, 500, 480); assert(m == 0);                     // silence stays silence
    AgcReset(&a); m = AgcRun(&a, 60, 3000, 480); assert(m < 70);                   // 30 s of plain noise is not raised
    AgcReset(&a); for (k = 0; k < 4000; k++) AgcRun(&a, k * 7919 % 32769, 1, 1 + (unsigned)k * 31 % 480);      // any level, any packet
    AgcBlock(&a, NULL, NULL, 0);
}

// 1.7.10: the early SIM session and the poll intervals
static void TestSess(void)
{
    assert(!SessDue(1, 0, 0, 0) && !SessDue(1, 39999, 0, 0) && SessDue(1, 40000, 0, 0) && SessDue(2, 200000, 0, 0));
    assert(!SessDue(0, 90000, 0, 0) && !SessDue(-1, 90000, 0, 0));                // a session exists, or no answer
    assert(!SessDue(1, 99999, 1, 40000) && SessDue(1, 100000, 1, 40000));          // 60 s apart
    assert(SessDue(1, 220000, 3, 160000) && !SessDue(1, 900000, 4, 220000));       // 4 tries
    assert(SessDue(1, 50000u, 1, 0xFFFFFFFFu - 20000u));                           // the tick counter wraps
    assert(NetGap(1000, -1, -1, 0) == 5000 && NetGap(60000, 0, 0, 0) == 5000 && NetGap(299999, 0, -1, 0) == 5000);
    assert(NetGap(60000, 1, 0, 0) == 30000 && NetGap(60000, 0, 1, 0) == 30000 && NetGap(300000, 0, 0, 0) == 30000);
    assert(NetGap(60000, 0, 0, 1) == 60000 && NetGap(900000, 1, 0, 2) == 60000);
}

int main(void)
{
    TestParse();
    TestLines(); TestNet(); TestSms();
    TestTouch();
    TestUssd();
    TestBridge(); TestProx();
    TestLayout(1080, 2400); TestLayout(2400, 1080); TestLayout(720, 1280); TestLayout(1080, 2160); TestLayout(540, 1200);
    TestAgc();
    TestSess();
    puts("ALL OK");
    return 0;
}
