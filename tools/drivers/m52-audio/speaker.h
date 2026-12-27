// SPDX-License-Identifier: BSD-2-Clause
// Interface between the Windows audio part (wave.cpp) and the hardware part (speaker.c with mic.c and ear.c).
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
#define SPK_RATE     48000
#define SPK_FRAME    4                          // Windows side: 16 bit stereo, for playback and recording
#define SPK_FRAMES   480                        // one step: 10 ms
#define SPK_STEP     (SPK_FRAMES * SPK_FRAME)
#define SPK_EVENTS   4

typedef struct {
    UCHAR *Buf;                                 // ring shared with the Windows audio engine, size is a multiple of SPK_FRAME and at least two steps
    BOOLEAN Capture;                            // recording stream: the thread writes into the ring instead of reading it
    BOOLEAN Ear;                                // playback stream of the earpiece
    ULONG Size, Packet;                         // Packet: bytes between two notifications, 0 = none
    ULONGLONG Pos, Tick;                        // bytes taken (recording: written) so far; time of the last step
    BOOLEAN Running, Ticked, FadeIn;
    PKEVENT Event[SPK_EVENTS];
} SPK_STREAM;

// Size of the ring for a request of "want" bytes with "count" notifications per round, 0 = refused.
// With notifications a packet is a whole number of steps. Without them PortCls accepts only whole pages (otherwise STATUS_UNSUCCESSFUL).
static __inline ULONG SpkRingSize(ULONG count, ULONG want, ULONG *packet)
{
    ULONG part;
    *packet = 0;
    if (count > 2 || want < SPK_FRAME || want > SPK_RATE * SPK_FRAME * 2) return 0;
    if (!count) return (want + 4095) / 4096 * 4096;
    part = ((want + count - 1) / count + SPK_STEP - 1) / SPK_STEP * SPK_STEP;
    if (part * count < 2 * SPK_STEP) part = 2 * SPK_STEP / count;
    *packet = part;
    return part * count;
}

NTSTATUS SpkInit(PUNICODE_STRING reg);          // once, from DriverEntry
NTSTATUS SpkStart(LARGE_INTEGER connection);    // device started: number of the I2C connection of the amplifier
void SpkWant(BOOLEAN on);                       // sound is needed soon / no longer
void SpkWaitReady(ULONG ms);
void MicWant(BOOLEAN on);                       // the same for the microphones
void MicWaitReady(ULONG ms);
void EarWant(BOOLEAN on);                       // the same for the earpiece
void EarWaitReady(ULONG ms);
void SpkSleep(BOOLEAN sleep);                   // returns when the hardware is off
BOOLEAN SpkAttach(SPK_STREAM *s);               // one stream each for speaker, earpiece and microphones at a time
void SpkDetach(SPK_STREAM *s);
void SpkRun(SPK_STREAM *s, BOOLEAN run);
void SpkReset(SPK_STREAM *s);
BOOLEAN SpkEvent(SPK_STREAM *s, PKEVENT e, BOOLEAN add);
ULONGLONG SpkPosition(SPK_STREAM *s, ULONGLONG *taken);     // bytes played, bytes taken
#ifdef __cplusplus
}
#endif
