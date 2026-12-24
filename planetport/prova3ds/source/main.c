// Programma di prova di PlanetPort, scritto da zero: una piramide che gira sullo schermo superiore.
// Sfondo blu; mentre si tiene premuto A diventa verde. START chiude il programma.
// Serve a provare traduzione, grafica e comandi del motore senza usare nessun gioco.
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

int main(void) {
	gfxInitDefault();
	C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
	C3D_RenderTarget *schermo = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
	C3D_RenderTargetSetOutput(schermo, GFX_TOP, GFX_LEFT, TRASFERIMENTO);

	DVLB_s *dvlb = DVLB_ParseFile((u32 *)shader_shbin, shader_shbin_size);
	shaderProgram_s programma;
	shaderProgramInit(&programma);
	shaderProgramSetVsh(&programma, &dvlb->DVLE[0]);
	const int matrice = shaderInstanceGetUniformLocation(programma.vertexShader, "matrice");

	float angolo = 0;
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
		Mtx_RotateY(&modello, angolo, true);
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
		C3D_FrameEnd(0);
	}
	shaderProgramFree(&programma);
	DVLB_Free(dvlb);
	C3D_Fini();
	gfxExit();
	return 0;
}
