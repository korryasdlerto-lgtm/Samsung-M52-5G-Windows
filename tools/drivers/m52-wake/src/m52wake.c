// SPDX-License-Identifier: BSD-2-Clause
// m52wake.sys 1.0: switches the screen of the Galaxy M52 on for an incoming call (Modern Standby).
// A user program cannot: SendInput and SC_MONITORPOWER are ignored in sleep, CallNtPowerInformation(MonitorInvocation /
// DisplayBurst) gives STATUS_INVALID_PARAMETER (m52wake.exe 1.3.5, 14.12.2026). The kernel call PoSetSystemState with
// ES_USER_PRESENT tells Windows that the user is present (Windows has the monitor reason "UserInputPoUserPresent").
// Legacy kernel service (no hardware, no INF): \Device\m52wake, \\.\m52wake. The IOCTL needs write access, which the
// default security of a device object gives only to SYSTEM and administrators (others may only read).
// IOCTL_M52WAKE_SET (in: ULONG flags, of ES_SYSTEM_REQUIRED | ES_DISPLAY_REQUIRED | ES_USER_PRESENT) -> PoSetSystemState.
#include <ntddk.h>

#define IOCTL_M52WAKE_SET ((ULONG)CTL_CODE(0x8000, 0x800, METHOD_BUFFERED, FILE_WRITE_ACCESS))
#define WAKE_FLAGS (ES_SYSTEM_REQUIRED | ES_DISPLAY_REQUIRED | ES_USER_PRESENT)

DRIVER_INITIALIZE DriverEntry;
DRIVER_UNLOAD WakeUnload;
_Dispatch_type_(IRP_MJ_CREATE) _Dispatch_type_(IRP_MJ_CLOSE) DRIVER_DISPATCH WakeOpenClose;
_Dispatch_type_(IRP_MJ_DEVICE_CONTROL) DRIVER_DISPATCH WakeControl;

static UNICODE_STRING gLink;

NTSTATUS WakeOpenClose(PDEVICE_OBJECT dev, PIRP irp)
{
    UNREFERENCED_PARAMETER(dev);
    irp->IoStatus.Status = STATUS_SUCCESS; irp->IoStatus.Information = 0;
    IoCompleteRequest(irp, IO_NO_INCREMENT);
    return STATUS_SUCCESS;
}

NTSTATUS WakeControl(PDEVICE_OBJECT dev, PIRP irp)
{
    PIO_STACK_LOCATION s = IoGetCurrentIrpStackLocation(irp);
    NTSTATUS st = STATUS_INVALID_DEVICE_REQUEST;
    ULONG flags;
    UNREFERENCED_PARAMETER(dev);
    if (s->Parameters.DeviceIoControl.IoControlCode == IOCTL_M52WAKE_SET) {
        if (s->Parameters.DeviceIoControl.InputBufferLength < sizeof(ULONG)) st = STATUS_BUFFER_TOO_SMALL;
        else {
            flags = *(ULONG*)irp->AssociatedIrp.SystemBuffer;
            if (!flags || (flags & ~(ULONG)WAKE_FLAGS)) st = STATUS_INVALID_PARAMETER;
            else { PoSetSystemState((EXECUTION_STATE)flags); st = STATUS_SUCCESS; }
        }
    }
    irp->IoStatus.Status = st; irp->IoStatus.Information = 0;
    IoCompleteRequest(irp, IO_NO_INCREMENT);
    return st;
}

VOID WakeUnload(PDRIVER_OBJECT drv)
{
    IoDeleteSymbolicLink(&gLink);
    if (drv->DeviceObject) IoDeleteDevice(drv->DeviceObject);
}

NTSTATUS DriverEntry(PDRIVER_OBJECT drv, PUNICODE_STRING reg)
{
    UNICODE_STRING name;
    PDEVICE_OBJECT dev;
    NTSTATUS st;
    UNREFERENCED_PARAMETER(reg);
    RtlInitUnicodeString(&name, L"\\Device\\m52wake");
    RtlInitUnicodeString(&gLink, L"\\DosDevices\\m52wake");
    st = IoCreateDevice(drv, 0, &name, FILE_DEVICE_UNKNOWN, FILE_DEVICE_SECURE_OPEN, FALSE, &dev);
    if (!NT_SUCCESS(st)) return st;
    st = IoCreateSymbolicLink(&gLink, &name);
    if (!NT_SUCCESS(st)) { IoDeleteDevice(dev); return st; }
    drv->MajorFunction[IRP_MJ_CREATE] = WakeOpenClose;
    drv->MajorFunction[IRP_MJ_CLOSE] = WakeOpenClose;
    drv->MajorFunction[IRP_MJ_DEVICE_CONTROL] = WakeControl;
    drv->DriverUnload = WakeUnload;
    dev->Flags &= ~DO_DEVICE_INITIALIZING;
    return STATUS_SUCCESS;
}
