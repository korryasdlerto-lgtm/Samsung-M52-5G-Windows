// Minimal fake kernel for test_amp.c (host test only). Structures follow the WDK layouts.
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <setjmp.h>
typedef uint32_t ULONG; typedef int32_t LONG, NTSTATUS; typedef uint16_t USHORT; typedef uint8_t UCHAR; typedef uint64_t ULONGLONG; typedef wchar_t WCHAR, *PWCHAR; typedef const wchar_t *PCWSTR; typedef void *HANDLE, *PVOID;
typedef struct { PCWSTR Buffer; } UNICODE_STRING, *PUNICODE_STRING; typedef union { struct { ULONG LowPart; LONG HighPart; }; int64_t QuadPart; } LARGE_INTEGER; typedef struct { int set; } KEVENT;
typedef struct { NTSTATUS Status; uintptr_t Information; } IO_STATUS_BLOCK; typedef struct { UNICODE_STRING *n; } OBJECT_ATTRIBUTES; struct drv; typedef struct drv { void (*DriverUnload)(struct drv *); } *PDRIVER_OBJECT; typedef NTSTATUS DRIVER_INITIALIZE(PDRIVER_OBJECT, PUNICODE_STRING);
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
enum { FALSE, TRUE, REG_BINARY = 3, REG_DWORD = 4, REG_QWORD = 11, NotificationEvent = 0, Executive = 0, KernelMode = 0, IO_NO_INCREMENT = 0, DPFLTR_IHVDRIVER_ID = 0, DPFLTR_ERROR_LEVEL = 0, OBJ_CASE_INSENSITIVE = 0, OBJ_KERNEL_HANDLE = 0, FILE_OPEN = 1, EVENT_ALL_ACCESS = 0,
  KEY_QUERY_VALUE = 0, KEY_CREATE_SUB_KEY = 0, KEY_SET_VALUE = 0, REG_OPTION_NON_VOLATILE = 0, THREAD_ALL_ACCESS = 0, SYNCHRONIZE = 0, GENERIC_READ = 0, GENERIC_WRITE = 0, KeyValuePartialInformation = 2, CmResourceTypeConnection = 132, CM_RESOURCE_CONNECTION_CLASS_SERIAL = 2, CM_RESOURCE_CONNECTION_TYPE_SERIAL_I2C = 1,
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
#define InitializeObjectAttributes(o, nm, a, rt, sd) ((void)(rt), (o)->n = (nm))
#define InterlockedExchange(p, v) (*(p) = (v))
#define DbgPrintEx(...) ((void)0)
#define KeInitializeEvent(e, t, s) ((e)->set = (s))
#define KeSetEvent(e, i, w) ((e)->set = 1)
#define KeWaitForSingleObject(e, a, b, c, t) ((void)(t), (void *)(e) == (void *)&g.Finished && !g.Finished.set ? STATUS_TIMEOUT : 0)
#define ObDereferenceObject(p) ((void)(p))
#define ZwFlushKey(h) ((void)(h))
#define ZwCreateKey(h, a, o, i, c, op, d) (*(h) = (void *)2, 0)
#define ZwCreateEvent(h, a, o, t, s) (*(h) = (void *)3, handles++, 0)
#define ObReferenceObjectByHandle(h, a, t, m, o, i) (*(o) = (void *)9, 0)
extern int handles; extern jmp_buf thread_end; extern void **PsThreadType;
#define PsTerminateSystemThread(s) longjmp(thread_end, 1)
static inline size_t RtlCompareMemory(const void *a, const void *b, size_t n) { size_t i = 0; while (i < n && ((const UCHAR *)a)[i] == ((const UCHAR *)b)[i]) i++; return i; }
void RtlInitUnicodeString(UNICODE_STRING *, PCWSTR); NTSTATUS ZwSetValueKey(HANDLE, UNICODE_STRING *, ULONG, ULONG, void *, ULONG); NTSTATUS ZwOpenKey(HANDLE *, ULONG, OBJECT_ATTRIBUTES *); void ZwClose(HANDLE);
NTSTATUS ZwQueryValueKey(HANDLE, UNICODE_STRING *, int, void *, ULONG, ULONG *); NTSTATUS ZwCreateFile(HANDLE *, ULONG, OBJECT_ATTRIBUTES *, IO_STATUS_BLOCK *, void *, ULONG, ULONG, ULONG, ULONG, void *, ULONG);
NTSTATUS ZwDeviceIoControlFile(HANDLE, HANDLE, void *, void *, IO_STATUS_BLOCK *, ULONG, void *, ULONG, void *, ULONG); NTSTATUS ZwWaitForSingleObject(HANDLE, int, LARGE_INTEGER *);
NTSTATUS PsCreateSystemThread(HANDLE *, ULONG, OBJECT_ATTRIBUTES *, void *, void *, void (*)(void *), void *);
