// 64 MP photo, version 5: the pixels are moved by the kernel driver (avs64-v3.c), because the raw frame of a photo is in a buffer that only the kernel driver has.
// Here only the order is kept: the BPS job (CSLSubmit) of a 64 MP photo is sent by our own thread after ProcessRDI of its request;
// the kernel driver reports that frame only after it has moved the pixels. The ISP driver starts the BPS when both the job and the frame are there, in any order.
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32; typedef unsigned long long u64;
struct job { u64 id, a0, a1, a2, a3; };
extern volatile u64 last_rdi; extern struct job job; extern volatile u32 busy;     // zero tail of .data
extern u32 CSLSubmit(u64, u64, u64, u64); extern u32 thr(void *);
extern void (*const iat_Sleep)(u32); extern void *(*const iat_CreateThread)(void *, u64, u32 (*)(void *), void *, u32, u32 *);
extern void *(*const iat_CreateFileW)(const u16 *, u32, u32, void *, u32, u32, void *); extern int (*const iat_WriteFile)(void *, const void *, u32, u32 *, void *); extern int (*const iat_CloseHandle)(void *);
static u64 now(void){ u64 t; __asm__ volatile("isb\n mrs %0, cntvct_el0" : "=r"(t)); return t; }
// Trace of the last 64 MP photo, m52raw6e.bin: 8 numbers
static const u16 name[] = {'C',':','\\','m','5','2','p','h','o','n','e','\\','c','a','m','\\','r','a','w','\\','m','5','2','r','a','w','6','e','.','b','i','n',0};
__attribute__((externally_visible)) u32 thread64(struct job *g){
    struct job j = *g; u64 st[8]; u32 n = 0, o; __asm__ volatile("dmb ish"); busy = 0;
    st[0] = 0x3536; st[1] = j.id; st[2] = last_rdi; st[3] = now();
    while (last_rdi - j.id >= 16 && n < 600) { iat_Sleep(5); n++; }          // this request or up to 15 later ones; at most 3 s
    st[4] = (u64)n << 32 | (u32)last_rdi; st[5] = now() - st[3]; st[6] = CSLSubmit(j.a0, j.a1, j.a2, j.a3); __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(st[7]));
    void *f = iat_CreateFileW(name, 0x40000000, 1, 0, 2, 0x80, 0); if (f != (void *)-1) { iat_WriteFile(f, st, sizeof st, &o, 0); iat_CloseHandle(f); }
    return 0;
}
__attribute__((externally_visible)) u32 submit64(u64 a0, u64 a1, u64 a2, u64 a3, u64 id, u64 wait){
    if (wait && !busy) {
        busy = 1; job = (struct job){id, a0, a1, a2, a3}; __asm__ volatile("dmb ish");
        void *t = iat_CreateThread(0, 0, thr, &job, 0, 0); if (t) { iat_CloseHandle(t); return 0; }
        busy = 0;
    }
    return CSLSubmit(a0, a1, a2, a3);
}
