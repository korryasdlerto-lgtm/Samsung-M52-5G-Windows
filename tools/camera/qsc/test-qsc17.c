// Runs the real code of the signed library (v16 and v17) and of the front sensor driver v2 without a phone.
// usage: test-qsc17 <v16.dll> <v17.dll> <front.sys> <lists.txt: "L count name", then "reg regsize valsize value delay">
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <sys/mman.h>
typedef uint32_t u32; typedef uint64_t u64; typedef uint8_t u8;
typedef struct { u32 has; u32 p; uint16_t slave; uint16_t p2; u32 reg; u32 cnt; u32 p3; u32 *val; u32 at, dt, op, p4, p5, delay; } R;
_Static_assert(sizeof(R) == 0x38 && __builtin_offsetof(R, reg) == 0xc && __builtin_offsetof(R, val) == 0x18 && __builtin_offsetof(R, at) == 0x20 && __builtin_offsetof(R, delay) == 0x34, "layout");
static struct { u32 r, v, at, dt; } w[20000]; static int nw;
static u64 wr(u32 r, u32 v){ if (nw < 20000){ w[nw].r = r & 0xffff; w[nw].v = v & 0xffff; w[nw].at = *(u8 *)0x1400167be; w[nw].dt = *(u8 *)0x1400167bb; nw++; } return 1; }
static u64 zero(void){ return 0; } static u64 one(void){ return 1; }
static void jump(u64 va, void *f){ ((u32 *)va)[0] = 0x58000050; ((u32 *)va)[1] = 0xd61f0200; *(u64 *)(va + 8) = (u64)f; }
static u8 *load(const char *n, u64 base, u32 size){ FILE *h = fopen(n, "rb"); fseek(h, 0, 2); long l = ftell(h); rewind(h); u8 *f = malloc(l); if (fread(f, 1, l, h) != (size_t)l) exit(2); fclose(h);
    if (mmap((void *)base, size, 7, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) != (void *)base) exit(2);
    u32 pe = *(u32 *)(f + 0x3c); int ns = *(uint16_t *)(f + pe + 6); u8 *s = f + pe + 24 + *(uint16_t *)(f + pe + 20);
    for (int i = 0; i < ns; i++, s += 40){ u32 vs = *(u32 *)(s + 8), va = *(u32 *)(s + 12), rs = *(u32 *)(s + 16), ro = *(u32 *)(s + 20); memcpy((void *)(base + va), f + ro, rs < vs ? rs : vs); if (!memcmp(s, ".data", 5)) printf("%s: .data ends at %x\n", strrchr(n, '/') + 1, va + vs); }
    return f; }
static u32 size(R *r, u32 n){ u32 i = 0; return ((u32 (*)(u32, R *, u32 *))0x180573180)(n, r, &i); }
static u32 make(u8 *b, R *r, u32 n){ return ((u32 (*)(u8 *, u32, R *, u32, u32))0x180573368)(b, n, r, 0, 1); }
static void send(u8 *b, u32 n){ static u8 cx[64]; static u64 pkt[2]; *(u32 *)cx = 2; cx[4] = 0x34; *(u32 *)(cx + 8) = 1000; pkt[0] = (u64)b; pkt[1] = n; nw = 0; ((u32 (*)(void *, void *))0x140007f88)(cx, pkt); }
static void eeprom(u8 *raw, u32 n){ static u64 e[0x100]; static u8 drv[64]; *(uint16_t *)(drv + 0x20) = 0xa2; e[2] = (u64)drv; e[0x378 / 8] = (u64)raw; *(u32 *)((u8 *)e + 0x380) = n;
    register void *x20 asm("x20") = e; register u64 x16 asm("x16") = 0x180568f64; asm volatile("blr x16" : "+r"(x16) : "r"(x20) : "x0","x1","x8","x9","x10","x11","x12","x13","x14","x15","x17","x30","cc","memory"); }
