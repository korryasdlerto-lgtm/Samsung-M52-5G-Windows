// SPDX-License-Identifier: BSD-2-Clause
// Fingers on the buttons of m52phone-ui, pure C (host test in test/test_logic.c).
// Every finger (pointer id) is tracked on its own, so fast typing with two fingers loses no key:
//  - keys that only type (digits, tones in a call) and the volume keys of a call act at once when the finger comes down;
//  - other buttons (call, hang up, answer, ...) act when the finger is lifted on the same button,
//    and the keys with a long press (backspace: clear, "0" at the start: "+") act on lift unless the long press acted.
#pragma once

#define MAX_TOUCH 10
typedef struct { int Used, Btn, Done; unsigned Id; } TOUCH;     // Btn: button under the finger at touch down (-1 none)
typedef struct { TOUCH T[MAX_TOUCH]; } TOUCHES;

// a button with a long press: backspace (always), "0" while the number is empty
static int HasHold(int b, int numberEmpty) { return b == B_BACK || (b == B_KEY0 + 10 && numberEmpty); }
// a button that acts at touch down
static int Instant(int b, int numberEmpty)
{
    return (b >= B_KEY0 && b <= B_KEY_LAST && !HasHold(b, numberEmpty)) || (b >= B_TONE0 && b <= B_TONE_LAST) || b == B_VOLDN || b == B_VOLUP;
}

static TOUCH* TouchFind(TOUCHES* t, unsigned id)
{
    int i; for (i = 0; i < MAX_TOUCH; i++) if (t->T[i].Used && t->T[i].Id == id) return &t->T[i];
    return 0;
}
// finger down on button b (-1: none). Returns the button to act on now, or -1.
static int TouchDown(TOUCHES* t, unsigned id, int b, int numberEmpty)
{
    int i; TOUCH* p = TouchFind(t, id);
    if (!p) for (i = 0; i < MAX_TOUCH && !p; i++) if (!t->T[i].Used) p = &t->T[i];
    if (!p) return -1;                                  // more than 10 fingers: ignored
    p->Used = 1; p->Id = id; p->Btn = b; p->Done = 0;
    if (b >= 0 && Instant(b, numberEmpty)) { p->Done = 1; return b; }
    return -1;
}
// finger lifted over button b. Returns the button to act on, or -1.
static int TouchUp(TOUCHES* t, unsigned id, int b)
{
    TOUCH* p = TouchFind(t, id); int r;
    if (!p) return -1;
    r = !p->Done && p->Btn >= 0 && p->Btn == b ? b : -1;
    p->Used = 0;
    return r;
}
// the touch is cancelled (the system took it): forget, no action
static void TouchCancel(TOUCHES* t, unsigned id) { TOUCH* p = TouchFind(t, id); if (p) p->Used = 0; }
static void TouchClear(TOUCHES* t) { int i; for (i = 0; i < MAX_TOUCH; i++) t->T[i].Used = 0; }
// a long press of button b acted: the fingers on it act no more on lift
static void TouchHeld(TOUCHES* t, int b) { int i; for (i = 0; i < MAX_TOUCH; i++) if (t->T[i].Used && t->T[i].Btn == b) t->T[i].Done = 1; }
// some finger still holds b (for drawing it pressed)
static int TouchIsDown(const TOUCHES* t, int b) { int i; for (i = 0; i < MAX_TOUCH; i++) if (t->T[i].Used && t->T[i].Btn == b && b >= 0) return 1; return 0; }
static int TouchCount(const TOUCHES* t, int b) { int i, n = 0; for (i = 0; i < MAX_TOUCH; i++) if (t->T[i].Used && t->T[i].Btn == b) n++; return n; }
