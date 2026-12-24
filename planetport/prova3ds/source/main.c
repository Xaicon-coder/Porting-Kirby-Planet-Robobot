// Programma di prova di PlanetPort, scritto da zero: una piramide che gira sullo schermo superiore.
// In basso due immagini: a sinistra un segno a tratti sottili, come una scritta, a destra uno che cambia a ogni fotogramma, come un filmato.
// Lo schermo inferiore ripete il segno. Sfondo blu; mentre si tiene premuto A diventa verde. START chiude il programma.
// Serve a provare traduzione, grafica e comandi del motore senza usare nessun gioco.
#include <math.h>
#include <3ds.h>
#include <citro3d.h>

#include "shader.h"

#define BLU 0x2040A0FF
#define VERDE 0x20A040FF
#define TRASFERIMENTO                                                                                     \
	(GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) | GX_TRANSFER_RAW_COPY(0) |                      \
	 GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) |        \
	 GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO))

static const float punta[3] = {0, 0.9f, 0};
static const float base[4][3] = {{-0.8f, -0.6f, 0.8f}, {0.8f, -0.6f, 0.8f}, {0.8f, -0.6f, -0.8f}, {-0.8f, -0.6f, -0.8f}};
static const float colori[4][3] = {{1, 0.3f, 0.5f}, {1, 0.8f, 0.2f}, {0.3f, 0.9f, 0.9f}, {0.9f, 0.9f, 0.9f}};

static void vertice(const float *p, const float *c) {
	C3D_ImmSendAttrib(p[0], p[1], p[2], 1);
	C3D_ImmSendAttrib(c[0], c[1], c[2], 1);
}

#define LATO 64
// un cerchio bianco su nero, scritto nell'ordine a blocchi 8x8 del 3DS
static void disegna_cerchio(C3D_Tex *t, int cx, int cy, int raggio) {
	u32 *p = (u32 *)t->data;
	for (int i = 0; i < LATO * LATO; i++) {
		int x = 0, y = 0;
		for (int b = 0; b < 3; b++) x |= (i >> (2 * b) & 1) << b, y |= (i >> (2 * b + 1) & 1) << b;
		x += (i / 64) % (LATO / 8) * 8;
		y += i / 64 / (LATO / 8) * 8;
		const int dx = x - cx, dy = y - cy;
		p[i] = dx * dx + dy * dy <= raggio * raggio ? 0xFFFFFFFF : 0x000000FF;
	}
	C3D_TexFlush(t);
}
// due anelli e una barra obliqua con i bordi sfumati, in scala di grigi come i caratteri di un gioco
static bool tratto(float x, float y) {
	const float r = (x - 32) * (x - 32) + (y - 32) * (y - 32), d = x - y;
	return (r > 24 * 24 && r < 27 * 27) || (r > 13 * 13 && r < 15 * 15) || (r < 24 * 24 && d > -1.5f && d < 1.5f);
}
static void disegna_segno(C3D_Tex *t) {
	u8 *p = (u8 *)t->data;
	for (int i = 0; i < LATO * LATO; i++) {
		int x = 0, y = 0, n = 0;
		for (int b = 0; b < 3; b++) x |= (i >> (2 * b) & 1) << b, y |= (i >> (2 * b + 1) & 1) << b;
		x += (i / 64) % (LATO / 8) * 8;
		y += i / 64 / (LATO / 8) * 8;
		for (int k = 0; k < 16; k++) n += tratto(x + (k % 4 + 0.5f) / 4, y + (k / 4 + 0.5f) / 4);
		p[i] = n * 255 / 16;
	}
	C3D_TexFlush(t);
}
static void quadro(C3D_Tex *t, float x, float y, float lato) {
	C3D_TexBind(0, t);
	C3D_ImmDrawBegin(GPU_TRIANGLES);
	static const float v[6][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}};
	for (int i = 0; i < 6; i++) {
		const float p[3] = {x + v[i][0] * lato, y + v[i][1] * lato, 0.5f}, c[3] = {v[i][0], v[i][1], 0};
		vertice(p, c);
	}
	C3D_ImmDrawEnd();
}

