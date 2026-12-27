// SPDX-License-Identifier: BSD-2-Clause
// m52phone window: where everything is, for any window size (portrait 1080x2400 on the M52, landscape too).
// Plain C, tested on the PC (test/test_logic.c): every button inside the window, none overlapping.

typedef struct { int X, Y, R; } CIRCLE;                 // round button: centre and radius
typedef struct { int L, T, Rt, B; } BOX;

enum { B_KEY0 = 0, B_KEY_LAST = 11, B_CALL, B_BACK, B_CLOSE, B_HANGUP, B_ANSWER, B_REJECT,
       B_PAD, B_MUTE, B_SPEAKER, B_TONE0, B_TONE_LAST = B_TONE0 + 11, B_VOLDN, B_VOLUP, B_CALL2,
       B_SMS, B_SMS_BACK, B_SMS_NEW, B_SMS_SEND, B_SMS_SEND2, B_COUNT };     // 1.6.1: send on SIM 1 / SIM 2     // B_TONE*: keypad during a call (DTMF); B_CALL2: SIM 2 (1.5); B_SMS*: SMS of SIM 2 (1.6)
#define SCR_CALL_PAD 3                                  // the call screen with its keypad open (window only, not in ScreenFor)
#define SCR_SMS 4                                       // 1.6: SMS of SIM 2, the list (window only)
#define SCR_SMS_NEW 5                                   // 1.6: a new SMS (window only)
static const char KeyChar[12] = { '1', '2', '3', '4', '5', '6', '7', '8', '9', '*', '0', '#' };

typedef struct {
    int W, H, Min;
    int Dual;                                           // 1.5: set by the caller before Layout: two SIMs, two call buttons
    CIRCLE Btn[B_COUNT];
    BOX Banner, Number, Status, Name, Hint, Labels, Volume;     // text areas; Volume: the bar between - and +
    BOX Nets, CallName[2];                              // 1.5: networks of the SIMs (keypad screen); operator under each call button
    BOX SmsTitle, SmsList, SmsTo, SmsText, SmsInfo;     // 1.6: SMS screens (list; new: number, text, counter or state)
    BOX SendName[2];                                    // 1.6.1: operator under each send button
    int SendHide;                                       // 1.6.3: set by the caller: bit 0 / bit 1 = no card in SIM 1 / SIM 2, its send button is not there (R 0)
    BOX DialHint;                                       // 1.6.3: errors and USSD state on the keypad screen, between the keys and the call button
} LAYOUT;

static int LMin(int a, int b) { return a < b ? a : b; }

