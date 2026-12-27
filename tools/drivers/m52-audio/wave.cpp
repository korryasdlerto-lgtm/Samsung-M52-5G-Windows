// SPDX-License-Identifier: BSD-2-Clause
// Windows audio part of the M52 driver (PortCls, WaveRT): two playback devices (speaker, earpiece) and a recording device (both microphones:
// left bottom, right top), each 48 kHz, 16 bit, stereo. No volume control in hardware: Windows then uses its own software volume.
// All hardware work is in speaker.c, mic.c and ear.c.
#include <initguid.h>
#include <portcls.h>
#include <ksmedia.h>
#include "speaker.h"

#define TAG '25Ma'
static void *Alloc(size_t n) { return ExAllocatePool2(POOL_FLAG_NON_PAGED, n, TAG); }

// --- description of the two filters: wave (stream -> DAC -> bridge) and topology (bridge -> speaker)
static KSDATARANGE_AUDIO PcmRange = {
    { { sizeof(KSDATARANGE_AUDIO), 0, 0, 0, STATICGUIDOF(KSDATAFORMAT_TYPE_AUDIO), STATICGUIDOF(KSDATAFORMAT_SUBTYPE_PCM), STATICGUIDOF(KSDATAFORMAT_SPECIFIER_WAVEFORMATEX) } },
    2, 16, 16, SPK_RATE, SPK_RATE };
static KSDATARANGE BridgeRange = { { sizeof(KSDATARANGE), 0, 0, 0, STATICGUIDOF(KSDATAFORMAT_TYPE_AUDIO), STATICGUIDOF(KSDATAFORMAT_SUBTYPE_ANALOG), STATICGUIDOF(KSDATAFORMAT_SPECIFIER_NONE) } };
static PKSDATARANGE PcmRanges[] = { (PKSDATARANGE)&PcmRange }, BridgeRanges[] = { &BridgeRange };

enum { WAVE_STREAM, WAVE_BRIDGE };
enum { TOPO_BRIDGE, TOPO_SPEAKER };
static PCPIN_DESCRIPTOR WavePins[] = {
    { 1, 1, 0, NULL, { 0, NULL, 0, NULL, 1, PcmRanges, KSPIN_DATAFLOW_IN, KSPIN_COMMUNICATION_SINK, &KSCATEGORY_AUDIO, NULL, { 0 } } },
    { 0, 0, 0, NULL, { 0, NULL, 0, NULL, 1, BridgeRanges, KSPIN_DATAFLOW_OUT, KSPIN_COMMUNICATION_NONE, &KSCATEGORY_AUDIO, NULL, { 0 } } } };
static PCNODE_DESCRIPTOR WaveNodes[] = { { 0, NULL, &KSNODETYPE_DAC, NULL } };
static PCCONNECTION_DESCRIPTOR WaveLinks[] = { { PCFILTER_NODE, WAVE_STREAM, 0, 1 }, { 0, 0, PCFILTER_NODE, WAVE_BRIDGE } };
static PCFILTER_DESCRIPTOR WaveFilter = { 0, NULL, sizeof(PCPIN_DESCRIPTOR), 2, WavePins, sizeof(PCNODE_DESCRIPTOR), 1, WaveNodes, 2, WaveLinks, 0, NULL };

static PCPIN_DESCRIPTOR TopoPins[] = {
    { 0, 0, 0, NULL, { 0, NULL, 0, NULL, 1, BridgeRanges, KSPIN_DATAFLOW_IN, KSPIN_COMMUNICATION_NONE, &KSCATEGORY_AUDIO, NULL, { 0 } } },
    { 0, 0, 0, NULL, { 0, NULL, 0, NULL, 1, BridgeRanges, KSPIN_DATAFLOW_OUT, KSPIN_COMMUNICATION_NONE, &KSNODETYPE_SPEAKER, NULL, { 0 } } } };