#define VALID (*(u32 *)0x18133e940)
typedef struct { R *r; u32 n; char f[64]; u8 *old; u32 os; } L; static L l[2000]; static int nl;
int main(int c, char **v){ int bad = 0; if (c < 5) return 2; u8 t[1561];
    FILE *h = fopen(v[4], "r"); u32 n; char nm[64]; while (fscanf(h, " L %u %63s", &n, nm) == 2){ L *x = l + nl++; x->n = n; strcpy(x->f, nm); x->r = calloc(n, sizeof(R)); for (u32 i = 0; i < n; i++){ R *r = x->r + i; r->val = calloc(1, 4); r->cnt = 1; if (fscanf(h, "%u %u %u %u %u", &r->reg, &r->at, &r->dt, r->val, &r->delay) != 5) return 2; } }
    load(v[1], 0x180000000, 0x1380000); static u8 b[1 << 17];
    for (int i = 0; i < nl; i++){ memset(b, 0xee, sizeof b); l[i].os = size(l[i].r, l[i].n); if (make(b, l[i].r, l[i].n)) bad++; l[i].old = malloc(l[i].os + 16); memcpy(l[i].old, b, l[i].os + 16); }
    load(v[2], 0x180000000, 0x1380000); *(u32 *)0x180569260 = 0xd65f03c0;
    load(v[3], 0x140000000, 0x60000); for (u64 a = 0x140013000; a < 0x140013400; a += 8) *(u64 *)a = (u64)zero;
    jump(0x14000a7b8, wr); jump(0x14000b248, one); jump(0x14000b2b0, one); jump(0x140003af0, zero); __builtin___clear_cache((char *)0x140000000, (char *)0x140060000); __builtin___clear_cache((char *)0x180000000, (char *)0x181380000);
    srand(616); for (int i = 0; i < 1561; i++) t[i] = rand() >> 7; u8 flat[1560]; 
    memset(flat, 0xff, 1560); eeprom(flat, 1560); bad += VALID != 0; memset(flat, 0, 1560); eeprom(flat, 1560); bad += VALID != 0; eeprom(t, 1559); eeprom(t, 1800); eeprom(0, 1560); eeprom(t, 0); bad += VALID != 0; printf("bad tables refused: %s\n", bad ? "NO" : "yes");
    for (int ok = 0; ok < 2; ok++){ if (ok){ eeprom(t, 1560); bad += VALID != 1 || memcmp((void *)0x18133e950, t, 1560); }
      int hit = 0, same = 0; for (int i = 0; i < nl; i++){ L *x = l + i; memset(b, 0xee, sizeof b); u32 s = size(x->r, x->n); if (make(b, x->r, x->n)) bad++;
        if (s == x->os){ int d = memcmp(b, x->old, s + 16); bad += !!d; same += !d; continue; }
        hit++; int q = s != x->os + 6248 || memcmp(b, x->old, x->os) || b[s] != 0xee || b[s - 1] == 0xee; send(b, s); q |= nw != (int)x->n + 780;
        for (u32 k = 0; k < x->n && !q; k++) q |= w[k].r != x->r[k].reg || w[k].v != *x->r[k].val || w[k].dt != 1;
        for (int k = 0; k < 780 && !q; k++){ int j = x->n + k; q |= w[j].at != 2 || (ok ? w[j].dt != 2 || w[j].r != 0xc500u + 2 * k || w[j].v != (u32)(t[2 * k] << 8 | t[2 * k + 1]) : w[j].dt != 1 || w[j].r != 0x4035 || w[j].v != 0xcc); }
        bad += q; printf("table %s: %s, list of %u -> %d writes, %u bytes, %s\n", ok ? "present" : "absent ", x->f, x->n, nw, s, q ? "BAD" : "ok"); }
      printf("changed lists %d, unchanged %d of %d\n", hit, same, nl); bad += hit != 2; }
    for (int i = 0; i < nl; i++) if (strstr(l[i].f, "imx616v3") && l[i].r[l[i].n - 1].reg == 0x4035 && *l[i].r[l[i].n - 1].val == 0xcc){ R *a = calloc(l[i].n + 1, sizeof(R)); memcpy(a, l[i].r, l[i].n * sizeof(R)); a[l[i].n] = l[i].r[0];   // a register after the table gets its own header
        memset(b, 0xee, sizeof b); u32 s = size(a, l[i].n + 1); make(b, a, l[i].n + 1); send(b, s); bad += b[s] != 0xee || nw != (int)l[i].n + 781 || w[nw - 1].r != 0x112 || w[nw - 1].v != 10 || w[nw - 1].dt != 1; }
    printf("%s, %d bad\n", bad ? "BAD" : "ok", bad); return !!bad; }
