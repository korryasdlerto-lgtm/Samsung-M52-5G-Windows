/* M52 Windows port: edit the GPT of the phone's UFS LUN 0 (sda, 4096-byte sectors) inside TWRP. No libc (raw aarch64 syscalls).
 *   m52gpt check <disk>   exit 10: stock/Linux layout, 11: Linux+Windows layout, 1: anything else (nothing is ever written)
 *   m52gpt win   <disk>   Linux layout -> userdata 25 GiB + esp 512 MiB + win (rest); only from the exact Linux layout
 *   m52gpt linux <disk>   Windows layout -> one full userdata; only from the exact Windows layout
 *   m52gpt sync  <disk>   tell the kernel the new partitions 34..36 (BLKPG); exit 20: userdata still in use, reboot needed
 *   m52gpt fixguid <disk> every partition whose unique GUID repeats an earlier one gets a new random GUID (the first one keeps it);
 *                        Samsung gives 8 partitions (efs, sec_efs, bota, prism, optics, omr, spu, keyrefuge) the same GUID and
 *                        Windows then creates no \Device\Harddisk0\Partition36 -> 0x7B INACCESSIBLE_BOOT_DEVICE on the first start.
 *                        Only the unique GUID field changes (not type, name, range); works on the Linux and Linux+Windows layouts.
 * Except for fixguid only the entries 34, 35, 36 change; every other partition, the GUIDs and the table size stay as they are. */