static PCCONNECTION_DESCRIPTOR TopoLinks[] = { { PCFILTER_NODE, TOPO_BRIDGE, PCFILTER_NODE, TOPO_SPEAKER } };
static PCFILTER_DESCRIPTOR TopoFilter = { 0, NULL, sizeof(PCPIN_DESCRIPTOR), 2, TopoPins, sizeof(PCNODE_DESCRIPTOR), 0, NULL, 1, TopoLinks, 0, NULL };
// earpiece: the same wave filter, a topology whose output is a handset (form factor Handset in Windows)
static PCPIN_DESCRIPTOR EarTopoPins[] = {
    { 0, 0, 0, NULL, { 0, NULL, 0, NULL, 1, BridgeRanges, KSPIN_DATAFLOW_IN, KSPIN_COMMUNICATION_NONE, &KSCATEGORY_AUDIO, NULL, { 0 } } },
    { 0, 0, 0, NULL, { 0, NULL, 0, NULL, 1, BridgeRanges, KSPIN_DATAFLOW_OUT, KSPIN_COMMUNICATION_NONE, &KSNODETYPE_HANDSET, NULL, { 0 } } } };
static PCFILTER_DESCRIPTOR EarTopoFilter = { 0, NULL, sizeof(PCPIN_DESCRIPTOR), 2, EarTopoPins, sizeof(PCNODE_DESCRIPTOR), 0, NULL, 1, TopoLinks, 0, NULL };

// recording: microphone -> bridge (topology), bridge -> ADC -> stream (wave); own filters, so the speaker filters stay as they were
enum { MWAVE_BRIDGE, MWAVE_STREAM };
enum { MTOPO_MIC, MTOPO_BRIDGE };
static PCPIN_DESCRIPTOR MicWavePins[] = {
    { 0, 0, 0, NULL, { 0, NULL, 0, NULL, 1, BridgeRanges, KSPIN_DATAFLOW_IN, KSPIN_COMMUNICATION_NONE, &KSCATEGORY_AUDIO, NULL, { 0 } } },
    { 1, 1, 0, NULL, { 0, NULL, 0, NULL, 1, PcmRanges, KSPIN_DATAFLOW_OUT, KSPIN_COMMUNICATION_SINK, &KSCATEGORY_AUDIO, NULL, { 0 } } } };
static PCNODE_DESCRIPTOR MicWaveNodes[] = { { 0, NULL, &KSNODETYPE_ADC, NULL } };
static PCCONNECTION_DESCRIPTOR MicWaveLinks[] = { { PCFILTER_NODE, MWAVE_BRIDGE, 0, 1 }, { 0, 0, PCFILTER_NODE, MWAVE_STREAM } };
static PCFILTER_DESCRIPTOR MicWaveFilter = { 0, NULL, sizeof(PCPIN_DESCRIPTOR), 2, MicWavePins, sizeof(PCNODE_DESCRIPTOR), 1, MicWaveNodes, 2, MicWaveLinks, 0, NULL };
static PCPIN_DESCRIPTOR MicTopoPins[] = {
    { 0, 0, 0, NULL, { 0, NULL, 0, NULL, 1, BridgeRanges, KSPIN_DATAFLOW_IN, KSPIN_COMMUNICATION_NONE, &KSNODETYPE_MICROPHONE, NULL, { 0 } } },
    { 0, 0, 0, NULL, { 0, NULL, 0, NULL, 1, BridgeRanges, KSPIN_DATAFLOW_OUT, KSPIN_COMMUNICATION_NONE, &KSCATEGORY_AUDIO, NULL, { 0 } } } };
static PCCONNECTION_DESCRIPTOR MicTopoLinks[] = { { PCFILTER_NODE, MTOPO_MIC, PCFILTER_NODE, MTOPO_BRIDGE } };
static PCFILTER_DESCRIPTOR MicTopoFilter = { 0, NULL, sizeof(PCPIN_DESCRIPTOR), 2, MicTopoPins, sizeof(PCNODE_DESCRIPTOR), 0, NULL, 1, MicTopoLinks, 0, NULL };

static BOOLEAN FormatOk(PKSDATAFORMAT f)
{
    if (!f || f->FormatSize < sizeof(KSDATAFORMAT_WAVEFORMATEX) || !IsEqualGUIDAligned(f->MajorFormat, KSDATAFORMAT_TYPE_AUDIO)
        || !IsEqualGUIDAligned(f->SubFormat, KSDATAFORMAT_SUBTYPE_PCM) || !IsEqualGUIDAligned(f->Specifier, KSDATAFORMAT_SPECIFIER_WAVEFORMATEX)) return FALSE;
    const WAVEFORMATEX *w = &((PKSDATAFORMAT_WAVEFORMATEX)f)->WaveFormatEx;
    if (w->wFormatTag == WAVE_FORMAT_EXTENSIBLE) {
        const WAVEFORMATEXTENSIBLE *x = (const WAVEFORMATEXTENSIBLE *)w;
        if (f->FormatSize < sizeof(KSDATAFORMAT) + sizeof *x || w->cbSize < sizeof *x - sizeof *w || x->Samples.wValidBitsPerSample != 16
            || !IsEqualGUID(x->SubFormat, KSDATAFORMAT_SUBTYPE_PCM)) return FALSE;
    } else if (w->wFormatTag != WAVE_FORMAT_PCM) return FALSE;
    return w->nChannels == 2 && w->nSamplesPerSec == SPK_RATE && w->wBitsPerSample == 16 && w->nBlockAlign == SPK_FRAME;
}

