// SPDX-License-Identifier: BSD-2-Clause
// m52amp: test driver. Reads the chip number and a few status registers of the TFA9878 speaker amplifier over I2C.
// It never writes a register value and starts no audio. Loaded by hand (sc start m52amp).
// Results: HKLM\SYSTEM\CurrentControlSet\Services\m52amp\Result. The bus is used only through the Windows I2C driver.
#include <ntifs.h>
#include <reshub.h>
#include <spb.h>

#define AMP_ADDRESS 0x34
#define ENUM_KEY L"\\Registry\\Machine\\SYSTEM\\CurrentControlSet\\Enum\\ACPI\\M52A9878\\0\\LogConf"
static const UCHAR Regs[] = { 0x03, 0x00, 0x01, 0x02, 0x10, 0x11, 0x14 };   // 0x03 first: the others only if it is a TFA9878

static struct {
    HANDLE Key;
    KEVENT Finished;
    PVOID Thread;
    volatile LONG Stuck;                        // a request did not finish: buffers below may still be used, never unload
    struct { SPB_TRANSFER_LIST List; SPB_TRANSFER_LIST_ENTRY Second; } Seq;
    IO_STATUS_BLOCK Io;
    UCHAR Reg, Val[2];
    RH_QUERY_CONNECTION_PROPERTIES_INPUT_BUFFER Q;
    __declspec(align(8)) UCHAR Info[512];
    __declspec(align(8)) UCHAR Res[512];
} g;

static void Put(PCWSTR name, ULONG type, const void *data, ULONG size)
{
    UNICODE_STRING n;
    RtlInitUnicodeString(&n, name);
    if (g.Key) ZwSetValueKey(g.Key, &n, 0, type, (void *)data, size);
}
static void PutU(PCWSTR name, ULONG v) { Put(name, REG_DWORD, &v, sizeof v); }
static void Stage(ULONG s)                      // flushed to disk, so the last stage survives a crash
{
    PutU(L"Stage", s);
    if (g.Key) ZwFlushKey(g.Key);
    DbgPrintEx(DPFLTR_IHVDRIVER_ID, DPFLTR_ERROR_LEVEL, "m52amp: stage %lu\n", s);
}

