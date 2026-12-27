// SPDX-License-Identifier: BSD-2-Clause
// m52phone-ui 1.6: SMS of SIM 2 in the window (included by m52phone-ui.c before Paint). The service holds the messages of the
// modem and sends them as parts ("E", "Q", "J" lines, phone_sms.h); here the parts are joined, shown newest first, scrolled
// by the finger; a tap answers, holding a message deletes it (after a question); "+" writes a new one. The number and the
// text are typed in two EDIT controls (Windows brings the touch keyboard for them). A new message shows a notification at
// the icon of SIM 2.
// 1.6.1: send on SIM 1 or SIM 2 (two buttons); a history file %LOCALAPPDATA%\m52phone\sms-history.txt (lines "Q ...", ids from
// 500000) keeps the sent messages and those the modem did not store (it gave them only as an indication); it stays on the phone.
#define SMS_UI 200
#define T_SMSHOLD 5
static SMSPART gSmsP[SMS_UI];
static int gSmsPN, gSmsSending, gSmsScroll, gSmsMax;
static unsigned gSmsErr;
static DWORD gSmsLoadAt;                                // tick of the last "E": the parts after it are the old ones
static HWND gEdTo, gEdText;
static HBRUSH gEdBrush;
typedef struct { int Part[SMS_MAX_PARTS + 1]; int N, Total, Unread; char Time[13]; } SMSGROUP;
static SMSGROUP gGrp[SMS_UI];
static int gGrpN;
static int gCardTop[SMS_UI], gCardBot[SMS_UI], gCardN;  // cards as painted (window coordinates)
static struct { int Active, Moved, Held; unsigned Id; int Y0, Scroll0, Card; } gLt;     // the finger on the list
#define SMS_LOCAL 500000                                // ids of the history file
static unsigned gLocalNext = SMS_LOCAL;
static SMSPART gSentDraft[SMS_MAX_PARTS]; static int gSentDraftN;   // what "G" sent, kept when "R G 0" comes
static int SmsIsLocal(unsigned id) { return id >= SMS_LOCAL; }
static void SmsHistPath(WCHAR* p)
{
    DWORD k = GetEnvironmentVariableW(L"LOCALAPPDATA", p, 260);
    if (!k || k >= 260) { p[0] = 0; return; }
    lstrcpyW(p + k, L"\\m52phone"); CreateDirectoryW(p, NULL);
    lstrcpyW(p + lstrlenW(p), L"\\sms-history.txt");
}
static void SmsHistSave(void)
{
    static char l[SMS_LINE + 2]; WCHAR p[300]; HANDLE f; int i, n; DWORD w;
    SmsHistPath(p);
    if (!p[0] || (f = CreateFileW(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL)) == INVALID_HANDLE_VALUE) { BLog(L"sms history: write error"); return; }
    for (i = 0; i < gSmsPN; i++) if (SmsIsLocal(gSmsP[i].Id)) { n = FormatSmsLine(&gSmsP[i], l); WriteFile(f, l, (DWORD)n, &w, NULL); }
    CloseHandle(f);
}
static void SmsHistLoad(void)
{
    static char b[SMS_UI * (SMS_LINE + 2)], l[SMS_LINE + 2]; WCHAR p[300]; HANDLE f; DWORD got = 0, i; int n = 0, loaded = 0;
    SmsHistPath(p);
    if (!p[0] || (f = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL)) == INVALID_HANDLE_VALUE) return;
    ReadFile(f, b, sizeof b, &got, NULL);
    CloseHandle(f);
    for (i = 0; i < got; i++) {
        if (b[i] != '\n') { if (n < SMS_LINE) l[n++] = b[i]; else n = SMS_LINE + 1; continue; }
        if (n <= SMS_LINE && gSmsPN < SMS_UI) {
            l[n] = 0;
            if (!ParseSmsLine(l, &gSmsP[gSmsPN]) && SmsIsLocal(gSmsP[gSmsPN].Id)) { if (gSmsP[gSmsPN].Id >= gLocalNext) gLocalNext = gSmsP[gSmsPN].Id + 1; gSmsPN++; loaded++; }
        }
        n = 0;
    }
    { WCHAR m[48]; wsprintfW(m, L"sms history: %d parts", loaded); BLog(m); }
}
static unsigned SmsNewLocalId(void) { unsigned id = gLocalNext++; if (gLocalNext > 999999) gLocalNext = SMS_LOCAL; return id; }
static int SmsAddLocal(SMSPART* p)                      // a part for the history file (dropping the oldest local one if full)
{
    int i, old = -1;
    if (gSmsPN == SMS_UI) {
        for (i = 0; i < gSmsPN; i++) if (SmsIsLocal(gSmsP[i].Id) && (old < 0 || lstrcmpA(gSmsP[i].Time, gSmsP[old].Time) < 0)) old = i;
        if (old < 0) return -1;
        gSmsP[old] = gSmsP[--gSmsPN];
    }
    p->Id = SmsNewLocalId();
    gSmsP[gSmsPN++] = *p;
    return 0;
}

