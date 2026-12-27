// Minimal fake kernel for test_speaker.c (host test only). Structures follow the WDK layouts.
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <setjmp.h>
typedef uint32_t ULONG, ACCESS_MASK; typedef int32_t LONG, NTSTATUS; typedef uint16_t USHORT; typedef uint8_t UCHAR, BOOLEAN, KIRQL; typedef uint64_t ULONGLONG; typedef int64_t LONGLONG;
typedef uintptr_t ULONG_PTR; typedef size_t SIZE_T; typedef wchar_t WCHAR, *PWSTR, *PWCHAR; typedef const wchar_t *PCWSTR; typedef void *HANDLE, *PVOID;
typedef struct { uint32_t a; uint16_t b, c; uint8_t d[8]; } GUID; typedef struct { PCWSTR Buffer; } UNICODE_STRING, *PUNICODE_STRING;
typedef union { struct { ULONG LowPart; LONG HighPart; }; LONGLONG QuadPart; } LARGE_INTEGER, PHYSICAL_ADDRESS;
typedef struct { USHORT Size, Version; void *Context, *Ref, *Deref; } INTERFACE; typedef struct { int set, sync; } KEVENT; typedef int KSPIN_LOCK;
typedef struct { NTSTATUS Status; uintptr_t Information; } IO_STATUS_BLOCK; typedef struct { UNICODE_STRING *n; } OBJECT_ATTRIBUTES;
typedef struct { UCHAR MinorFunction; struct { struct { const GUID *InterfaceType; USHORT Size, Version; INTERFACE *Interface; void *InterfaceSpecificData; } QueryInterface; } Parameters; } IO_STACK_LOCATION, *PIO_STACK_LOCATION;
typedef struct { IO_STATUS_BLOCK IoStatus; IO_STACK_LOCATION s; } IRP, *PIRP; typedef int *PFILE_OBJECT, *PDEVICE_OBJECT, *PDRIVER_OBJECT; typedef NTSTATUS DRIVER_INITIALIZE(PDRIVER_OBJECT, PUNICODE_STRING);
typedef struct { ULONG TitleIndex, Type, DataLength; UCHAR Data[1]; } KEY_VALUE_PARTIAL_INFORMATION;
#pragma pack(push, 4)
typedef struct { UCHAR Type, Share; USHORT Flags; union { struct { UCHAR Class, Type, Reserved1, Reserved2; ULONG IdLowPart, IdHighPart; } Connection; UCHAR raw[16]; } u; } CM_PARTIAL_RESOURCE_DESCRIPTOR;
typedef struct { USHORT Version, Revision; ULONG Count; CM_PARTIAL_RESOURCE_DESCRIPTOR PartialDescriptors[1]; } CM_PARTIAL_RESOURCE_LIST;
typedef struct { ULONG Count; struct { ULONG InterfaceType, BusNumber; CM_PARTIAL_RESOURCE_LIST PartialResourceList; } List[1]; } CM_RESOURCE_LIST;
#pragma pack(pop)
typedef struct { ULONG Version, QueryType; union { LARGE_INTEGER ConnectionId; } u; } RH_QUERY_CONNECTION_PROPERTIES_INPUT_BUFFER; typedef struct { ULONG Version, PropertiesLength; UCHAR ConnectionProperties[1]; } RH_QUERY_CONNECTION_PROPERTIES_OUTPUT_BUFFER;
#pragma pack(push, 1)
typedef struct { UCHAR Tag; USHORT Length; UCHAR RevisionId, ResourceSourceIndex, SerialBusType, GeneralFlags; USHORT TypeSpecificFlags; UCHAR TypeSpecificRevisionId; USHORT TypeDataLength; } PNP_SERIAL_BUS_DESCRIPTOR;
#pragma pack(pop)
typedef struct { int Direction; ULONG DelayInUs; void *Buffer; ULONG Cb; } SPB_TRANSFER_LIST_ENTRY; typedef struct { ULONG Size, TransferCount; SPB_TRANSFER_LIST_ENTRY Transfers[1]; } SPB_TRANSFER_LIST;
#define SPB_TRANSFER_LIST_INIT(l, n) ((l)->Size = sizeof(SPB_TRANSFER_LIST), (l)->TransferCount = (n))
#define SPB_TRANSFER_LIST_ENTRY_INIT_SIMPLE(d, t, b, c) ((SPB_TRANSFER_LIST_ENTRY){ d, t, b, c })
#define __declspec(x)
#define FIELD_OFFSET(t, f) offsetof(t, f)
#define RTL_NUMBER_OF(a) (sizeof(a) / sizeof((a)[0]))
#define UNREFERENCED_PARAMETER(x) (void)(x)
#define NT_SUCCESS(s) ((s) >= 0)
#define RtlCopyMemory memcpy
#define RtlZeroMemory(p, n) memset(p, 0, n)
#define RESOURCE_HUB_DEVICE_NAME L"\\Device\\RESOURCE_HUB"
#define RESOURCE_HUB_DEVICE_NAME_PREFIX RESOURCE_HUB_DEVICE_NAME L"\\"
#define C_ASSERT(x) _Static_assert(x, #x)
#define min(a, b) ((a) < (b) ? (a) : (b))
enum { FALSE, TRUE, REG_BINARY = 3, REG_DWORD = 4, NotificationEvent = 0, SynchronizationEvent = 1, Executive = 0, KernelMode = 0, IO_NO_INCREMENT = 0, DPFLTR_IHVDRIVER_ID = 0, DPFLTR_ERROR_LEVEL = 0, OBJ_CASE_INSENSITIVE = 0, OBJ_KERNEL_HANDLE = 0, FILE_OPEN = 1, EVENT_ALL_ACCESS = 0,
  FILE_READ_DATA = 1, FILE_WRITE_DATA = 2, IRP_MJ_PNP = 27, IRP_MN_QUERY_INTERFACE = 8, KEY_QUERY_VALUE = 0, KEY_CREATE_SUB_KEY = 0, KEY_SET_VALUE = 0, REG_OPTION_NON_VOLATILE = 0, THREAD_ALL_ACCESS = 0, GENERIC_READ = 0, GENERIC_WRITE = 0, KeyValuePartialInformation = 2, PAGE_READWRITE = 4, PAGE_NOCACHE = 0x200, PAGE_READONLY = 2, MmWriteCombined = 2, MM_ALLOCATE_FULLY_REQUIRED = 4, MM_ALLOCATE_PREFER_CONTIGUOUS = 0x10, HighPagePriority = 32, MdlMappingNoExecute = 0x40000000, _ARM64_BARRIER_SY = 15,
  CmResourceTypeConnection = 132, CM_RESOURCE_CONNECTION_CLASS_SERIAL = 2, CM_RESOURCE_CONNECTION_TYPE_SERIAL_I2C = 1,
  RH_QUERY_CONNECTION_PROPERTIES_INPUT_VERSION = 1, ConnectionIdType = 0, IOCTL_RH_QUERY_CONNECTION_PROPERTIES = 100, IOCTL_SPB_EXECUTE_SEQUENCE = 200, SERIAL_BUS_DESCRIPTOR = 0x8e, SERIAL_BUS_I2C_DESCRIPTOR_TYPE = 1, SpbTransferDirectionFromDevice = 1, SpbTransferDirectionToDevice = 2 };