static NTSTATUS Open(PCWSTR path, HANDLE *h)
{
    OBJECT_ATTRIBUTES oa; UNICODE_STRING n; IO_STATUS_BLOCK io;
    RtlInitUnicodeString(&n, path);
    InitializeObjectAttributes(&oa, &n, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
    return ZwCreateFile(h, GENERIC_READ | GENERIC_WRITE, &oa, &io, NULL, 0, 0, FILE_OPEN, 0, NULL, 0);
}

// One control request, at most 3 seconds.
static NTSTATUS Control(HANDLE h, ULONG code, void *in, ULONG inSize, void *out, ULONG outSize)
{
    HANDLE ev; OBJECT_ATTRIBUTES oa; LARGE_INTEGER t; NTSTATUS s;
    InitializeObjectAttributes(&oa, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);
    s = ZwCreateEvent(&ev, EVENT_ALL_ACCESS, &oa, NotificationEvent, FALSE);
    if (!NT_SUCCESS(s)) return s;
    s = ZwDeviceIoControlFile(h, ev, NULL, NULL, &g.Io, code, in, inSize, out, outSize);
    if (s == STATUS_PENDING) {
        t.QuadPart = -3 * 10000000LL;
        if (ZwWaitForSingleObject(ev, FALSE, &t) != STATUS_SUCCESS) { InterlockedExchange(&g.Stuck, 1); return STATUS_IO_TIMEOUT; }
        s = g.Io.Status;
    }
    ZwClose(ev);
    return s;
}

// The connection number Windows assigned to the amplifier at this boot (first I2C connection of the device).
static NTSTATUS FindConnection(LARGE_INTEGER *id)
{
    OBJECT_ATTRIBUTES oa; UNICODE_STRING n; HANDLE k; ULONG len, i; NTSTATUS s;
    KEY_VALUE_PARTIAL_INFORMATION *v = (void *)g.Res; CM_RESOURCE_LIST *r; CM_PARTIAL_RESOURCE_LIST *p;
    RtlInitUnicodeString(&n, ENUM_KEY);
    InitializeObjectAttributes(&oa, &n, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
    s = ZwOpenKey(&k, KEY_QUERY_VALUE, &oa);
    if (!NT_SUCCESS(s)) return s;
    RtlInitUnicodeString(&n, L"BootConfig");
    s = ZwQueryValueKey(k, &n, KeyValuePartialInformation, v, sizeof g.Res, &len);
    ZwClose(k);
    if (!NT_SUCCESS(s)) return s;
    len = v->DataLength;
    if (len < FIELD_OFFSET(CM_RESOURCE_LIST, List[0].PartialResourceList.PartialDescriptors)) return STATUS_NOT_FOUND;
    r = (CM_RESOURCE_LIST *)g.Info;             // copied, because the data in the value is only 4-byte aligned
    if (len > sizeof g.Info) return STATUS_BUFFER_OVERFLOW;
    RtlCopyMemory(g.Info, v->Data, len);
    p = &r->List[0].PartialResourceList;
    if (r->Count != 1 || p->Count > (len - FIELD_OFFSET(CM_RESOURCE_LIST, List[0].PartialResourceList.PartialDescriptors)) / sizeof p->PartialDescriptors[0]) return STATUS_NOT_FOUND;
    for (i = 0; i < p->Count; i++) {
        CM_PARTIAL_RESOURCE_DESCRIPTOR *d = &p->PartialDescriptors[i];
        if (d->Type == CmResourceTypeConnection && d->u.Connection.Class == CM_RESOURCE_CONNECTION_CLASS_SERIAL && d->u.Connection.Type == CM_RESOURCE_CONNECTION_TYPE_SERIAL_I2C) {
            id->LowPart = d->u.Connection.IdLowPart; id->HighPart = d->u.Connection.IdHighPart;
            return STATUS_SUCCESS;
        }
    }
    return STATUS_NOT_FOUND;
}

// Asks Windows what this connection is and accepts only address 0x34 on \_SB.I2C2: a stale number must not reach another chip.
static NTSTATUS CheckConnection(LARGE_INTEGER id)
{
    HANDLE h; NTSTATUS s; ULONG n, i; PNP_SERIAL_BUS_DESCRIPTOR d; USHORT addr; static const char bus[] = "\\_SB.I2C2";
    RH_QUERY_CONNECTION_PROPERTIES_OUTPUT_BUFFER *o = (void *)g.Info;
    s = Open(RESOURCE_HUB_DEVICE_NAME, &h);
    if (!NT_SUCCESS(s)) return s;
    g.Q.Version = RH_QUERY_CONNECTION_PROPERTIES_INPUT_VERSION; g.Q.QueryType = ConnectionIdType; g.Q.u.ConnectionId = id;
    RtlZeroMemory(g.Info, sizeof g.Info);
    s = Control(h, IOCTL_RH_QUERY_CONNECTION_PROPERTIES, &g.Q, sizeof g.Q, g.Info, sizeof g.Info);
    if (g.Stuck) return s;
    ZwClose(h);
    if (!NT_SUCCESS(s)) return s;
    n = o->PropertiesLength;
    if (n > sizeof g.Info - FIELD_OFFSET(RH_QUERY_CONNECTION_PROPERTIES_OUTPUT_BUFFER, ConnectionProperties) || n < sizeof d + 6) return STATUS_INVALID_BUFFER_SIZE;
    Put(L"Connection", REG_BINARY, o->ConnectionProperties, n);
    RtlCopyMemory(&d, o->ConnectionProperties, sizeof d);
    RtlCopyMemory(&addr, o->ConnectionProperties + sizeof d + 4, 2);                    // ULONG speed, USHORT address
    if (d.Tag != SERIAL_BUS_DESCRIPTOR || d.SerialBusType != SERIAL_BUS_I2C_DESCRIPTOR_TYPE || addr != AMP_ADDRESS) return STATUS_OBJECT_TYPE_MISMATCH;
    for (i = sizeof d + 6; i + sizeof bus <= n; i++)
        if (RtlCompareMemory(o->ConnectionProperties + i, bus, sizeof bus) == sizeof bus) return STATUS_SUCCESS;
    return STATUS_OBJECT_TYPE_MISMATCH;
}

static NTSTATUS ReadReg(HANDLE h, UCHAR reg, USHORT *v)
{
    NTSTATUS s;
    g.Reg = reg; g.Val[0] = g.Val[1] = 0; g.Io.Information = 0;
    SPB_TRANSFER_LIST_INIT(&g.Seq.List, 2);
    g.Seq.List.Transfers[0] = SPB_TRANSFER_LIST_ENTRY_INIT_SIMPLE(SpbTransferDirectionToDevice, 0, &g.Reg, 1);
    (&g.Seq.List.Transfers[0])[1] = SPB_TRANSFER_LIST_ENTRY_INIT_SIMPLE(SpbTransferDirectionFromDevice, 0, g.Val, 2);
    s = Control(h, IOCTL_SPB_EXECUTE_SEQUENCE, &g.Seq, sizeof g.Seq, NULL, 0);
    if (NT_SUCCESS(s) && g.Io.Information != 3) s = STATUS_DEVICE_DATA_ERROR;
    *v = NT_SUCCESS(s) ? (USHORT)(g.Val[0] << 8 | g.Val[1]) : 0;
    return s;
}

static void Run(void *ctx)
{
    LARGE_INTEGER id; HANDLE h; NTSTATUS s; USHORT v; ULONG i, out[RTL_NUMBER_OF(Regs)] = { 0 };
    WCHAR path[] = RESOURCE_HUB_DEVICE_NAME_PREFIX L"0000000000000000"; PWCHAR e = path + RTL_NUMBER_OF(path) - 2;
    UNREFERENCED_PARAMETER(ctx);
    id.QuadPart = 0;
    Stage(1); s = FindConnection(&id); PutU(L"FindStatus", (ULONG)s); Put(L"ConnectionId", REG_QWORD, &id, sizeof id);
    if (!NT_SUCCESS(s)) goto done;
    Stage(2); s = CheckConnection(id); PutU(L"CheckStatus", (ULONG)s);
    if (!NT_SUCCESS(s)) goto done;
    for (i = 0; i < 16; i++) *e-- = L"0123456789abcdef"[(ULONGLONG)id.QuadPart >> 4 * i & 15];
    Stage(3); s = Open(path, &h); PutU(L"OpenStatus", (ULONG)s);
    if (!NT_SUCCESS(s)) goto done;
    Stage(4);
    for (i = 0; i < RTL_NUMBER_OF(Regs); i++) {
        s = ReadReg(h, Regs[i], &v);
        if (!i) PutU(L"ReadStatus", (ULONG)s);
        if (g.Stuck) goto done;
        out[i] = NT_SUCCESS(s) ? (ULONG)Regs[i] << 24 | v : (ULONG)Regs[i] << 24 | 0x00FF0000;   // register, 00 ok / FF error, value
        Put(L"Registers", REG_BINARY, out, sizeof out);
        if (!i) { PutU(L"ChipId", v); if (!NT_SUCCESS(s) || (v & 0xFF) != 0x78) break; }
    }
    ZwClose(h);
    Stage(100);
done:
    if (g.Stuck) Stage(99);
    KeSetEvent(&g.Finished, IO_NO_INCREMENT, FALSE);
    PsTerminateSystemThread(STATUS_SUCCESS);
}

static void Unload(PDRIVER_OBJECT drv)
{
    UNREFERENCED_PARAMETER(drv);
    KeWaitForSingleObject(g.Thread, Executive, KernelMode, FALSE, NULL);
    ObDereferenceObject(g.Thread);
    ZwClose(g.Key);
}

DRIVER_INITIALIZE DriverEntry;
NTSTATUS DriverEntry(PDRIVER_OBJECT drv, PUNICODE_STRING reg)
{
    OBJECT_ATTRIBUTES oa; HANDLE root, th; UNICODE_STRING sub; NTSTATUS s; LARGE_INTEGER t;
    KeInitializeEvent(&g.Finished, NotificationEvent, FALSE);
    InitializeObjectAttributes(&oa, reg, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
    s = ZwOpenKey(&root, KEY_CREATE_SUB_KEY, &oa);
    if (!NT_SUCCESS(s)) return s;
    RtlInitUnicodeString(&sub, L"Result");
    InitializeObjectAttributes(&oa, &sub, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, root, NULL);
    s = ZwCreateKey(&g.Key, KEY_SET_VALUE, &oa, 0, NULL, REG_OPTION_NON_VOLATILE, NULL);
    ZwClose(root);
    if (!NT_SUCCESS(s)) return s;
    PutU(L"ChipId", 0);
    InitializeObjectAttributes(&oa, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);
    s = PsCreateSystemThread(&th, THREAD_ALL_ACCESS, &oa, NULL, NULL, Run, NULL);
    if (!NT_SUCCESS(s)) { ZwClose(g.Key); return s; }
    s = ObReferenceObjectByHandle(th, SYNCHRONIZE, *PsThreadType, KernelMode, &g.Thread, NULL);
    ZwClose(th);
    t.QuadPart = -30 * 10000000LL;
    // Can be unloaded only when the thread is done and no request is left in the bus driver.
    if (KeWaitForSingleObject(&g.Finished, Executive, KernelMode, FALSE, &t) == STATUS_SUCCESS && !g.Stuck && NT_SUCCESS(s)) drv->DriverUnload = Unload;
    return STATUS_SUCCESS;
}