#define COUNTED \
    LONG Ref; \
    STDMETHODIMP_(ULONG) AddRef() { return (ULONG)InterlockedIncrement(&Ref); } \
    STDMETHODIMP_(ULONG) Release() { LONG n = InterlockedDecrement(&Ref); if (!n) Destroy(); return (ULONG)n; }

// --- one playback or recording stream
class Stream final : public IMiniportWaveRTStreamNotification {
public:
    COUNTED
    PPORTWAVERTSTREAM Port; PMDL Mdl; KSSTATE State; BOOLEAN Wanted; SPK_STREAM S;

    static void *operator new(size_t, void *p) noexcept { return p; }
    static void operator delete(void *, void *) noexcept {}
    static void operator delete(void *) noexcept {}
    Stream(PPORTWAVERTSTREAM port, BOOLEAN capture, BOOLEAN ear) : Ref(1), Port(port), Mdl(NULL), State(KSSTATE_STOP), Wanted(FALSE)
        { RtlZeroMemory(&S, sizeof S); S.Capture = capture; S.Ear = ear; Port->AddRef(); }
    void Want(BOOLEAN on) { if (S.Capture) MicWant(on); else if (S.Ear) EarWant(on); else SpkWant(on); }
    void WaitReady(ULONG ms) { if (S.Capture) MicWaitReady(ms); else if (S.Ear) EarWaitReady(ms); else SpkWaitReady(ms); }
    void Destroy()
    {
        SpkDetach(&S);
        if (Wanted) Want(FALSE);
        FreeRing();
        Port->Release();
        ExFreePoolWithTag(this, TAG);
    }
    void FreeRing()
    {
        SpkRun(&S, FALSE);                      // when this returns, the thread no longer reads the ring
        if (S.Buf) Port->UnmapAllocatedPages(S.Buf, Mdl);
        if (Mdl) Port->FreePagesFromMdl(Mdl);
        S.Buf = NULL; S.Size = S.Packet = 0; Mdl = NULL;
    }
    STDMETHODIMP_(NTSTATUS) QueryInterface(REFIID id, PVOID *out)
    {
        if (!IsEqualGUIDAligned(id, IID_IUnknown) && !IsEqualGUIDAligned(id, IID_IMiniportWaveRTStream) && !IsEqualGUIDAligned(id, IID_IMiniportWaveRTStreamNotification)) {
            *out = NULL; return STATUS_INVALID_PARAMETER;
        }
        *out = static_cast<IMiniportWaveRTStreamNotification *>(this); AddRef();
        return STATUS_SUCCESS;
    }
    STDMETHODIMP_(NTSTATUS) SetFormat(PKSDATAFORMAT f) { return FormatOk(f) ? STATUS_SUCCESS : STATUS_NOT_SUPPORTED; }
    STDMETHODIMP_(NTSTATUS) SetState(KSSTATE n)
    {
        if (n != KSSTATE_RUN) SpkRun(&S, FALSE);
        if (n == KSSTATE_STOP) {
            SpkReset(&S);
            if (Wanted) Want(FALSE);
            Wanted = FALSE;
        } else if (!Wanted) { Wanted = TRUE; Want(TRUE); }
        if (State < KSSTATE_PAUSE && n >= KSSTATE_PAUSE) WaitReady(1500);    // without hardware the stream runs all the same, only silently
        if (n == KSSTATE_RUN) SpkRun(&S, TRUE);
        State = n;
        return STATUS_SUCCESS;
    }
    STDMETHODIMP_(NTSTATUS) GetPosition(PKSAUDIO_POSITION p)
    {
        ULONGLONG taken, played = SpkPosition(&S, &taken);     // recording: both are the end of what has been written
        p->PlayOffset = S.Size ? played % S.Size : 0;
        p->WriteOffset = S.Size ? taken % S.Size : 0;
        return STATUS_SUCCESS;
    }
    STDMETHODIMP_(NTSTATUS) AllocateBufferWithNotification(ULONG count, ULONG want, PMDL *mdl, ULONG *size, ULONG *offset, MEMORY_CACHING_TYPE *cache)
    {
        PHYSICAL_ADDRESS high; ULONG part, total = SpkRingSize(count, want, &part); PMDL m; PVOID p;
        if (Mdl) return STATUS_DEVICE_BUSY;
        if (!total) return STATUS_INVALID_PARAMETER;
        high.QuadPart = MAXLONGLONG;
        m = Port->AllocatePagesForMdl(high, total);
        if (!m) return STATUS_INSUFFICIENT_RESOURCES;
        if (MmGetMdlByteCount(m) < total || !(p = Port->MapAllocatedPages(m, MmCached))) { Port->FreePagesFromMdl(m); return STATUS_INSUFFICIENT_RESOURCES; }
        RtlZeroMemory(p, total);
        Mdl = m; S.Size = total; S.Packet = part; S.Buf = (UCHAR *)p;
        *mdl = m; *size = total; *offset = 0; *cache = MmCached;
        return STATUS_SUCCESS;
    }
    STDMETHODIMP_(VOID) FreeBufferWithNotification(PMDL, ULONG) { FreeRing(); }
    STDMETHODIMP_(NTSTATUS) AllocateAudioBuffer(ULONG want, PMDL *mdl, ULONG *size, ULONG *offset, MEMORY_CACHING_TYPE *cache) { return AllocateBufferWithNotification(0, want, mdl, size, offset, cache); }
    STDMETHODIMP_(VOID) FreeAudioBuffer(PMDL, ULONG) { FreeRing(); }
    STDMETHODIMP_(NTSTATUS) RegisterNotificationEvent(PKEVENT e) { return SpkEvent(&S, e, TRUE) ? STATUS_SUCCESS : STATUS_INSUFFICIENT_RESOURCES; }
    STDMETHODIMP_(NTSTATUS) UnregisterNotificationEvent(PKEVENT e) { return SpkEvent(&S, e, FALSE) ? STATUS_SUCCESS : STATUS_NOT_FOUND; }
    // The real delay is about 60 to 90 ms (queue and ADSP). Windows refused a stream that reported 90 ms (AUDCLNT_E_BUFFER_SIZE_ERROR), so nothing is reported.
    STDMETHODIMP_(VOID) GetHWLatency(KSRTAUDIO_HWLATENCY *l) { l->FifoSize = 0; l->ChipsetDelay = 0; l->CodecDelay = 0; }
    STDMETHODIMP_(NTSTATUS) GetPositionRegister(KSRTAUDIO_HWREGISTER *) { return STATUS_NOT_IMPLEMENTED; }
    STDMETHODIMP_(NTSTATUS) GetClockRegister(KSRTAUDIO_HWREGISTER *) { return STATUS_NOT_IMPLEMENTED; }
};

