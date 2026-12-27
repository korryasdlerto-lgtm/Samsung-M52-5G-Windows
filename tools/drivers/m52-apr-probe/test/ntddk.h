// Minimal fake kernel for test_probe.c (host test only).
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <setjmp.h>
typedef uint32_t ULONG, ACCESS_MASK; typedef int32_t LONG, NTSTATUS; typedef uint16_t USHORT; typedef uint8_t UCHAR, BOOLEAN, KIRQL; typedef uint64_t ULONGLONG;
typedef int64_t LONGLONG; typedef uintptr_t ULONG_PTR; typedef size_t SIZE_T; typedef wchar_t WCHAR, *PWSTR; typedef const wchar_t *PCWSTR; typedef void *HANDLE;
typedef struct { uint32_t a; uint16_t b, c; uint8_t d[8]; } GUID; typedef struct { USHORT Length, MaximumLength; PWSTR Buffer; } UNICODE_STRING, *PUNICODE_STRING;
typedef struct { USHORT Size, Version; void *Context, *Ref, *Deref; } INTERFACE; typedef union { LONGLONG QuadPart; } LARGE_INTEGER;
typedef struct { int set, sync; } KEVENT; typedef int KSPIN_LOCK; typedef struct { NTSTATUS Status; } IO_STATUS_BLOCK; typedef struct { UNICODE_STRING *n; HANDLE r; } OBJECT_ATTRIBUTES;
typedef struct { UCHAR MinorFunction; struct { struct { const GUID *InterfaceType; USHORT Size, Version; INTERFACE *Interface; void *InterfaceSpecificData; } QueryInterface; } Parameters; } IO_STACK_LOCATION, *PIO_STACK_LOCATION;
typedef struct { IO_STATUS_BLOCK IoStatus; IO_STACK_LOCATION s; } IRP, *PIRP; typedef int *PFILE_OBJECT, *PDEVICE_OBJECT, *PDRIVER_OBJECT; typedef NTSTATUS DRIVER_INITIALIZE(PDRIVER_OBJECT, PUNICODE_STRING);
#define C_ASSERT(x) _Static_assert(x, #x)
#define FIELD_OFFSET(t, f) offsetof(t, f)
#define UNREFERENCED_PARAMETER(x) (void)(x)
#define min(a, b) ((a) < (b) ? (a) : (b))
#define NT_SUCCESS(s) ((s) >= 0)
#define RtlCopyMemory memcpy
enum { TRUE = 1, FALSE = 0, REG_BINARY = 3, REG_DWORD = 4, IO_NO_INCREMENT = 0, Executive = 0, KernelMode = 0, NotificationEvent = 0, SynchronizationEvent = 1, DPFLTR_IHVDRIVER_ID = 0, DPFLTR_ERROR_LEVEL = 0,
  FILE_READ_DATA = 1, FILE_WRITE_DATA = 2, IRP_MJ_PNP = 27, IRP_MN_QUERY_INTERFACE = 8, OBJ_CASE_INSENSITIVE = 64, OBJ_KERNEL_HANDLE = 512, KEY_CREATE_SUB_KEY = 4, KEY_SET_VALUE = 2, REG_OPTION_NON_VOLATILE = 0, THREAD_ALL_ACCESS = 0 };
#define STATUS_SUCCESS 0
#define STATUS_PENDING 0x103
#define STATUS_NOT_SUPPORTED ((NTSTATUS)0xC00000BB)
#define STATUS_NO_SUCH_DEVICE ((NTSTATUS)0xC000000E)
#define STATUS_INSUFFICIENT_RESOURCES ((NTSTATUS)0xC000009A)
#define STATUS_REVISION_MISMATCH ((NTSTATUS)0xC0000059)
#define InitializeObjectAttributes(o, nm, a, rt, sd) ((o)->n = (nm), (o)->r = (rt))
#define InterlockedIncrement(p) (++*(p))
#define InterlockedDecrement(p) (--*(p))
#define InterlockedExchange(p, v) (*(p) = (v))
#define DbgPrintEx(...) ((void)0)
#define KeAcquireSpinLock(l, q) (*(q) = 0, ++*(l))
#define KeReleaseSpinLock(l, q) ((void)(q), --*(l))
#define KeInitializeSpinLock(l) (*(l) = 0)
#define KeInitializeEvent(e, t, s) ((e)->set = (s), (e)->sync = (t))
#define KeSetEvent(e, i, w) ((e)->set = 1)
#define ExFreePool(p) ((void)(p))
#define ObDereferenceObject(p) (derefs++)
#define ZwClose(h) ((void)(h))
#define ZwFlushKey(h) ((void)(h))
#define ZwOpenKey(h, a, o) (*(h) = (void *)1, 0)
#define ZwCreateKey(h, a, o, i, c, op, d) (*(h) = (void *)2, 0)
#define IoGetNextIrpStackLocation(i) (&(i)->s)
#define IoBuildSynchronousFsdRequest(a, d, b, c, e, f, g) (&fake_irp)
extern int derefs; extern IRP fake_irp; extern jmp_buf thread_end;
#define PsTerminateSystemThread(s) longjmp(thread_end, 1)
void RtlInitUnicodeString(UNICODE_STRING *, PCWSTR); NTSTATUS ZwSetValueKey(HANDLE, UNICODE_STRING *, ULONG, ULONG, void *, ULONG); ULONGLONG KeQueryInterruptTime(void);
NTSTATUS KeWaitForSingleObject(void *, int, int, int, LARGE_INTEGER *); NTSTATUS IoGetDeviceInterfaces(const GUID *, void *, ULONG, PWSTR *);
NTSTATUS IoGetDeviceObjectPointer(UNICODE_STRING *, ACCESS_MASK, PFILE_OBJECT *, PDEVICE_OBJECT *); NTSTATUS IoCallDriver(PDEVICE_OBJECT, PIRP);
NTSTATUS PsCreateSystemThread(HANDLE *, ULONG, OBJECT_ATTRIBUTES *, void *, void *, void (*)(void *), void *);
