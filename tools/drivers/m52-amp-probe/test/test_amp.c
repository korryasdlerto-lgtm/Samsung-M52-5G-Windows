// Host test: the driver source against a fake I2C bus. Build: see run.sh
#include "../m52amp.c"
#include <wchar.h>
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
enum { OK, NO_DEVICE, SHORT_CONFIG, WRONG_ADDRESS, WRONG_BUS, RH_REFUSED, OPEN_FAIL, NACK, HANG, OTHER_CHIP, SHORT_READ, SYNC, MODES };
int handles; jmp_buf thread_end; void *tt, **PsThreadType = &tt; static int mode, reads, hubs; static ULONG stage, chip, find, check, rd, regs[7];
void RtlInitUnicodeString(UNICODE_STRING *u, PCWSTR s) { u->Buffer = s; }
NTSTATUS ZwSetValueKey(HANDLE h, UNICODE_STRING *n, ULONG t, ULONG ty, void *d, ULONG z) { (void)t; (void)ty; assert(h == (void *)2 && z <= 512); ULONG v = z >= 4 ? *(ULONG *)d : 0; PCWSTR b = n->Buffer;
  if (!wcscmp(b, L"Stage")) stage = v; if (!wcscmp(b, L"ChipId")) chip = v; if (!wcscmp(b, L"FindStatus")) find = v; if (!wcscmp(b, L"CheckStatus")) check = v; if (!wcscmp(b, L"ReadStatus")) rd = v; if (!wcscmp(b, L"Registers")) memcpy(regs, d, z); return 0; }
NTSTATUS ZwOpenKey(HANDLE *h, ULONG a, OBJECT_ATTRIBUTES *o) { (void)a; if (o->n->Buffer && wcsstr(o->n->Buffer, L"M52A9878") && mode == NO_DEVICE) return 0xC0000034; *h = (void *)4; handles++; return 0; }
void ZwClose(HANDLE h) { if (h != (void *)2 && h != (void *)7) handles--; }
// the real value of the touch controller (connection 0x1e, then an interrupt), read on the phone
static const UCHAR cfg[] = {1,0,0,0,0xf,0,0,0,0,0,0,0,1,0,1,0,2,0,0,0,0x84,0,0,0,2,1,0,0,0x1e,0,0,0,0,0,0,0,0,0,0,0,2,1,0x10,0,0xf,4,0,0,0xf,4,0,0,0xff,0xff,0xff,0xff,0,0,0,0};
NTSTATUS ZwQueryValueKey(HANDLE h, UNICODE_STRING *n, int c, void *o, ULONG z, ULONG *l) { KEY_VALUE_PARTIAL_INFORMATION *v = o; (void)h; (void)c; assert(!wcscmp(n->Buffer, L"BootConfig")); v->DataLength = mode == SHORT_CONFIG ? 30 : sizeof cfg; assert(z > sizeof cfg + 12); memcpy(v->Data, cfg, v->DataLength); *l = v->DataLength + 12; return 0; }
NTSTATUS ZwCreateFile(HANDLE *h, ULONG a, OBJECT_ATTRIBUTES *o, IO_STATUS_BLOCK *io, void *s, ULONG b, ULONG c, ULONG d, ULONG e, void *f, ULONG g_) { (void)a; (void)io; (void)s; (void)b; (void)c; (void)d; (void)f; (void)g_; assert(!e);
  if (!wcscmp(o->n->Buffer, L"\\Device\\RESOURCE_HUB")) { *h = (void *)5; hubs++; } else { assert(!wcscmp(o->n->Buffer, L"\\Device\\RESOURCE_HUB\\000000000000001e")); if (mode == OPEN_FAIL) return 0xC0000022; *h = (void *)6; } handles++; return 0; }
NTSTATUS ZwDeviceIoControlFile(HANDLE h, HANDLE ev, void *x, void *y, IO_STATUS_BLOCK *io, ULONG code, void *in, ULONG n, void *out, ULONG z) { (void)ev; (void)x; (void)y; 
  if (code == IOCTL_RH_QUERY_CONNECTION_PROPERTIES) { RH_QUERY_CONNECTION_PROPERTIES_INPUT_BUFFER *q = in; RH_QUERY_CONNECTION_PROPERTIES_OUTPUT_BUFFER *o = out; UCHAR d[40] = {0x8e,25,0,2,0,1,2,0,0,1,6,0,0x80,0x1a,6,0,0x34,0}; assert(h == (void *)5 && q->u.ConnectionId.QuadPart == 0x1e && n == 16 && z == 512);
    if (mode == RH_REFUSED) return 0xC0000022; if (mode == WRONG_ADDRESS) d[16] = 0x4b; strcpy((char *)d + 18, mode == WRONG_BUS ? "\\_SB.IC14" : "\\_SB.I2C2"); o->Version = 1; o->PropertiesLength = 28; memcpy(o->ConnectionProperties, d, 28); io->Status = 0; return 0; }
  SPB_TRANSFER_LIST *l = in; SPB_TRANSFER_LIST_ENTRY *e = l->Transfers; assert(h == (void *)6 && code == IOCTL_SPB_EXECUTE_SEQUENCE && l->TransferCount == 2 && n == sizeof(SPB_TRANSFER_LIST) + sizeof *e && e[0].Direction == 2 && e[0].Cb == 1 && e[1].Direction == 1 && e[1].Cb == 2); reads++;
  UCHAR r = *(UCHAR *)e[0].Buffer, *v = e[1].Buffer; io->Status = mode == NACK ? (NTSTATUS)0xC000000E : 0; io->Information = mode == SHORT_READ ? 1 : 3; v[0] = r == 3 ? 0x1a : 0x55; v[1] = r == 3 ? (mode == OTHER_CHIP ? 0x97 : 0x78) : r; return mode == SYNC ? 0 : STATUS_PENDING; }
NTSTATUS ZwWaitForSingleObject(HANDLE h, int a, LARGE_INTEGER *t) { (void)h; (void)a; assert(t->QuadPart == -30000000); return mode == HANG ? STATUS_TIMEOUT : 0; }
NTSTATUS PsCreateSystemThread(HANDLE *h, ULONG a, OBJECT_ATTRIBUTES *o, void *p, void *c, void (*fn)(void *), void *x) { (void)a; (void)o; (void)p; (void)c; *h = (void *)7; if (!setjmp(thread_end)) { fn(x); abort(); } return 0; }
int main(int c, char **v) { static const ULONG st[MODES] = {100, 1, 1, 2, 2, 2, 3, 100, 99, 100, 100, 100}; static const int rr[MODES] = {7, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 7}; struct drv d = {0}; UNICODE_STRING u = {0}; (void)c; mode = atoi(v[1]); assert(!DriverEntry(&d, &u));
  printf("mode %d stage %u chip %04x reads %d find %08x check %08x read %08x handles %d unload %d\n", mode, stage, chip, reads, find, check, rd, handles, !!d.DriverUnload); assert(stage == st[mode] && reads == rr[mode] && !!d.DriverUnload == (mode != HANG));
  if (mode == OK || mode == SYNC) assert(chip == 0x1a78 && regs[0] == 0x03001a78 && regs[6] == 0x14005514); if (mode != HANG) { assert(!handles); d.DriverUnload(&d); } return 0; }