static int SameFrom(const SMSPART* a, const SMSPART* b) { int i; if (a->FromLen != b->FromLen) return 0; for (i = 0; i < a->FromLen; i++) if (a->From[i] != b->From[i]) return 0; return 1; }

static void SmsGroups(void)                             // parts -> messages, newest first
{
    int i, k, j;
    gGrpN = 0;
    for (i = 0; i < gSmsPN; i++) {
        const SMSPART* p = &gSmsP[i];
        for (k = 0; k < gGrpN; k++) {
            const SMSPART* q = &gSmsP[gGrp[k].Part[0]];
            if (p->Total > 1 && q->Total == p->Total && q->Ref == p->Ref && SameFrom(p, q) && gGrp[k].N < SMS_MAX_PARTS + 1) break;
        }
        if (k == gGrpN) { if (gGrpN == SMS_UI) break; gGrp[k].N = 0; gGrp[k].Total = (int)p->Total; gGrp[k].Unread = 0; for (j = 0; j < 13; j++) gGrp[k].Time[j] = p->Time[j]; gGrpN++; }
        { SMSGROUP* g = &gGrp[k]; int at = g->N++;    // parts in order of Seq
          while (at > 0 && gSmsP[g->Part[at - 1]].Seq > p->Seq) { g->Part[at] = g->Part[at - 1]; at--; }
          g->Part[at] = i; if (p->Tag == 1) g->Unread = 1;
          if (lstrcmpA(p->Time, g->Time) > 0) for (j = 0; j < 13; j++) g->Time[j] = p->Time[j]; }
    }
    for (i = 1; i < gGrpN; i++) { SMSGROUP t = gGrp[i]; for (k = i; k > 0 && lstrcmpA(gGrp[k - 1].Time, t.Time) < 0; k--) gGrp[k] = gGrp[k - 1]; gGrp[k] = t; }
}
static int SmsUnread(void) { int i, n = 0; SmsGroups(); for (i = 0; i < gGrpN; i++) n += gGrp[i].Unread; return n; }

static int SmsGroupText(const SMSGROUP* g, WCHAR* o, int max)
{
    int i, k, n = 0;
    for (i = 0; i < g->N; i++) { const SMSPART* p = &gSmsP[g->Part[i]]; for (k = 0; k < p->Len && n < max - 1; k++) o[n++] = p->Text[k]; }
    o[n] = 0;
    return n;
}
static int SmsFromText(const SMSPART* p, WCHAR* o)
{
    int k;
    for (k = 0; k < p->FromLen && k < SMS_FROM - 1; k++) o[k] = p->From[k];
    o[k] = 0;
    if (!k) lstrcpyW(o, L"Без номера");
    return lstrlenW(o);
}

static void SendRaw(const char* b, int n)
{
    BOOL ok = FALSE;
    EnterCriticalSection(&gPipeLock);
    if (gPipe != INVALID_HANDLE_VALUE) ok = PipeIo(gPipe, 1, (void*)b, (DWORD)n, NULL, 2000);
    LeaveCriticalSection(&gPipeLock);
    if (!ok && b[0] == 'G') { gSmsSending = 0; gSmsErr = 0xFFFF; InvalidateRect(gWnd, NULL, FALSE); }
}
static void SendId(char c, unsigned id)                 // 1.6.1: parts of the history file are handled here
{
    char b[16]; int n = 0, i;
    if (SmsIsLocal(id)) {
        for (i = 0; i < gSmsPN && gSmsP[i].Id != id; i++);
        if (i < gSmsPN) { if (c == 'O') gSmsP[i] = gSmsP[--gSmsPN]; else gSmsP[i].Tag = 0; SmsHistSave(); InvalidateRect(gWnd, NULL, FALSE); }
        return;
    }
    b[n++] = c; b[n++] = ' '; n += PlPutNum(b + n, id); b[n++] = '\n'; SendRaw(b, n);
}