static void Layout(LAYOUT* l, int w, int h)
{
    int i, top, bottom, cw, ch, r;
    l->W = w; l->H = h; l->Min = LMin(w, h);
    l->Banner = (BOX){ 0, 0, w, h * 6 / 100 };
    l->Btn[B_CLOSE] = (CIRCLE){ w - l->Min * 8 / 100, h * 6 / 100 + l->Min * 7 / 100, l->Min * 6 / 100 };
    // keypad screen: number, keys 4 x 3, green call button
    l->Number = (BOX){ w * 6 / 100, h * 12 / 100, w * 80 / 100, h * 22 / 100 };
    l->Btn[B_BACK] = (CIRCLE){ w * 89 / 100, h * 17 / 100, LMin(w * 7 / 100, h * 4 / 100) };
    top = h * 24 / 100; bottom = h * 79 / 100;
    cw = w / 3; ch = (bottom - top) / 4;
    r = LMin(cw, ch) * 42 / 100;
    for (i = 0; i < 12; i++) l->Btn[B_KEY0 + i] = (CIRCLE){ cw * (i % 3) + cw / 2, top + ch * (i / 3) + ch / 2, r };
    l->Btn[B_CALL] = (CIRCLE){ w / 2, h * 89 / 100, LMin(w * 10 / 100, h * 45 / 1000) };
    l->Btn[B_CALL2] = l->Btn[B_CALL];                   // 1.5: two SIMs: SIM 1 on the left, SIM 2 on the right
    if (l->Dual) { l->Btn[B_CALL].X = w * 30 / 100; l->Btn[B_CALL2].X = w * 70 / 100; }
    for (i = 0; i < 2; i++) { const CIRCLE* c = &l->Btn[i ? B_CALL2 : B_CALL]; l->CallName[i] = (BOX){ c->X - w * 19 / 100, c->Y + c->R, c->X + w * 19 / 100, LMin(h, c->Y + c->R + h * 3 / 100) }; }
    l->Nets = (BOX){ w * 4 / 100, h * 6 / 100, w * 84 / 100, h * 11 / 100 };
    // 1.6: SMS: the button on the keypad screen left of the call buttons; list and new message under a title row with "back"
    l->Btn[B_SMS] = (CIRCLE){ w * 9 / 100, h * 89 / 100, LMin(w * 65 / 1000, h * 3 / 100) };
    r = LMin(w * 6 / 100, h * 3 / 100);
    l->Btn[B_SMS_BACK] = (CIRCLE){ w * 3 / 100 + r, h * 6 / 100 + r + h / 200, r };
    l->SmsTitle = (BOX){ w * 5 / 100 + 2 * r, l->Btn[B_SMS_BACK].Y - r, w * 95 / 100, l->Btn[B_SMS_BACK].Y + r };
    l->SmsList = (BOX){ w * 3 / 100, l->SmsTitle.B + h / 100, w * 97 / 100, h };
    r = LMin(w * 9 / 100, h * 4 / 100);
    l->Btn[B_SMS_NEW] = (CIRCLE){ w * 95 / 100 - r, h * 97 / 100 - r, r };
    l->SmsTo = (BOX){ w * 5 / 100, l->SmsList.T, w * 95 / 100, l->SmsList.T + h * 6 / 100 };
    l->SmsText = (BOX){ w * 5 / 100, l->SmsTo.B + h / 100, w * 95 / 100, h * 44 / 100 };
    l->SmsInfo = (BOX){ w * 5 / 100, h * 45 / 100, w * 95 / 100, h * 49 / 100 };
    l->Btn[B_SMS_SEND] = (CIRCLE){ w * 30 / 100, h * 55 / 100, r };     // over the touch keyboard; 1.6.1: SIM 1 left, SIM 2 right
    l->Btn[B_SMS_SEND2] = (CIRCLE){ w * 70 / 100, h * 55 / 100, r };
    if ((l->SendHide & 3) == 1) l->Btn[B_SMS_SEND2].X = w / 2;     // 1.6.3: one card: its button in the middle
    if ((l->SendHide & 3) == 2) l->Btn[B_SMS_SEND].X = w / 2;
    for (i = 0; i < 2; i++) { const CIRCLE* c = &l->Btn[i ? B_SMS_SEND2 : B_SMS_SEND]; l->SendName[i] = (BOX){ c->X - w * 19 / 100, c->Y + c->R, c->X + w * 19 / 100, c->Y + c->R + h * 3 / 100 }; }
    if (l->SendHide & 1) l->Btn[B_SMS_SEND].R = 0;
    if (l->SendHide & 2) l->Btn[B_SMS_SEND2].R = 0;
    l->DialHint = (BOX){ w * 3 / 100, bottom, w * 97 / 100, l->Btn[B_CALL].Y - l->Btn[B_CALL].R };     // 1.6.3: was Hint, under the call button
    // call screen: name or number, state and time, red button
    l->Name = (BOX){ w * 5 / 100, h * 12 / 100, w * 95 / 100, h * 20 / 100 };
    l->Status = (BOX){ w * 5 / 100, h * 20 / 100, w * 95 / 100, h * 25 / 100 };
    l->Btn[B_HANGUP] = (CIRCLE){ w / 2, h * 89 / 100, LMin(w * 10 / 100, h * 45 / 1000) };
    r = LMin(w * 8 / 100, h * 35 / 1000);              // keypad, mute, speaker in a row above the red button
    l->Btn[B_PAD] = (CIRCLE){ w * 22 / 100, h * 76 / 100, r };
    l->Btn[B_MUTE] = (CIRCLE){ w / 2, h * 76 / 100, r };
    l->Btn[B_SPEAKER] = (CIRCLE){ w * 78 / 100, h * 76 / 100, r };
    l->Labels = (BOX){ 0, h * 76 / 100 + r + h / 200, w, h * 76 / 100 + r + h * 3 / 100 };
    r = LMin(w * 7 / 100, h * 3 / 100);                // volume of a call: - and + with the bar between (keypad closed)
    l->Btn[B_VOLDN] = (CIRCLE){ w * 14 / 100, h * 60 / 100, r };
    l->Btn[B_VOLUP] = (CIRCLE){ w * 86 / 100, h * 60 / 100, r };
    l->Volume = (BOX){ w * 14 / 100 + r * 2, h * 60 / 100 - r / 3, w * 86 / 100 - r * 2, h * 60 / 100 + r / 3 };
    top = h * 27 / 100; bottom = h * 69 / 100;          // keypad of a call
    ch = (bottom - top) / 4; r = LMin(cw, ch) * 40 / 100;
    for (i = 0; i < 12; i++) l->Btn[B_TONE0 + i] = (CIRCLE){ cw * (i % 3) + cw / 2, top + ch * (i / 3) + ch / 2, r };
    // incoming: answer on the left, reject on the right
    l->Btn[B_ANSWER] = (CIRCLE){ w * 27 / 100, h * 78 / 100, LMin(w * 11 / 100, h * 5 / 100) };
    l->Btn[B_REJECT] = (CIRCLE){ w * 73 / 100, h * 78 / 100, LMin(w * 11 / 100, h * 5 / 100) };
    l->Hint = (BOX){ 0, h * 85 / 100, w, h * 90 / 100 };
}

