// Programma per 3DS che misura il ritardo dei comandi (planetport/prova_ritardo.py): lo schermo superiore è blu, verde
// mentre si tiene premuto A. Scritto da zero, senza librerie: basta clang. Ogni fotogramma fa quello che fa un gioco:
// aspetta il VBlank, legge i tasti, fa disegnare la GPU (un riempimento e il trasferimento verso lo schermo) e
// chiede di mostrare l'immagine, che la console mostra al VBlank dopo.
// LETTURA (in millisecondi): quanto tempo dopo il VBlank vengono letti i tasti.
typedef unsigned char u8;
typedef unsigned int u32;
typedef unsigned long long u64;
#ifndef LETTURA
#define LETTURA 0
#endif
#define BLU 0x2040A0FFu
#define VERDE 0x20A040FFu
#define RW 3
#define COLORE 0x1F000000u  // (VRAM)

#define SVC(n) "svc " #n "\n bx lr\n"
#define NUDA __attribute__((naked, noinline))
NUDA static int control_memory(u32 op, u32 a0, u32 a1, u32 size, u32 perm) {
	__asm__("push {r4}\n ldr r4, [sp, #4]\n svc 0x01\n pop {r4}\n cmp r0, #0\n moveq r0, r1\n movne r0, #0\n bx lr\n");
}
NUDA static int map_block(u32 h, u32 addr, u32 mia, u32 altri) { __asm__(SVC(0x1F)); }
NUDA static u32 create_event(u32 vuoto, u32 tipo) { __asm__("svc 0x17\n mov r0, r1\n bx lr\n"); }
NUDA static int clear_event(u32 h) { __asm__(SVC(0x19)); }
NUDA static int wait_one(u32 h, u32 vuoto, u32 lo, u32 hi) { __asm__(SVC(0x24)); }
NUDA static u32 connect(u32 vuoto, const char *nome) { __asm__("svc 0x2D\n mov r0, r1\n bx lr\n"); }
NUDA static int request(u32 h) { __asm__(SVC(0x32)); }
NUDA static void sleep_ns(u32 lo, u32 hi) { __asm__(SVC(0x0A)); }
NUDA static u32 *tls(void) { __asm__("mrc p15, 0, r0, c13, c0, 3\n bx lr\n"); }

static u32 *cmd(void) { return tls() + 0x20; }
static u32 servizio(u32 srv, u32 n0, u32 n1, u32 lunghezza) {
	u32 *c = cmd();
	c[0] = 0x00050100, c[1] = n0, c[2] = n1, c[3] = lunghezza, c[4] = 0;
	request(srv);
	return cmd()[3];
}

static u32 gsp, evento, filo;
static volatile u8 *gsp_mem;
static volatile u32 *hid_mem;
enum { PSC0, PSC1, VBLANK0, VBLANK1, PPF, P3D, DMA };

static void aspetta(int quale) {
	volatile u8 *coda = gsp_mem + filo * 0x40;
	for (;;) {
		while (coda[1]) {
			const u8 i = coda[0], id = coda[0xC + i];
			coda[0] = (u8)(i + 1 >= 0x34 ? 0 : i + 1);
			coda[1]--;
			if (id == quale) return;
		}
		wait_one(evento, 0, 0xFFFFFFFF, 0x7FFFFFFF);
		clear_event(evento);
	}
}
static void gx(u32 a, u32 b, u32 c, u32 d, u32 e, u32 f, u32 g, u32 h) {
	volatile u32 *coda = (volatile u32 *)(gsp_mem + 0x800 + filo * 0x200);
	const u32 stato = coda[0], i = ((stato & 0xFF) + (stato >> 8 & 0xFF)) % 15;
	volatile u32 *v = coda + 8 + i * 8;
	v[0] = a, v[1] = b, v[2] = c, v[3] = d, v[4] = e, v[5] = f, v[6] = g, v[7] = h;
	coda[0] = stato + 0x100;
	cmd()[0] = 0x000C0000;
	request(gsp);
}

void _start(void) {
	const u32 srv = connect(0, "srv:");
	cmd()[0] = 0x00010002, cmd()[1] = 0x20;
	request(srv);
	gsp = servizio(srv, 0x3A707367, 0x7570473A, 8);  // "gsp::Gpu"
	const u32 hid = servizio(srv, 0x3A646968, 0x52455355, 8);  // "hid:USER"
	cmd()[0] = 0x00160042, cmd()[1] = 0, cmd()[2] = 0, cmd()[3] = 0xFFFF8001;
	request(gsp);
	evento = create_event(0, 0);
	cmd()[0] = 0x00130042, cmd()[1] = 1, cmd()[2] = 0, cmd()[3] = evento;
	request(gsp);
	filo = cmd()[2];
	map_block(cmd()[4], 0x10002000, RW, 0x10000000);
	gsp_mem = (volatile u8 *)0x10002000;
	cmd()[0] = 0x000A0000;
	request(hid);
	map_block(cmd()[3], 0x10001000, 1, 0x10000000);
	hid_mem = (volatile u32 *)0x10001000;
	const u32 grande = 400 * 240 * 3;
	const u32 immagini = (u32)control_memory(0x10003, 0, 0, 0x90000, RW);
	cmd()[0] = 0x000B0040, cmd()[1] = 0;
	request(gsp);

	for (u32 n = 0;; n ^= 1) {
		aspetta(VBLANK0);
		if (LETTURA) sleep_ns(LETTURA * 1000000, 0);
		const u32 tasti = hid_mem[0x1C / 4];
		const u32 mia = immagini + n * ((grande + 0xFFF) & ~0xFFFu);
		gx(0x01000102, COLORE, tasti & 1 ? VERDE : BLU, COLORE + 400 * 240 * 4, 0, 0, 0, 0x0201);
		aspetta(PSC0);
		gx(0x01000103, COLORE, mia, 400 << 16 | 240, 400 << 16 | 240, 1 << 12, 0, 0);  // (RGBA8 verso RGB8)
		aspetta(PPF);
		volatile u8 *info = gsp_mem + 0x200 + filo * 0x80;
		volatile u32 *fb = (volatile u32 *)(info + 4 + n * 0x1C);
		fb[0] = n, fb[1] = mia, fb[2] = mia, fb[3] = 240 * 3, fb[4] = 1, fb[5] = n, fb[6] = 0;
		info[0] = (u8)n;
		info[1] = 1;
	}
}
