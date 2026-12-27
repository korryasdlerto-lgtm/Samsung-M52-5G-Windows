// gcc -I SM5714Pmic/TypeC test/test_afc.c SM5714Pmic/TypeC/afc_logic.c -o t && ./t
#include <stdio.h>
#include <string.h>
#include "afc_logic.h"
#include "otg_logic.h"

static unsigned char R[3][256];
static int failRead, failWrite, n, bad, writes, sleeps;
static int adapterHv = 1, errorsFirst = 1, errLeft, pendingAccept, vbusUpd, wrongVolt;
static unsigned volt = 50;          // adapter output, 100 mV

static int rd(void* c_, int h, unsigned char r, unsigned char* v)
{
    (void)c_; if (failRead) return -5;
    if (h == OTG_MUIC && r == 0x02) {                    // INT2 read-clear
        unsigned char x = 0;
        if (pendingAccept == 1) x |= 0x02;
        if (pendingAccept == 2) x |= 0x20;
        if (vbusUpd) x |= 0x04;
        pendingAccept = 0; vbusUpd = 0; *v = x; return 0;
    }
    if (h == OTG_MUIC && r == 0x0C) { *v = (unsigned char)volt; return 0; }
    *v = R[h][r]; return 0;
}

static int wr(void* c_, int h, unsigned char r, unsigned char v)
{
    (void)c_; if (failWrite) return -5;
    writes++;
    if (h == OTG_MUIC && r == 0x09) {
        unsigned char old = R[h][r];
        if (!(old & 1) && (v & 1)) {                      // ENAFC rising edge: the adapter answers
            unsigned want = R[h][0x0A] >> 4;
            if (errLeft > 0) { errLeft--; pendingAccept = 2; }
            else if (want == 4 && !adapterHv) pendingAccept = 2;
            else { pendingAccept = 1; volt = want == 4 ? (wrongVolt ? 120 : 87) : 48; R[OTG_MUIC][0x07] = want == 4 ? 0x24 : 0x04; }
        }
        if (!(old & 8) && (v & 8)) vbusUpd = 1;
    }
    R[h][r] = v; return 0;
}

static void sl(void* c_, unsigned ms) { (void)c_; sleeps += ms; }

static AFC_IO io = { 0, rd, wr, sl };
static AFC_STATE s;
#define CK(x) do { n++; if (!(x)) { bad++; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
#define IN() (R[0][0x15] & 0x7F)
#define CHG() (R[0][0x18])

static void plug(int allowed)
{
    memset(R, 0, sizeof R); memset(&s, 0, sizeof s);
    s.Allowed = allowed; s.HasMuic = 1; s.DefInputMa = 1300; s.DefChargeMa = 1300; s.HvInputMa = 1650; s.HvChargeMa = 2100;
    AfcInit(&s);
    failRead = failWrite = writes = sleeps = 0; adapterHv = 1; errLeft = errorsFirst; wrongVolt = 0; volt = 50;
    R[0][0x15] = 0x80 | 48; R[0][0x18] = 0x53;          // ACPI values set by charger_probe: 1300 mA
    R[0][0x0D] = 1; R[2][0x07] = 0x04; R[2][0x08] = 0x40; R[2][0x04] = 0x80;
}

static void polls(int k, int src) { while (k--) AfcPoll(&s, &io, src); }

int main(void)
{
    plug(1); polls(2, 1); CK(s.State == AFC_WAIT && IN() == 48);
    polls(1, 1); CK(s.State == AFC_HV && s.VbusMv == 8700);
    CK(IN() == (1650 - 100) / 25 && CHG() == 7 + (2100000 - 109375) / 15625);
    CK((R[0][0x15] & 0x80) && R[2][0x04] == 0x80 && !(R[2][0x09] & 0x09));   /* other bits, mask and AFCCNTL restored */
    polls(40, 1); CK(s.State == AFC_HV);                                        /* VBUS check at 9 V passes */
    R[0][0x0D] = 0; polls(1, 0); CK(s.State == AFC_IDLE && IN() == 48 && CHG() == 0x53 && s.Retries == 0);  /* unplug */

    plug(0); polls(10, 1); CK(s.State == AFC_IDLE && writes == 0 && s.Dev2 == 0x40);   /* watch only: no writes */

    plug(1); R[2][0x08] = 0; R[2][0x07] = 0x04; polls(10, 1); CK(s.State == AFC_IDLE && writes == 0);  /* plain DCP */
    plug(1); R[2][0x07] = 0x02; polls(10, 1); CK(s.State == AFC_IDLE && writes == 0);                  /* PC port */
    plug(1); polls(10, 0); CK(s.State == AFC_IDLE && writes == 0);                                       /* no Rp on CC */

    plug(1); adapterHv = 0; errLeft = 0; polls(3, 1); CK(s.State == AFC_FAILED && s.LastError == AFC_E_REJECTED);
    CK(IN() == 48 && CHG() == 0x53); polls(20, 1); CK(s.State == AFC_FAILED);
    R[0][0x0D] = 0; polls(1, 0); CK(s.State == AFC_IDLE);

    plug(1); wrongVolt = 1; polls(3, 1); CK(s.State == AFC_FAILED && s.LastError == AFC_E_VBUS && volt == 48 && IN() == 48);

    plug(1); errLeft = 5; polls(3, 1); CK(s.State == AFC_FAILED && IN() == 48 && CHG() == 0x53);       /* 3 errors: no 9 V */

    plug(1); polls(3, 1); CK(s.State == AFC_HV); volt = 50; polls(30, 1); CK(s.State == AFC_IDLE && IN() == 48);  /* adapter dropped to 5 V */
    polls(3, 1); CK(s.State == AFC_HV && s.Retries == 2);

    plug(1); polls(3, 1); R[2][0x07] = 0x02; polls(1, 1); CK(s.State == AFC_FAILED && volt == 48 && IN() == 48);

    plug(1); polls(3, 1); CK(!AfcStop(&s, &io) && volt == 48 && IN() == 48 && CHG() == 0x53 && s.State == AFC_IDLE);

    plug(1); polls(2, 1); failRead = 1; polls(1, 1); failRead = 0; CK(s.State == AFC_WAIT); polls(1, 1); CK(s.State == AFC_HV);

    plug(1); polls(2, 1); failWrite = 1; polls(1, 1); failWrite = 0; CK(s.State == AFC_IDLE && s.Retries == 1);  /* bus error: try again */
    polls(3, 1); CK(s.State == AFC_HV);

    plug(1); s.HasMuic = 0; polls(10, 1); CK(s.State == AFC_IDLE && writes == 0);

    plug(1); polls(3, 1); CK(sleeps < 2000);
    printf("%d checks, %d failed\n", n, bad);
    return bad != 0;
}
