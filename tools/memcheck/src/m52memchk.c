// SPDX-License-Identifier: BSD-2-Clause
// m52memchk.sys 1.0: looks at the start of physical pages for the RPMB record of TrustZone (match.h). Diagnostic, read only.
// Every read goes through MmCopyMemory and only inside the RAM Windows itself reports (MmGetPhysicalMemoryRanges).
// Memory contents are given out only for a page that holds the record, and only its first 0x220 bytes.
// IOCTL_M52MEMCHK needs write access: only SYSTEM and administrators get an answer.
#include <ntifs.h>
#include "match.h"

#define IOCTL_M52MEMCHK ((ULONG)CTL_CODE(0x8000, 0x811, METHOD_BUFFERED, FILE_WRITE_ACCESS))
#define MAX_PAGES 0x4000u
#define MAX_HITS  8u
typedef struct { ULONG64 page; ULONG pages, reserved; } CHK_IN;                       // page = physical address >> 12
typedef struct { ULONG64 pa; ULONG kind, reserved; ULONG head[M52_HEAD / 4]; } CHK_HIT;
typedef struct { ULONG inRam, read, failed, hits; ULONG64 lastPage; CHK_HIT hit[MAX_HITS]; } CHK_OUT;  // lastPage: end of RAM

DRIVER_INITIALIZE DriverEntry;
DRIVER_UNLOAD ChkUnload;
_Dispatch_type_(IRP_MJ_CREATE) _Dispatch_type_(IRP_MJ_CLOSE) DRIVER_DISPATCH ChkOpenClose;
_Dispatch_type_(IRP_MJ_DEVICE_CONTROL) DRIVER_DISPATCH ChkControl;
static UNICODE_STRING gLink;

static BOOLEAN Rd(ULONG64 pa, PVOID to, SIZE_T n)
{
    MM_COPY_ADDRESS a; SIZE_T got = 0;
    a.PhysicalAddress.QuadPart = (LONGLONG)pa;
    return NT_SUCCESS(MmCopyMemory(to, a, n, MM_COPY_MEMORY_PHYSICAL, &got)) && got == n;
}
static NTSTATUS Check(ULONG64 page, ULONG pages, CHK_OUT* o)
{
    PPHYSICAL_MEMORY_RANGE r = MmGetPhysicalMemoryRanges(); ULONG i, h[8]; ULONG64 p, a, e, end = page + pages;
    if (!r) return STATUS_INSUFFICIENT_RESOURCES;
    for (i = 0; r[i].BaseAddress.QuadPart || r[i].NumberOfBytes.QuadPart; i++) {
        a = (ULONG64)r[i].BaseAddress.QuadPart >> 12; e = a + ((ULONG64)r[i].NumberOfBytes.QuadPart >> 12);
        if (e > o->lastPage) o->lastPage = e;
        for (p = max(a, page); p < min(e, end); p++) {
            int k;
            o->inRam++;
            if (!Rd(p << 12, h, sizeof h)) { o->failed++; continue; }
            o->read++;
            k = M52Match((const unsigned int*)h); if (!k) continue;
            if (o->hits < MAX_HITS) {
                CHK_HIT* t = &o->hit[o->hits]; t->pa = p << 12; t->kind = (ULONG)k;
                if (!Rd(p << 12, t->head, sizeof t->head)) RtlZeroMemory(t->head, sizeof t->head);
            }
            o->hits++;
        }
    }
    ExFreePool(r);
    return STATUS_SUCCESS;
}
NTSTATUS ChkOpenClose(PDEVICE_OBJECT dev, PIRP irp)
{
    UNREFERENCED_PARAMETER(dev);
    irp->IoStatus.Status = STATUS_SUCCESS; irp->IoStatus.Information = 0;
    IoCompleteRequest(irp, IO_NO_INCREMENT);
    return STATUS_SUCCESS;
}
NTSTATUS ChkControl(PDEVICE_OBJECT dev, PIRP irp)
{
    PIO_STACK_LOCATION s = IoGetCurrentIrpStackLocation(irp); NTSTATUS st = STATUS_INVALID_DEVICE_REQUEST; ULONG_PTR n = 0;
    UNREFERENCED_PARAMETER(dev);
    if (s->Parameters.DeviceIoControl.IoControlCode == IOCTL_M52MEMCHK) {
        CHK_IN in;
        if (s->Parameters.DeviceIoControl.InputBufferLength != sizeof in || s->Parameters.DeviceIoControl.OutputBufferLength < sizeof(CHK_OUT)) st = STATUS_INVALID_PARAMETER;
        else {
            in = *(CHK_IN*)irp->AssociatedIrp.SystemBuffer;
            if (!in.pages || in.pages > MAX_PAGES || in.page >> 36) st = STATUS_INVALID_PARAMETER;
            else {
                CHK_OUT* o = (CHK_OUT*)irp->AssociatedIrp.SystemBuffer; RtlZeroMemory(o, sizeof *o);
                st = Check(in.page, in.pages, o); if (NT_SUCCESS(st)) n = sizeof *o;
            }
        }
    }
    irp->IoStatus.Status = st; irp->IoStatus.Information = n;
    IoCompleteRequest(irp, IO_NO_INCREMENT);
    return st;
}
VOID ChkUnload(PDRIVER_OBJECT drv)
{
    IoDeleteSymbolicLink(&gLink);
    if (drv->DeviceObject) IoDeleteDevice(drv->DeviceObject);
}
NTSTATUS DriverEntry(PDRIVER_OBJECT drv, PUNICODE_STRING reg)
{
    UNICODE_STRING name; PDEVICE_OBJECT dev; NTSTATUS st;
    UNREFERENCED_PARAMETER(reg);
    RtlInitUnicodeString(&name, L"\\Device\\m52memchk");
    RtlInitUnicodeString(&gLink, L"\\DosDevices\\m52memchk");
    st = IoCreateDevice(drv, 0, &name, FILE_DEVICE_UNKNOWN, FILE_DEVICE_SECURE_OPEN, FALSE, &dev);
    if (!NT_SUCCESS(st)) return st;
    st = IoCreateSymbolicLink(&gLink, &name);
    if (!NT_SUCCESS(st)) { IoDeleteDevice(dev); return st; }
    drv->MajorFunction[IRP_MJ_CREATE] = ChkOpenClose;
    drv->MajorFunction[IRP_MJ_CLOSE] = ChkOpenClose;
    drv->MajorFunction[IRP_MJ_DEVICE_CONTROL] = ChkControl;
    drv->DriverUnload = ChkUnload;
    dev->Flags &= ~DO_DEVICE_INITIALIZING;
    return STATUS_SUCCESS;
}