int main(void) {
	gfxInitDefault();
	C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
	C3D_RenderTarget *schermo = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
	C3D_RenderTargetSetOutput(schermo, GFX_TOP, GFX_LEFT, TRASFERIMENTO);
	C3D_RenderTarget *sotto = C3D_RenderTargetCreate(240, 320, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
	C3D_RenderTargetSetOutput(sotto, GFX_BOTTOM, GFX_LEFT, TRASFERIMENTO);

	DVLB_s *dvlb = DVLB_ParseFile((u32 *)shader_shbin, shader_shbin_size);
	shaderProgram_s programma;
	shaderProgramInit(&programma);
	shaderProgramSetVsh(&programma, &dvlb->DVLE[0]);
	const int matrice = shaderInstanceGetUniformLocation(programma.vertexShader, "matrice");

	// (il filmato su due texture, una per fotogramma: la GPU può ancora leggere quella di prima)
	C3D_Tex fermo, filmato[2];
	C3D_TexInit(&fermo, LATO, LATO, GPU_L8);
	C3D_TexSetFilter(&fermo, GPU_LINEAR, GPU_LINEAR);
	disegna_segno(&fermo);
	for (int i = 0; i < 2; i++) {
		C3D_TexInit(&filmato[i], LATO, LATO, GPU_RGBA8);
		C3D_TexSetFilter(&filmato[i], GPU_LINEAR, GPU_LINEAR);
	}

	float angolo = 0;
	int fotogramma = 0;
	while (aptMainLoop()) {
		hidScanInput();
		const u32 tasti = hidKeysHeld();
		if (tasti & KEY_START) break;
		angolo += 0.02f;

		C3D_Mtx proiezione, modello, totale;
		Mtx_PerspTilt(&proiezione, C3D_AngleFromDegrees(50), C3D_AspectRatioTop, 0.1f, 100, false);
		Mtx_Identity(&modello);
		Mtx_Translate(&modello, 0, 0, -3, true);
		Mtx_RotateX(&modello, 0.4f, true);
		Mtx_RotateY(&modello, fabsf(angolo), true)  /* (vabs: Robobot la usa) */;
		Mtx_Multiply(&totale, &proiezione, &modello);

		C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
		C3D_RenderTargetClear(schermo, C3D_CLEAR_ALL, tasti & KEY_A ? VERDE : BLU, 0);
		C3D_FrameDrawOn(schermo);
		C3D_BindProgram(&programma);
		C3D_AttrInfo *attributi = C3D_GetAttrInfo();
		AttrInfo_Init(attributi);
		AttrInfo_AddLoader(attributi, 0, GPU_FLOAT, 3);
		AttrInfo_AddLoader(attributi, 1, GPU_FLOAT, 3);
		C3D_TexEnv *colore = C3D_GetTexEnv(0);
		C3D_TexEnvInit(colore);
		C3D_TexEnvSrc(colore, C3D_Both, GPU_PRIMARY_COLOR, 0, 0);
		C3D_TexEnvFunc(colore, C3D_Both, GPU_REPLACE);
		C3D_CullFace(GPU_CULL_NONE);
		C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, matrice, &totale);
		C3D_ImmDrawBegin(GPU_TRIANGLES);
		for (int i = 0; i < 4; i++) {
			vertice(punta, colori[i]);
			vertice(base[i], colori[i]);
			vertice(base[(i + 1) % 4], colori[i]);
		}
		C3D_ImmDrawEnd();

		C3D_Tex *attuale = &filmato[fotogramma++ & 1];
		disegna_cerchio(attuale, 20 + fotogramma % 24, 32, 16);
		C3D_Mtx piano;
		Mtx_OrthoTilt(&piano, 0, 400, 0, 240, 0, 1, true);
		C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, matrice, &piano);
		C3D_TexEnvSrc(C3D_GetTexEnv(0), C3D_Both, GPU_TEXTURE0, 0, 0);
		C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
		quadro(&fermo, 8, 8, 64);
		quadro(attuale, 328, 8, 64);

		C3D_RenderTargetClear(sotto, C3D_CLEAR_ALL, BLU, 0);
		C3D_FrameDrawOn(sotto);
		Mtx_OrthoTilt(&piano, 0, 320, 0, 240, 0, 1, true);
		C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, matrice, &piano);
		quadro(&fermo, 128, 88, 64);
		C3D_DepthTest(true, GPU_GREATER, GPU_WRITE_ALL);
		C3D_FrameEnd(0);
	}
	C3D_TexDelete(&fermo);
	for (int i = 0; i < 2; i++) C3D_TexDelete(&filmato[i]);
	shaderProgramFree(&programma);
	DVLB_Free(dvlb);
	C3D_Fini();
	gfxExit();
	return 0;
}