static int Inside(const CIRCLE* c, int x, int y) { long dx = x - c->X, dy = y - c->Y; return dx * dx + dy * dy <= (long)c->R * c->R; }

// Buttons of a screen (SCR_* of phone_logic.h), in a list ending with -1.
static const int* ScreenButtons(int screen, int dual)
{
    static const int dial[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, B_CALL, B_BACK, B_CLOSE, B_SMS, -1 };     // 1.6.2: SMS also with one SIM
    static const int dial2[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, B_CALL, B_BACK, B_CLOSE, B_CALL2, B_SMS, -1 };     // 1.5, 1.6: SMS
    static const int sms[] = { B_SMS_BACK, B_SMS_NEW, -1 }, smsNew[] = { B_SMS_BACK, B_SMS_SEND, B_SMS_SEND2, -1 };
    static const int in[] = { B_ANSWER, B_REJECT, -1 };
    static const int call[] = { B_HANGUP, B_PAD, B_MUTE, B_SPEAKER, B_VOLDN, B_VOLUP, -1 };
    static const int pad[] = { B_TONE0, B_TONE0 + 1, B_TONE0 + 2, B_TONE0 + 3, B_TONE0 + 4, B_TONE0 + 5, B_TONE0 + 6, B_TONE0 + 7, B_TONE0 + 8,
                               B_TONE0 + 9, B_TONE0 + 10, B_TONE0 + 11, B_HANGUP, B_PAD, B_MUTE, B_SPEAKER, -1 };
    return screen == SCR_INCOMING ? in : screen == SCR_CALL ? call : screen == SCR_CALL_PAD ? pad : screen == SCR_SMS ? sms : screen == SCR_SMS_NEW ? smsNew : dual ? dial2 : dial;
}

static int HitButton(const LAYOUT* l, int screen, int x, int y)
{
    const int* b = ScreenButtons(screen, l->Dual);
    for (; *b >= 0; b++) if (l->Btn[*b].R > 0 && Inside(&l->Btn[*b], x, y)) return *b;     // 1.6.3: R 0 = not there
    return -1;
}