#define STATUS_SUCCESS 0
#define STATUS_TIMEOUT 0x102
#define STATUS_PENDING 0x103
#define STATUS_IO_TIMEOUT ((NTSTATUS)0xC00000B5)
#define STATUS_NOT_FOUND ((NTSTATUS)0xC0000225)
#define STATUS_BUFFER_OVERFLOW ((NTSTATUS)0x80000005)
#define STATUS_INVALID_BUFFER_SIZE ((NTSTATUS)0xC0000206)
#define STATUS_OBJECT_TYPE_MISMATCH ((NTSTATUS)0xC0000024)
#define STATUS_DEVICE_DATA_ERROR ((NTSTATUS)0xC000009C)
#define STATUS_NOT_SUPPORTED ((NTSTATUS)0xC00000BB)
#define STATUS_NO_SUCH_DEVICE ((NTSTATUS)0xC000000E)
#define STATUS_INSUFFICIENT_RESOURCES ((NTSTATUS)0xC000009A)
#define STATUS_REVISION_MISMATCH ((NTSTATUS)0xC0000059)
#define InitializeObjectAttributes(o, nm, a, rt, sd) ((void)(rt), (o)->n = (nm))
#define InterlockedIncrement(p) (++*(p))
#define InterlockedDecrement(p) (--*(p))
#define InterlockedExchange(p, v) (*(p) = (v))
#define DbgPrintEx(...) ((void)0)
#define KeAcquireSpinLock(l, q) (*(q) = 0, ++*(l))
#define KeReleaseSpinLock(l, q) ((void)(q), --*(l))
#define KeInitializeSpinLock(l) (*(l) = 0)
#define KeInitializeEvent(e, t, s) ((e)->set = (s), (e)->sync = (t))
#define KeSetEvent(e, i, w) ((e)->set = 1)
void ExFreePool(void *);
#define ObDereferenceObject(p) (derefs++)
#define ZwFlushKey(h) ((void)(h))
#define ZwCreateKey(h, a, o, i, c, op, d) (*(h) = (void *)2, 0)
#define ZwCreateEvent(h, a, o, t, s) (*(h) = (void *)3, 0)
#define IoGetNextIrpStackLocation(i) (&(i)->s)
#define IoBuildSynchronousFsdRequest(a, d, b, c, e, f, g) (&fake_irp)
#define PsTerminateSystemThread(s) longjmp(thread_end, 1)
extern int derefs; extern IRP fake_irp; extern jmp_buf thread_end;
static inline size_t RtlCompareMemory(const void *a, const void *b, size_t n) { size_t i = 0; while (i < n && ((const UCHAR *)a)[i] == ((const UCHAR *)b)[i]) i++; return i; }
void RtlInitUnicodeString(UNICODE_STRING *, PCWSTR); NTSTATUS ZwSetValueKey(HANDLE, UNICODE_STRING *, ULONG, ULONG, void *, ULONG); NTSTATUS ZwOpenKey(HANDLE *, ULONG, OBJECT_ATTRIBUTES *); void ZwClose(HANDLE);
NTSTATUS ZwQueryValueKey(HANDLE, UNICODE_STRING *, int, void *, ULONG, ULONG *); NTSTATUS ZwCreateFile(HANDLE *, ULONG, OBJECT_ATTRIBUTES *, IO_STATUS_BLOCK *, void *, ULONG, ULONG, ULONG, ULONG, void *, ULONG);
NTSTATUS ZwDeviceIoControlFile(HANDLE, HANDLE, void *, void *, IO_STATUS_BLOCK *, ULONG, void *, ULONG, void *, ULONG); NTSTATUS ZwWaitForSingleObject(HANDLE, int, LARGE_INTEGER *);
NTSTATUS ZwWriteFile(HANDLE, HANDLE, void *, void *, IO_STATUS_BLOCK *, void *, ULONG, LARGE_INTEGER *, ULONG *); NTSTATUS KeDelayExecutionThread(int, int, LARGE_INTEGER *);
ULONGLONG KeQueryInterruptTime(void); NTSTATUS KeWaitForSingleObject(void *, int, int, int, LARGE_INTEGER *); NTSTATUS IoGetDeviceInterfaces(const GUID *, void *, ULONG, PWSTR *);
NTSTATUS IoGetDeviceObjectPointer(UNICODE_STRING *, ACCESS_MASK, PFILE_OBJECT *, PDEVICE_OBJECT *); NTSTATUS IoCallDriver(PDEVICE_OBJECT, PIRP); void *MmMapIoSpaceEx(PHYSICAL_ADDRESS, SIZE_T, ULONG); void MmUnmapIoSpace(void *, SIZE_T);
void KeStallExecutionProcessor(ULONG);
ULONG READ_REGISTER_ULONG(volatile ULONG *); void WRITE_REGISTER_ULONG(volatile ULONG *, ULONG); NTSTATUS PsCreateSystemThread(HANDLE *, ULONG, OBJECT_ATTRIBUTES *, void *, void *, void (*)(void *), void *);
typedef int *PMDL; void __dsb(int); PMDL MmAllocatePagesForMdlEx(PHYSICAL_ADDRESS, PHYSICAL_ADDRESS, PHYSICAL_ADDRESS, SIZE_T, int, ULONG); void *MmMapLockedPagesSpecifyCache(PMDL, int, int, void *, ULONG, ULONG); void MmUnmapLockedPages(void *, PMDL); void MmFreePagesFromMdl(PMDL);
#define STATUS_POWER_STATE_INVALID ((NTSTATUS)0xC00002D3)
#define STATUS_NO_MEMORY ((NTSTATUS)0xC0000017)
#define STATUS_DEVICE_BUSY ((NTSTATUS)0x80000011)
#define STATUS_INVALID_ADDRESS ((NTSTATUS)0xC0000141)
#define STATUS_DEVICE_CONFIGURATION_ERROR ((NTSTATUS)0xC0000182)
// --- additions for speaker.c
typedef KEVENT *PKEVENT; typedef int KMUTEX; typedef uint64_t ULONG64; typedef struct FAKE_TIMER *PEX_TIMER;
#define STATUS_DEVICE_NOT_READY ((NTSTATUS)0xC00000A3)
#define EX_TIMER_HIGH_RESOLUTION 4
#define LOW_REALTIME_PRIORITY 16
#define KeInitializeMutex(m, l) (*(m) = 0)
#define KeReleaseMutex(m, w) ((void)(m))
#define KeClearEvent(e) ((e)->set = 0)
#define KeGetCurrentThread() 0
#define KeSetPriorityThread(t, p) ((void)(t))
PEX_TIMER ExAllocateTimer(void (*)(PEX_TIMER, PVOID), void *, ULONG); BOOLEAN ExSetTimer(PEX_TIMER, LONGLONG, LONGLONG, void *); ULONGLONG KeQueryInterruptTimePrecise(ULONG64 *);