typedef unsigned char u8; typedef unsigned int u32; typedef unsigned long u64; typedef long s64;
#define SS 4096UL
#define UD_FIRST 3101696UL
#define UD_LAST_FULL 31099898UL
#define UD_LAST_WIN 9655295UL
#define ESP_FIRST 9655296UL
#define ESP_LAST 9786367UL
#define WIN_FIRST 9786368UL
#define WIN_LAST 31099898UL
#define IDX 33              /* userdata = partition 34 */
static long sc(long n, long a, long b, long c, long d) {
	register long x8 __asm__("x8") = n; register long x0 __asm__("x0") = a; register long x1 __asm__("x1") = b;
	register long x2 __asm__("x2") = c; register long x3 __asm__("x3") = d;
	__asm__ volatile("svc 0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3) : "memory", "cc"); return x0;
}
static void quit(int c) { sc(94, c, 0, 0, 0); for (;;); }
static u64 slen(const char *s) { u64 n = 0; while (s[n]) n++; return n; }
static void say(const char *s) { sc(64, 1, (long)s, slen(s), 0); }
static void num(u64 v) { char b[24]; int i = 23; b[i] = 0; do b[--i] = '0' + v % 10; while (v /= 10); say(b + i); }
static void die(const char *s) { say("m52gpt: "); say(s); say("\n"); quit(1); }
void *memcpy(void *d, const void *s, u64 n) { u8 *a = d; const u8 *b = s; while (n--) *a++ = *b++; return d; }
void *memset(void *d, int c, u64 n) { u8 *a = d; while (n--) *a++ = c; return d; }
static int eq(const void *x, const void *y, u64 n) { const u8 *a = x, *b = y; while (n--) if (*a++ != *b++) return 0; return 1; }
static int streq(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return *a == *b; }
static u32 crc(const u8 *p, u64 n) { u32 c = ~0u; while (n--) { c ^= *p++; for (int k = 0; k < 8; k++) c = c >> 1 ^ (0xEDB88320u & -(c & 1)); } return ~c; }
static void rd(int fd, void *b, u64 n, u64 off) { if (sc(67, fd, (long)b, n, off) != (s64)n) die("read error"); }
static void wr(int fd, const void *b, u64 n, u64 off) { if (sc(68, fd, (long)b, n, off) != (s64)n) die("WRITE ERROR"); }

struct hdr { u8 sig[8]; u32 rev, size, crc, res; u64 my, alt, first, last; u8 guid[16]; u64 ent; u32 n, esz, ecrc; } __attribute__((packed));
struct ent { u8 type[16], guid[16]; u64 first, last, attr; unsigned short name[36]; } __attribute__((packed));
static u8 h1[SS], h2[SS], e1[65536], e2[65536], chk[65536];
/* a segment that is only .bss (file size 0) makes exec fail with SIGSEGV on the 5.4 kernel of TWRP: keep one initialised word */
__attribute__((used)) static volatile u32 data_keep = 1;
static u64 ebytes;
static struct hdr *H1 = (void *)h1, *H2 = (void *)h2;
static const u8 T_ESP[16] = {0x28,0x73,0x2a,0xc1,0x1f,0xf8,0xd2,0x11,0xba,0x4b,0x00,0xa0,0xc9,0x3e,0xc9,0x3b};
static const u8 T_WIN[16] = {0xa2,0xa0,0xd0,0xeb,0xe5,0xb9,0x33,0x44,0x87,0xc0,0x68,0xb6,0xb7,0x26,0x99,0xc7};

static void hcheck(int fd, u8 *h, u64 lba) {
	struct hdr *H = (void *)h; u32 c;
	rd(fd, h, SS, lba * SS);
	if (!eq(H->sig, "EFI PART", 8) || H->size < 92 || H->size > 512) die("no GPT header");
	c = H->crc; H->crc = 0; if (crc(h, H->size) != c) die("GPT header CRC"); H->crc = c;
	if (H->my != lba || H->esz != 128 || H->n < 36 || H->n > 512) die("unexpected GPT header");
}
static void load(int fd) {
	hcheck(fd, h1, 1); hcheck(fd, h2, H1->alt);
	if (H2->alt != 1 || H1->n != H2->n || H1->first != H2->first || H1->last != H2->last) die("primary and backup GPT differ");
	ebytes = (H1->n * 128UL + SS - 1) / SS * SS;
	rd(fd, e1, ebytes, H1->ent * SS); rd(fd, e2, ebytes, H2->ent * SS);
	if (crc(e1, H1->n * 128UL) != H1->ecrc || crc(e2, H2->n * 128UL) != H2->ecrc) die("GPT entries CRC");
	if (!eq(e1, e2, H1->n * 128UL)) die("primary and backup entries differ");
	if (H1->last < WIN_LAST) die("disk smaller than expected");
}
static struct ent *E(int i) { return (struct ent *)(e1 + i * 128); }
static int name(struct ent *e, const char *s) { int i = 0; for (; s[i]; i++) if (e->name[i] != (u8)s[i]) return 0; return !e->name[i]; }
static int empty(int i) { static const u8 z[16]; return eq(E(i)->type, z, 16); }
static int state(void) {
	struct ent *u = E(IDX); u32 i;
	if (!name(u, "userdata") || u->first != UD_FIRST) return 1;
	for (i = 0; i < IDX; i++) if (!empty(i) && E(i)->last >= UD_FIRST) return 1;      /* nothing behind userdata */
	for (i = IDX + 3; i < H1->n; i++) if (!empty(i)) return 1;
	if (u->last == UD_LAST_FULL && empty(IDX + 1) && empty(IDX + 2)) return 10;
	if (u->last == UD_LAST_WIN && name(E(IDX + 1), "esp") && E(IDX + 1)->first == ESP_FIRST && E(IDX + 1)->last == ESP_LAST &&
	    name(E(IDX + 2), "win") && E(IDX + 2)->first == WIN_FIRST && E(IDX + 2)->last == WIN_LAST) return 11;
	return 1;
}
static void mk(int i, const u8 *type, u64 a, u64 b, const char *s) {
	struct ent *e = E(i); int k; memset(e, 0, 128); memcpy(e->type, type, 16);
	if (sc(278, (long)e->guid, 16, 0, 0) != 16) die("getrandom");
	e->guid[7] = (e->guid[7] & 15) | 64; e->guid[8] = (e->guid[8] & 63) | 128;
	e->first = a; e->last = b; for (k = 0; s[k]; k++) e->name[k] = (u8)s[k];
}
static void newguid(u8 *g) {
	if (sc(278, (long)g, 16, 0, 0) != 16) die("getrandom");
	g[7] = (g[7] & 15) | 64; g[8] = (g[8] & 63) | 128;
}
static u32 fixguid(void) {
	u32 i, j, n = 0;
	for (i = 1; i < H1->n; i++) {
		if (empty(i)) continue;
		for (j = 0; j < i; j++) if (!empty(j) && eq(E(i)->guid, E(j)->guid, 16)) { newguid(E(i)->guid); n++; break; }
	}
	return n;
}
static void store(int fd) {
	u32 c = crc(e1, H1->n * 128UL);
	H1->ecrc = H2->ecrc = c; H1->crc = 0; H1->crc = crc(h1, H1->size); H2->crc = 0; H2->crc = crc(h2, H2->size);
	wr(fd, e1, ebytes, H2->ent * SS); wr(fd, h2, SS, H1->alt * SS); sc(82, fd, 0, 0, 0);   /* backup first */
	wr(fd, e1, ebytes, H1->ent * SS); wr(fd, h1, SS, SS); sc(82, fd, 0, 0, 0);
	memcpy(chk, e1, ebytes); load(fd); if (!eq(chk, e1, ebytes)) die("verify failed");
}
struct bp { s64 start, len; int pno; char d[64], v[64]; } ; struct ba { int op, flags, dl; void *data; };
static long blkpg(int fd, int op, int pno, u64 a, u64 b) {
	struct bp p; struct ba g; memset(&p, 0, sizeof p); memset(&g, 0, sizeof g);
	p.start = a * SS; p.len = (b - a + 1) * SS; p.pno = pno; g.op = op; g.dl = sizeof p; g.data = &p;
	return sc(29, fd, 0x1269, (long)&g, 0);
}
static void sync_kernel(int fd) {
	int i; long r;
	for (i = IDX + 2; i >= IDX; i--) {
		r = blkpg(fd, 2, i + 1, 0, 0);
		if (r < 0 && r != -6) { say("m52gpt: partition "); num(i + 1); say(" is in use, errno "); num(-r); say("\n"); quit(20); }
	}
	for (i = IDX; i < IDX + 3; i++) if (!empty(i)) {
		r = blkpg(fd, 1, i + 1, E(i)->first, E(i)->last);
		if (r < 0) { say("m52gpt: adding partition failed, errno "); num(-r); say("\n"); quit(20); }
	}
}
void cmain(long *sp) {
	long argc = sp[0]; char **argv = (char **)(sp + 1); int fd, s;
	if (argc != 3) die("usage: m52gpt check|win|linux|fixguid|sync <disk>");
	s = streq(argv[1], "check") ? 0 : 2 | 02000000;
	fd = sc(56, -100, (long)argv[2], s, 0); if (fd < 0) die("cannot open the disk");
	load(fd); s = state();
	if (streq(argv[1], "check")) { say(s == 10 ? "layout: Linux\n" : s == 11 ? "layout: Linux + Windows\n" : "layout: UNKNOWN\n"); quit(s); }
	if (streq(argv[1], "win")) {
		if (s != 10) die("not the expected Linux layout, nothing written");
		E(IDX)->last = UD_LAST_WIN; mk(IDX + 1, T_ESP, ESP_FIRST, ESP_LAST, "esp"); mk(IDX + 2, T_WIN, WIN_FIRST, WIN_LAST, "win");
		store(fd); if (state() != 11) die("state after write"); say("new table written: userdata + esp + win\n"); quit(0);
	}
	if (streq(argv[1], "linux")) {
		if (s != 11) die("not the expected Windows layout, nothing written");
		E(IDX)->last = UD_LAST_FULL; memset(E(IDX + 1), 0, 256);
		store(fd); if (state() != 10) die("state after write"); say("new table written: userdata only\n"); quit(0);
	}
	if (streq(argv[1], "fixguid")) {
		u32 n; if (s == 1) die("unknown layout, nothing written");
		n = fixguid(); if (!n) { say("partition GUIDs are already unique, nothing written\n"); quit(0); }
		store(fd); if (fixguid() || state() != s) die("state after write");
		say("new unique GUIDs written: "); num(n); say(" partitions\n"); quit(0);
	}
	if (streq(argv[1], "sync")) { if (s == 1) die("unknown layout"); sync_kernel(fd); say("kernel partition table updated\n"); quit(0); }
	die("unknown command");
}
__asm__(".globl _start\n_start:\n mov x0, sp\n and sp, x0, #-16\n b cmain\n");