// --- static objects: they live as long as the driver, which is never unloaded
#define STATIC_OBJECT \
    STDMETHODIMP_(ULONG) AddRef() { return 2; } \
    STDMETHODIMP_(ULONG) Release() { return 1; }
class Wave final : public IMiniportWaveRT {
public:
    PPCFILTER_DESCRIPTOR Filter; ULONG Pin; BOOLEAN Capture, Ear;
    STATIC_OBJECT
    STDMETHODIMP_(NTSTATUS) GetDescription(PPCFILTER_DESCRIPTOR *d) { *d = Filter; return STATUS_SUCCESS; }
    STDMETHODIMP_(NTSTATUS) DataRangeIntersection(ULONG, PKSDATARANGE, PKSDATARANGE, ULONG, PVOID, PULONG) { return STATUS_NOT_IMPLEMENTED; }
    STDMETHODIMP_(NTSTATUS) QueryInterface(REFIID id, PVOID *out)
    {
        if (!IsEqualGUIDAligned(id, IID_IUnknown) && !IsEqualGUIDAligned(id, IID_IMiniport) && !IsEqualGUIDAligned(id, IID_IMiniportWaveRT)) { *out = NULL; return STATUS_INVALID_PARAMETER; }
        *out = static_cast<IMiniportWaveRT *>(this);
        return STATUS_SUCCESS;
    }
    STDMETHODIMP_(NTSTATUS) Init(PUNKNOWN, PRESOURCELIST, PPORTWAVERT) { return STATUS_SUCCESS; }
    STDMETHODIMP_(NTSTATUS) NewStream(PMINIPORTWAVERTSTREAM *out, PPORTWAVERTSTREAM port, ULONG pin, BOOLEAN capture, PKSDATAFORMAT f)
    {
        *out = NULL;
        if (pin != Pin || capture != Capture) return STATUS_INVALID_PARAMETER;
        if (!FormatOk(f)) return STATUS_NOT_SUPPORTED;
        void *p = Alloc(sizeof(Stream));
        if (!p) return STATUS_INSUFFICIENT_RESOURCES;
        Stream *s = new (p) Stream(port, capture, Ear);
        if (!SpkAttach(&s->S)) { s->Release(); return STATUS_DEVICE_BUSY; }
        *out = s;
        return STATUS_SUCCESS;
    }
    STDMETHODIMP_(NTSTATUS) GetDeviceDescription(PDEVICE_DESCRIPTION d)     // only for the ring that Windows fills; no hardware reads it
    {
        RtlZeroMemory(d, sizeof *d);
        d->Master = d->ScatterGather = d->Dma32BitAddresses = TRUE; d->InterfaceType = PCIBus; d->MaximumLength = 0xFFFFFFFF;
        return STATUS_SUCCESS;
    }
};
class Topology final : public IMiniportTopology {
public:
    PPCFILTER_DESCRIPTOR Filter;
    STATIC_OBJECT
    STDMETHODIMP_(NTSTATUS) GetDescription(PPCFILTER_DESCRIPTOR *d) { *d = Filter; return STATUS_SUCCESS; }
    STDMETHODIMP_(NTSTATUS) DataRangeIntersection(ULONG, PKSDATARANGE, PKSDATARANGE, ULONG, PVOID, PULONG) { return STATUS_NOT_IMPLEMENTED; }
    STDMETHODIMP_(NTSTATUS) QueryInterface(REFIID id, PVOID *out)
    {
        if (!IsEqualGUIDAligned(id, IID_IUnknown) && !IsEqualGUIDAligned(id, IID_IMiniport) && !IsEqualGUIDAligned(id, IID_IMiniportTopology)) { *out = NULL; return STATUS_INVALID_PARAMETER; }
        *out = static_cast<IMiniportTopology *>(this);
        return STATUS_SUCCESS;
    }
    STDMETHODIMP_(NTSTATUS) Init(PUNKNOWN, PRESOURCELIST, PPORTTOPOLOGY) { return STATUS_SUCCESS; }
};
class Power final : public IAdapterPowerManagement {
public:
    STATIC_OBJECT
    STDMETHODIMP_(NTSTATUS) QueryInterface(REFIID id, PVOID *out)
    {
        if (!IsEqualGUIDAligned(id, IID_IUnknown) && !IsEqualGUIDAligned(id, IID_IAdapterPowerManagement)) { *out = NULL; return STATUS_INVALID_PARAMETER; }
        *out = static_cast<IAdapterPowerManagement *>(this);
        return STATUS_SUCCESS;
    }
    STDMETHODIMP_(void) PowerChangeState(POWER_STATE n) { SpkSleep(n.DeviceState != PowerDeviceD0); }
    STDMETHODIMP_(NTSTATUS) QueryPowerChangeState(POWER_STATE) { return STATUS_SUCCESS; }
    STDMETHODIMP_(NTSTATUS) QueryDeviceCapabilities(PDEVICE_CAPABILITIES) { return STATUS_SUCCESS; }
};
static Wave TheWave, TheMicWave, TheEarWave;   // which filter each one is: set in StartDevice (no constructors run in a driver)
static Topology TheTopology, TheMicTopology, TheEarTopology;
static Power ThePower;

