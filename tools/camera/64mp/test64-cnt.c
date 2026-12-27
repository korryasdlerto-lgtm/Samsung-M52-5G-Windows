// cnt64 of the v2 DLL: usage test64-cnt <dll>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <sys/mman.h>
int main(int c, char **v){ FILE *f = fopen(v[1], "rb"); if (c < 2 || !f) return 2; uint32_t *p = mmap((void *)0x180619000, 0x1000, 7, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0); fseek(f, 0x618400, 0); if (fread(p, 1, 0x1000, f) != 0x1000) return 3; __builtin___clear_cache((char *)p, (char *)p + 0x1000);
    uint32_t bl; fseek(f, 0x14d518 - 0x1000 + 0x400, 0); if (fread(&bl, 4, 1, f) != 1) return 4; uint64_t t = 0x18014d518 + ((int32_t)(bl << 6) >> 4); static uint8_t port[0x400]; int bad = t != 0x180619930; uint32_t W[] = {9248, 4624, 4000, 4208, 8191, 8192, 0};
    for (int i = 0; i < 7; i++){ *(uint32_t *)(port + 0x2a8) = W[i]; register uint64_t x19 asm("x19") = 0, x16 asm("x16") = t; register uint8_t *x23 asm("x23") = port; asm volatile("blr x16" : "+r"(x19), "+r"(x16) : "r"(x23) : "x8", "x9", "x30", "cc", "memory"); printf("width %u -> %llu buffers\n", W[i], (unsigned long long)x19); bad |= x19 != (W[i] >= 8192 ? 6 : 16); }
    puts(bad ? "BAD" : "cnt64 ok"); return bad; }