static void SyncEdits(void)
{
    int on = Scr() == SCR_SMS_NEW;
    if (!gEdTo) return;
    if (on) {
        MoveWindow(gEdTo, gL.SmsTo.L, gL.SmsTo.T, gL.SmsTo.Rt - gL.SmsTo.L, gL.SmsTo.B - gL.SmsTo.T, TRUE);
        MoveWindow(gEdText, gL.SmsText.L, gL.SmsText.T, gL.SmsText.Rt - gL.SmsText.L, gL.SmsText.B - gL.SmsText.T, TRUE);
    }
    ShowWindow(gEdTo, on ? SW_SHOW : SW_HIDE); ShowWindow(gEdText, on ? SW_SHOW : SW_HIDE);
}
static void SmsCreateEdits(HWND w)
{
    HFONT f = Font(GetSystemMetrics(SM_CXSCREEN) < GetSystemMetrics(SM_CYSCREEN) ? GetSystemMetrics(SM_CXSCREEN) * 45 / 1000 : GetSystemMetrics(SM_CYSCREEN) * 45 / 1000, FW_NORMAL, L"Segoe UI");
    gEdBrush = CreateSolidBrush(C_KEY);
    gEdTo = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 10, 10, w, (HMENU)101, NULL, NULL);
    gEdText = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | WS_VSCROLL, 0, 0, 10, 10, w, (HMENU)102, NULL, NULL);
    if (gEdTo) { SendMessageW(gEdTo, WM_SETFONT, (WPARAM)f, TRUE); SendMessageW(gEdTo, EM_LIMITTEXT, MAX_NUMBER, 0); }
    if (gEdText) { SendMessageW(gEdText, WM_SETFONT, (WPARAM)f, TRUE); SendMessageW(gEdText, EM_LIMITTEXT, SMS_MAX_UNITS, 0); }
}