static NTSTATUS AddFilter(PDEVICE_OBJECT dev, PIRP irp, PRESOURCELIST res, REFCLSID cls, PUNKNOWN miniport, PCWSTR name, PUNKNOWN *out)
{
    PPORT port; NTSTATUS s = PcNewPort(&port, cls);
    if (!NT_SUCCESS(s)) return s;
    s = port->Init(dev, irp, miniport, NULL, res);
    if (NT_SUCCESS(s)) s = PcRegisterSubdevice(dev, const_cast<PWSTR>(name), port);
    if (NT_SUCCESS(s)) s = port->QueryInterface(IID_IUnknown, (PVOID *)out);
    port->Release();
    return s;
}
static NTSTATUS NTAPI StartDevice(PDEVICE_OBJECT dev, PIRP irp, PRESOURCELIST res)
{
    PUNKNOWN wave = NULL, topo = NULL, mwave = NULL, mtopo = NULL, ewave = NULL, etopo = NULL; NTSTATUS s; LARGE_INTEGER id; PCM_PARTIAL_RESOURCE_DESCRIPTOR d = NULL;
    for (ULONG i = 0; res && (d = res->FindTranslatedEntry(CmResourceTypeConnection, i)) != NULL; i++)
        if (d->u.Connection.Class == CM_RESOURCE_CONNECTION_CLASS_SERIAL && d->u.Connection.Type == CM_RESOURCE_CONNECTION_TYPE_SERIAL_I2C) break;
    if (!d) return STATUS_DEVICE_CONFIGURATION_ERROR;
    id.LowPart = d->u.Connection.IdLowPart; id.HighPart = (LONG)d->u.Connection.IdHighPart;
    TheWave.Filter = &WaveFilter; TheWave.Pin = WAVE_STREAM; TheWave.Capture = FALSE; TheWave.Ear = FALSE; TheTopology.Filter = &TopoFilter;
    TheMicWave.Filter = &MicWaveFilter; TheMicWave.Pin = MWAVE_STREAM; TheMicWave.Capture = TRUE; TheMicWave.Ear = FALSE; TheMicTopology.Filter = &MicTopoFilter;
    TheEarWave.Filter = &WaveFilter; TheEarWave.Pin = WAVE_STREAM; TheEarWave.Capture = FALSE; TheEarWave.Ear = TRUE; TheEarTopology.Filter = &EarTopoFilter;
    s = SpkStart(id);
    if (NT_SUCCESS(s)) s = AddFilter(dev, irp, res, CLSID_PortTopology, &TheTopology, L"Topology", &topo);
    if (NT_SUCCESS(s)) s = AddFilter(dev, irp, res, CLSID_PortWaveRT, &TheWave, L"Wave", &wave);
    if (NT_SUCCESS(s)) s = PcRegisterPhysicalConnection(dev, wave, WAVE_BRIDGE, topo, TOPO_BRIDGE);
    if (NT_SUCCESS(s)) s = AddFilter(dev, irp, res, CLSID_PortTopology, &TheMicTopology, L"TopologyMic", &mtopo);
    if (NT_SUCCESS(s)) s = AddFilter(dev, irp, res, CLSID_PortWaveRT, &TheMicWave, L"WaveMic", &mwave);
    if (NT_SUCCESS(s)) s = PcRegisterPhysicalConnection(dev, mtopo, MTOPO_BRIDGE, mwave, MWAVE_BRIDGE);
    if (NT_SUCCESS(s)) s = AddFilter(dev, irp, res, CLSID_PortTopology, &TheEarTopology, L"TopologyEar", &etopo);
    if (NT_SUCCESS(s)) s = AddFilter(dev, irp, res, CLSID_PortWaveRT, &TheEarWave, L"WaveEar", &ewave);
    if (NT_SUCCESS(s)) s = PcRegisterPhysicalConnection(dev, ewave, WAVE_BRIDGE, etopo, TOPO_BRIDGE);
    if (NT_SUCCESS(s)) s = PcRegisterAdapterPowerManagement(&ThePower, dev);
    if (NT_SUCCESS(s)) SpkSleep(FALSE);
    if (wave) wave->Release();
    if (topo) topo->Release();
    if (mwave) mwave->Release();
    if (mtopo) mtopo->Release();
    if (ewave) ewave->Release();
    if (etopo) etopo->Release();
    return s;
}
static NTSTATUS NTAPI AddDevice(PDRIVER_OBJECT drv, PDEVICE_OBJECT pdo) { return PcAddAdapterDevice(drv, pdo, StartDevice, 6, 0); }

extern "C" DRIVER_INITIALIZE DriverEntry;
extern "C" NTSTATUS DriverEntry(PDRIVER_OBJECT drv, PUNICODE_STRING reg)
{
    NTSTATUS s = PcInitializeAdapterDriver(drv, reg, AddDevice);
    if (NT_SUCCESS(s)) s = SpkInit(reg);
    drv->DriverUnload = NULL;                   // the thread and the ADSP channel stay until the restart
    return s;
}