static void SmsOpen(void)                               // the list; what is shown counts as read
{
    int i;
    gSms = 1; gSmsScroll = 0; gSmsErr = 0;
    for (i = 0; i < gSmsPN; i++) if (gSmsP[i].Tag == 1) { gSmsP[i].Tag = 0; SendId('K', gSmsP[i].Id); }
    SyncEdits(); Tray(0); TouchClear(&gT);
    InvalidateRect(gWnd, NULL, FALSE);
}
static void SmsCompose(const WCHAR* to)
{
    gSms = 2; gSmsErr = 0; gSmsSending = 0;
    SetWindowTextW(gEdTo, to ? to : L""); SetWindowTextW(gEdText, L"");
    SyncEdits(); TouchClear(&gT);
    SetFocus(to && to[0] ? gEdText : gEdTo);
    InvalidateRect(gWnd, NULL, FALSE);
}
static void SmsBack(void)
{
    gSms = gSms == 2 ? 1 : 0; gSmsErr = 0;
    SyncEdits(); SetFocus(gWnd); TouchClear(&gT);
    InvalidateRect(gWnd, NULL, FALSE);
}
// The text of the new message: units, 7 bit or UCS-2, parts (0 = too long or empty).
static int SmsDraft(char* number, unsigned short* u, int* n, int* ucs2)
{
    WCHAR t[SMS_MAX_UNITS + 2], to[MAX_NUMBER + 2]; int i, k = 0, st[SMS_MAX_PARTS + 1];
    *n = GetWindowTextW(gEdText, t, SMS_MAX_UNITS + 1);
    for (i = 0; i < *n; i++) u[i] = t[i] == L'\r' ? 0 : t[i];
    for (i = 0, k = 0; i < *n; i++) if (u[i]) u[k++] = u[i];          // "\r\n" of the control -> "\n"
    *n = k;
    if (number) {
        int m = GetWindowTextW(gEdTo, to, MAX_NUMBER + 1);
        for (i = 0, k = 0; i < m && k < MAX_NUMBER; i++) if ((to[i] >= L'0' && to[i] <= L'9') || (to[i] == L'+' && !k)) number[k++] = (char)to[i];
        number[k] = 0;
    }
    *ucs2 = SmsNeedsUcs2(u, *n);
    return SmsSplit(u, *n, *ucs2, st);
}
static void SmsSend(int sim)
{
    static char b[MAX_PIPE + 2]; static unsigned short u[SMS_MAX_UNITS + 2]; char number[MAX_NUMBER + 1]; int n, ucs2, parts, k = 0, i, st[SMS_MAX_PARTS + 1];
    SYSTEMTIME t;
    if (gSmsSending) return;
    if (!gNet[sim - 1].Known) { gSmsErr = (unsigned)sim + 1; InvalidateRect(gWnd, NULL, FALSE); return; }     // 1.6.2: no card
    parts = SmsDraft(number, u, &n, &ucs2);
    if (!ValidNumber(number) || !parts) { gSmsErr = 1; InvalidateRect(gWnd, NULL, FALSE); return; }
    SmsSplit(u, n, ucs2, st);                           // 1.6.1: the parts as they go, for the history
    GetLocalTime(&t);
    for (gSentDraftN = 0; gSentDraftN < parts; gSentDraftN++) {
        SMSPART* p = &gSentDraft[gSentDraftN]; int j;
        p->Tag = 0; p->Ref = parts > 1 ? GetTickCount() & 0xFFFF : 0; p->Total = (unsigned)parts; p->Seq = (unsigned)gSentDraftN + 1; p->Sim = (unsigned)sim; p->Out = 1;
        if (gSentDraftN) p->Ref = gSentDraft[0].Ref;
        wsprintfA(p->Time, "%02u%02u%02u%02u%02u%02u", t.wYear % 100, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
        for (j = 0; number[j] && j < SMS_FROM - 1; j++) p->From[j] = (unsigned short)number[j];
        p->FromLen = j;
        for (j = st[gSentDraftN], p->Len = 0; j < st[gSentDraftN + 1] && p->Len < SMS_PART; j++) p->Text[p->Len++] = u[j];
    }
    b[k++] = 'G'; b[k++] = ' '; b[k++] = (char)('0' + sim); b[k++] = ' '; for (i = 0; number[i]; i++) b[k++] = number[i];
    b[k++] = ' '; k += PutHex16(b + k, u, n); b[k++] = '\n';
    { WCHAR m[80]; wsprintfW(m, L"sms send SIM %d: %d characters, %d parts, %s", sim, n, parts, ucs2 ? L"ucs2" : L"7 bit"); BLog(m); }
    gSmsSending = 1; gSmsErr = 0;
    SendRaw(b, k);
    InvalidateRect(gWnd, NULL, FALSE);
}
static void SmsResult(unsigned v)                       // "R G <v>"
{
    WCHAR m[40]; wsprintfW(m, L"sms send result %x", v); BLog(m);
    gSmsSending = 0;
    if (!v) {
        int i;
        for (i = 0; i < gSentDraftN; i++) SmsAddLocal(&gSentDraft[i]);     // 1.6.1: into the history
        gSentDraftN = 0; SmsHistSave();
        SetWindowTextW(gEdText, L""); gSms = 1; gSmsScroll = 0; SyncEdits(); SetFocus(gWnd);
    }
    else gSmsErr = v;
    InvalidateRect(gWnd, NULL, FALSE);
}

static void TrayBalloon(int sim, const WCHAR* title, const WCHAR* text);
// "E", "Q ...", "J <id>" from the service; 1 if the line was one of them.
static int SmsLine(const char* s)
{
    static SMSPART p; int i;
    if (s[0] == 'E' && !s[1]) {                         // the parts of the service go, the history file stays
        for (i = 0; i < gSmsPN; ) if (!SmsIsLocal(gSmsP[i].Id)) gSmsP[i] = gSmsP[--gSmsPN]; else i++;
        gSmsLoadAt = GetTickCount(); Tray(0); return 1;
    }
    if (s[0] == 'J' && s[1] == ' ') {
        unsigned id = 0; const char* e = PlNum(s + 2, &id);
        if (e && !*e) for (i = 0; i < gSmsPN; i++) if (gSmsP[i].Id == id) { gSmsP[i] = gSmsP[--gSmsPN]; break; }
        Tray(0); return 1;
    }
    if (s[0] != 'Q' || ParseSmsLine(s, &p)) return s[0] == 'Q';
    if (SmsIsLocal(p.Id)) return 1;
    if (p.Id >= 300000) {                               // 1.6.1: not stored by the modem: into the history file, once
        for (i = 0; i < gSmsPN; i++) if (SmsIsLocal(gSmsP[i].Id) && SmsSame(&gSmsP[i], &p)) return 1;
        i = gSmsPN;
    } else for (i = 0; i < gSmsPN && gSmsP[i].Id != p.Id; i++);
    if (i == gSmsPN) {
        if (gSmsPN == SMS_UI && p.Id < 300000) return 1;
        if (p.Id < 300000) gSmsPN++;
        if (p.Tag == 1 && GetTickCount() - gSmsLoadAt > 5000) {      // new, not of the list at the start: a notification
            WCHAR t[SMS_FROM + 4], m[120]; int k;
            SmsFromText(&p, t);
            for (k = 0; k < p.Len && k < 100; k++) m[k] = p.Text[k];
            m[k] = 0;
            if (gSms == 1 && IsWindowVisible(gWnd)) { p.Tag = 0; SendId('K', p.Id); }     // the list is open: read
            else TrayBalloon(p.Sim, t, m);
            BLog(L"sms new");
        }
        if (p.Id >= 300000) { SmsAddLocal(&p); SmsHistSave(); Tray(0); return 1; }
    }
    gSmsP[i] = p;
    Tray(0);
    return 1;
}

static void SmsTime(const char* t, WCHAR* o)
{
    if (t[2] == '0' && t[3] == '0') { o[0] = 0; return; }   // 1.6.1: a sent message kept on the SIM has no time
    wsprintfW(o, L" · %c%c.%c%c %c%c:%c%c", t[4], t[5], t[2], t[3], t[6], t[7], t[8], t[9]);
}

static void SmsPaint(HDC dc, int scr)
{
    int k = gL.Min; WCHAR w[64];
    Round(dc, &gL.Btn[B_SMS_BACK], TouchIsDown(&gT, B_SMS_BACK) ? C_KEY_DOWN : C_KEY);
    Icon(dc, &gL.Btn[B_SMS_BACK], 0xE72B, gL.Btn[B_SMS_BACK].R, C_TEXT);         // Back
    Text(dc, scr == SCR_SMS ? L"SMS" : L"Новое SMS", -1, gL.SmsTitle, k * 5 / 100, FW_SEMIBOLD, C_TEXT, DT_LEFT);
    if (scr == SCR_SMS_NEW) {
        static unsigned short u[SMS_MAX_UNITS + 2]; int n, ucs2, parts = SmsDraft(NULL, u, &n, &ucs2);
        COLORREF c = C_DIM;
        if (gSmsSending) lstrcpyW(w, L"Отправка…");
        else if (gSmsErr == 1) { lstrcpyW(w, L"Нужен номер и текст (до 7 SMS)"); c = C_RED; }
        else if (gSmsErr == 2 || gSmsErr == 3) { wsprintfW(w, L"SIM %u нет в телефоне", gSmsErr - 1); c = C_RED; }     // 1.6.2
        else if ((gSmsErr & 0xFFFF) == 0x36) { lstrcpyW(w, L"Сеть отклонила SMS (проверьте баланс)"); c = C_RED; }   // 1.6.2: QMI WMS cause (RP cause 28, 18.12)
        else if (gSmsErr == 0xFFFF) { lstrcpyW(w, L"Модем не ответил, SMS не отправлено"); c = C_RED; }
        else if (gSmsErr) { const WCHAR* e = ErrorWords(gSmsErr); if (e) lstrcpyW(w, e); else wsprintfW(w, L"Не отправлено, ошибка %x", gSmsErr); c = C_RED; }
        else if (!parts && n) { lstrcpyW(w, L"Слишком длинное"); c = C_RED; }
        else if (!gNet[0].Known && !gNet[1].Known) { lstrcpyW(w, L"Нет SIM-карты, отправить нельзя"); c = C_RED; }     // 1.6.3
        else wsprintfW(w, L"%d знаков · %d SMS%s", n, parts, ucs2 ? L" · кириллица" : L"");
        Text(dc, w, -1, gL.SmsInfo, k * 38 / 1000, FW_NORMAL, c, DT_LEFT);
        {   int i;                                       // 1.6.1: send on SIM 1 / SIM 2, the operator under each
            for (i = 0; i < 2; i++) {
                int b = i ? B_SMS_SEND2 : B_SMS_SEND; const CIRCLE* cc = &gL.Btn[b]; WCHAR ch = (WCHAR)('1' + i); WCHAR nm[24]; int nn;
                if (cc->R <= 0) continue;                // 1.6.3: no card, no button
                BOX d = { cc->X + cc->R * 30 / 100, cc->Y + cc->R * 15 / 100, cc->X + cc->R * 85 / 100, cc->Y + cc->R * 75 / 100 };
                Round(dc, cc, gSmsSending || !gNet[i].Known ? C_KEY : TouchIsDown(&gT, b) ? RGB(30, 130, 70) : C_GREEN);     // 1.6.2: grey without a card
                Icon(dc, cc, 0xE724, cc->R * 85 / 100, C_TEXT);     // Send
                Text(dc, &ch, 1, d, cc->R * 45 / 100, FW_BOLD, C_TEXT, DT_CENTER);
                nn = gNet[i].Name[0] ? Widen(gNet[i].Name, nm, 15) : 0;
                if (!nn) { wsprintfW(nm, L"SIM %d", i + 1); nn = -1; }
                Text(dc, nm, nn, gL.SendName[i], k * 32 / 1000, FW_NORMAL, C_DIM, DT_CENTER);
            }
        }
        return;
    }
    {   // the list
        static WCHAR body[SMS_PART * (SMS_MAX_PARTS + 1) + 64];
        HRGN clip = CreateRectRgn(gL.SmsList.L, gL.SmsList.T, gL.SmsList.Rt, gL.SmsList.B);
        int i, y = gL.SmsList.T - gSmsScroll, pad = k * 3 / 100, hf = k * 36 / 1000, bf = k * 42 / 1000, total = 0;
        HFONT f = Font(bf, FW_NORMAL, L"Segoe UI"), of;
        SmsGroups();
        SelectClipRgn(dc, clip);
        gCardN = 0;
        if (!gGrpN) Text(dc, gLink ? L"Сообщений нет" : L"Нет связи со службой", -1, gL.SmsList, k * 4 / 100, FW_NORMAL, C_DIM, DT_CENTER);
        for (i = 0; i < gGrpN; i++) {
            const SMSGROUP* g = &gGrp[i]; RECT tr = { gL.SmsList.L + pad, 0, gL.SmsList.Rt - pad, 0 }; int th, n, top = y; WCHAR from[SMS_FROM + 4], tm[24];
            n = SmsGroupText(g, body, (int)(sizeof body / sizeof body[0]) - 40);
            if (g->N < g->Total) lstrcpyW(body + n, L" …(пришли не все части)");
            of = SelectObject(dc, f); DrawTextW(dc, body, -1, &tr, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX); SelectObject(dc, of);
            th = tr.bottom - tr.top;
            {   RECT card = { gL.SmsList.L, top, gL.SmsList.Rt, top + pad + hf * 3 / 2 + th + pad }; HBRUSH b = CreateSolidBrush(gLt.Active && gLt.Card == i && !gLt.Moved ? C_KEY_DOWN : C_KEY);
                if (card.bottom > gL.SmsList.T && card.top < gL.SmsList.B) {
                    BOX hb = { card.left + pad, card.top + pad, card.right - pad, card.top + pad + hf * 3 / 2 };
                    FillRect(dc, &card, b);
                    SmsFromText(&gSmsP[g->Part[0]], from); SmsTime(g->Time, tm);
                    { const SMSPART* p0 = &gSmsP[g->Part[0]];       // 1.6.1: SIM and direction
                      wsprintfW(w, p0->Out ? L"SIM %u · → %s%s" : L"SIM %u · %s%s", p0->Sim, from, tm); }
                    Text(dc, w, -1, hb, hf, g->Unread ? FW_BOLD : FW_SEMIBOLD, g->Unread ? C_GREEN : gSmsP[g->Part[0]].Out ? RGB(110, 160, 220) : C_DIM, DT_LEFT | DT_END_ELLIPSIS);
                    tr.left = card.left + pad; tr.right = card.right - pad; tr.top = hb.B; tr.bottom = hb.B + th;
                    of = SelectObject(dc, f); SetTextColor(dc, C_TEXT); DrawTextW(dc, body, -1, &tr, DT_WORDBREAK | DT_NOPREFIX); SelectObject(dc, of);
                }
                DeleteObject(b);
                if (gCardN < SMS_UI) { gCardTop[gCardN] = card.top; gCardBot[gCardN] = card.bottom; gCardN++; }
                y = card.bottom + pad / 2;
            }
        }
        total = y + gSmsScroll - gL.SmsList.T;
        gSmsMax = total > gL.SmsList.B - gL.SmsList.T - gL.Btn[B_SMS_NEW].R * 2 ? total - (gL.SmsList.B - gL.SmsList.T) + gL.Btn[B_SMS_NEW].R * 3 : 0;
        SelectClipRgn(dc, NULL); DeleteObject(clip); DeleteObject(f);
        Round(dc, &gL.Btn[B_SMS_NEW], TouchIsDown(&gT, B_SMS_NEW) ? RGB(30, 130, 70) : C_GREEN);
        Icon(dc, &gL.Btn[B_SMS_NEW], 0xE710, gL.Btn[B_SMS_NEW].R, C_TEXT);         // Add
    }
}

static int SmsCardAt(int y) { int i; for (i = 0; i < gCardN; i++) if (y >= gCardTop[i] && y < gCardBot[i] && y >= gL.SmsList.T) return i; return -1; }
static void SmsScrollTo(int v) { gSmsScroll = v < 0 ? 0 : v > gSmsMax ? gSmsMax : v; InvalidateRect(gWnd, NULL, FALSE); }
static void SmsDown(unsigned id, int y)
{
    gLt.Active = 1; gLt.Moved = 0; gLt.Held = 0; gLt.Id = id; gLt.Y0 = y; gLt.Scroll0 = gSmsScroll; gLt.Card = SmsCardAt(y);
    if (gLt.Card >= 0) SetTimer(gWnd, T_SMSHOLD, 700, NULL);
    InvalidateRect(gWnd, NULL, FALSE);
}
static void SmsMove(unsigned id, int y)
{
    if (!gLt.Active || gLt.Id != id) return;
    if (!gLt.Moved && (y - gLt.Y0 > gL.Min / 40 || gLt.Y0 - y > gL.Min / 40)) { gLt.Moved = 1; KillTimer(gWnd, T_SMSHOLD); }
    if (gLt.Moved) SmsScrollTo(gLt.Scroll0 - (y - gLt.Y0));
}
static void SmsUp(unsigned id, int y)
{
    int c = gLt.Card;
    if (!gLt.Active || gLt.Id != id) return;
    gLt.Active = 0; KillTimer(gWnd, T_SMSHOLD);
    if (!gLt.Moved && !gLt.Held && c >= 0 && c < gGrpN && SmsCardAt(y) == c) {     // a tap: answer
        const SMSPART* p = &gSmsP[gGrp[c].Part[0]]; WCHAR to[SMS_FROM + 2]; int i, ok = p->FromLen > 0;
        for (i = 0; i < p->FromLen; i++) { to[i] = p->From[i]; if (!((to[i] >= L'0' && to[i] <= L'9') || (to[i] == L'+' && !i))) ok = 0; }
        to[ok ? p->FromLen : 0] = 0;
        SmsCompose(to);
    }
    InvalidateRect(gWnd, NULL, FALSE);
}
static void SmsHold(void)                               // held: delete after a question
{
    int c = gLt.Card, i;
    KillTimer(gWnd, T_SMSHOLD);
    if (!gLt.Active || gLt.Moved || c < 0 || c >= gGrpN) return;
    gLt.Held = 1;
    {   WCHAR q[48]; wsprintfW(q, L"Удалить это сообщение с SIM %d?", gSmsP[gGrp[c].Part[0]].Sim == 1 ? 1 : 2);     // 1.6.6
    if (MessageBoxW(gWnd, q, L"SMS", MB_YESNO | MB_ICONQUESTION | MB_TOPMOST) == IDYES)
        for (i = 0; i < gGrp[c].N; i++) SendId('O', gSmsP[gGrp[c].Part[i]].Id); }
    gLt.Active = 0;
    InvalidateRect(gWnd, NULL, FALSE);
}
