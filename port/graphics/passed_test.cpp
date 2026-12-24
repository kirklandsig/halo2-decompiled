/* port/graphics/passed_test.cpp: the device's own list of what the game sets
   and it passes over (graphics_passed.c, HALO2_PORT_PASSED_OVER). One small
   scene, which test.py runs with the setting and without it; the program's
   word says which ("on", "off", "stop").

   on    each of a set's four kinds is counted as its kind: a state the
         drawing code reads with a value it knows, a state it does not read
         with the value the device does anyway, a read state with a value its
         reader does not know, and a state nothing reads with another value;
         a draw is counted under a state while it holds a value of the last
         two kinds and no longer once it is set right, and under a reader's
         state only while the reader's switch is on; a stage's states count
         for the draws that read a texel there alone; then the clears by
         their flag word, a draw with no pixel program, a program with a
         compare word, scissor rectangles, a back buffer scale and a constant
         mode other than the game's
   off   nothing is counted
   stop  as on, and the program ends without its exit-time functions, as a
         run the port stops does: test.py looks for the list in its file
         (there with the list written as the run goes, not there without)

   Both print the scene's pixels (the lines "note pixel"), which test.py
   holds against each other: counting changes no pixel.

   Each check prints a line of test.h's. */

#include "test.h"

extern "C" void *__cdecl memset(void *block, int value, unsigned int size);
extern "C" int __cdecl strcmp(const char *a, const char *b);
extern "C" int __cdecl fflush(void *file);
extern "C" void __cdecl _exit(int status);
/* graphics_passed.c, for this test: a render state's (stage below 0) or a
   stage state's sets by kind (done, same, value, over) and the draws under
   a value of the last two; and the draws, clears, draws with no pixel
   program, of them with a texture on stage 0, draws with a compare word and
   clears with a bit the clear does not know */
extern "C" void __cdecl port_passed_counts_of(int stage, DWORD state, unsigned long counts[5]);
extern "C" void __cdecl port_passed_totals(unsigned long counts[6]);
extern "C" void __cdecl port_passed_others(unsigned long counts[3]);
/* the draws that read a state before its first set */
extern "C" unsigned long __cdecl port_passed_unset_of(int stage, DWORD state);
/* the draws with fog on that read the fog register, and of them those whose
   vertex program wrote no fog output */
extern "C" void __cdecl port_passed_fog(unsigned long counts[2]);

enum
{
	WIDTH = 640, HEIGHT = 480
};

static D3DPRESENT_PARAMETERS present_parameters(void)
{
	D3DPRESENT_PARAMETERS parameters;
	memset(&parameters, 0, sizeof(parameters));
	parameters.FullScreen_RefreshRateInHz = 60;
	parameters.Flags = D3DPRESENTFLAG_LOCKABLE_BACKBUFFER;
	parameters.SwapEffect = D3DSWAPEFFECT_DISCARD;
	parameters.EnableAutoDepthStencil = true;
	parameters.AutoDepthStencilFormat = D3DFMT_D24S8;
	parameters.BackBufferFormat = D3DFMT_A8R8G8B8;
	parameters.BackBufferWidth = WIDTH;
	parameters.BackBufferHeight = HEIGHT;
	parameters.FullScreen_PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
	return parameters;
}

/* faults_test.cpp's program: the place from register 0 as a window place,
   the colour from register 9, register 2 to the first stage's coordinates */
static void use_own_program(void)
{
	static DWORD own[1 + 4 * 5];
	DWORD *words = own + 1;
	float constants[48];
	own[0] = 5u << 16;
	words[0] = 0;
	words[1] = (1u << 21) | (2u << 9) | 0x1bu;
	words[2] = 2u << 26;
	words[3] = (0xfu << 12) | (1u << 11) | (9u << 3);
	words += 4;
	words[0] = 0;
	words[1] = (1u << 21) | (9u << 9) | 0x1bu;
	words[2] = 2u << 26;
	words[3] = (0xfu << 12) | (1u << 11) | (3u << 3);
	words[4] = 0;
	words[5] = (1u << 21) | (0u << 9) | 0x1bu;
	words[6] = 2u << 26;
	words[7] = (0xfu << 24) | (12u << 20);
	words[8] = 0;
	words[9] = (3u << 25) | (2u << 21) | (10u << 13) | 0x1bu;
	words[10] = (12u << 28) | (1u << 26) | (3u << 11) | (0x1bu << 17) | (0xffu << 2) | 3u;
	words[11] = (1u << 28) | (1u << 16) | (0xeu << 12) | (1u << 11) | (0u << 3);
	words[12] = 0;
	words[13] = (4u << 21) | (11u << 13) | 0x1bu;
	words[14] = (12u << 28) | (1u << 26) | (1u << 11) | (1u << 13) | (0xffu << 17) | (0x1bu << 2);
	words[15] = (3u << 28) | (0xeu << 12) | (1u << 11) | (0u << 3) | 1u;
	D3DDevice_LoadVertexShaderProgram(own, 0);
	D3DDevice_SelectVertexShaderDirect(NULL, 0);
	memset(constants, 0, sizeof(constants));
	constants[40] = WIDTH * 0.5f;
	constants[41] = HEIGHT * -0.5f;
	constants[42] = 16777215.0f;
	constants[44] = WIDTH * 0.5f + 0.5f;
	constants[45] = HEIGHT * 0.5f + 0.5f;
	D3DDevice_SetVertexShaderConstant(-96, constants, 12);
}

static void corner(float x, float y, DWORD color, float u, float v)
{
	D3DDevice_SetVertexDataColor(9, color);
	D3DDevice_SetVertexData4f(2, u, v, 0.0f, 1.0f);
	D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (x - 320.0f) / 320.0f, (240.0f - y) / 240.0f, 0.5f, 1.0f);
}

/* a square of the window in one colour, the texture once across it */
static void sheet(float x, float y, DWORD color)
{
	D3DDevice_Begin(D3DPT_QUADLIST);
	corner(x, y, color, 0, 0);
	corner(x + 32, y, color, 16, 0);
	corner(x + 32, y + 32, color, 16, 16);
	corner(x, y + 32, color, 0, 16);
	D3DDevice_End();
}

static D3DSurface *back, *depth;
static DWORD g_pixels[WIDTH * HEIGHT];
static D3DPIXELSHADERDEF g_def;

/* the first stage's texel as the pixel, or with no stage read the vertex
   colour (the final combiner's D and G: faults_test.cpp's one_register) */
static void program(int reads, DWORD compare)
{
	memset(&g_def, 0, sizeof(g_def));
	g_def.PSTextureModes = reads ? 1 : 0;
	g_def.PSCombinerCount = 0x11100;
	g_def.PSCompareMode = compare;
	g_def.PSFinalCombinerInputsABCD = reads ? 8 : 4;
	g_def.PSFinalCombinerInputsEFG = (0x10 | (reads ? 8 : 4)) << 8;
	D3DDevice_SetPixelShaderProgram(&g_def);
}

/* the first stage's texel under the fog: the final sum weighs it against
   the fog's colour by the fog factor (A the fog register's alpha, B the
   texel, C the fog's colour) */
static void fog_program(void)
{
	memset(&g_def, 0, sizeof(g_def));
	g_def.PSTextureModes = 1;
	g_def.PSCombinerCount = 0x11100;
	g_def.PSFinalCombinerInputsABCD = (0x13u << 24) | (8u << 16) | (3u << 8);
	g_def.PSFinalCombinerInputsEFG = 0x18u << 8;
	D3DDevice_SetPixelShaderProgram(&g_def);
}

static DWORD pixel(int x, int y)
{
	port_backend_read_back_buffer((unsigned char *)g_pixels, sizeof(g_pixels));
	return g_pixels[y * WIDTH + x];
}

static unsigned long row[5], totals[6], others[3];

static int row_is(int stage, DWORD state, unsigned long done, unsigned long same, unsigned long value, unsigned long over,
	unsigned long draws)
{
	port_passed_counts_of(stage, state, row);
	if (row[0] == done && row[1] == same && row[2] == value && row[3] == over && row[4] == draws)
		return 1;
	printf("note state 0x%lx of %d: done %lu, same %lu, value %lu, over %lu, draws %lu\n", (unsigned long)state, stage, row[0],
		row[1], row[2], row[3], row[4]);
	return 0;
}

static int totals_are(unsigned long draws, unsigned long clears, unsigned long bare, unsigned long bare_textured,
	unsigned long compare, unsigned long bits)
{
	port_passed_totals(totals);
	if (totals[0] == draws && totals[1] == clears && totals[2] == bare && totals[3] == bare_textured &&
		totals[4] == compare && totals[5] == bits)
		return 1;
	printf("note totals: draws %lu, clears %lu, no program %lu, of them textured %lu, compare word %lu, clear bits %lu\n",
		totals[0], totals[1], totals[2], totals[3], totals[4], totals[5]);
	return 0;
}

int main(int count, char **words)
{
	int stop = count > 1 && !strcmp(words[1], "stop");
	int on = stop || (count > 1 && !strcmp(words[1], "on"));
	D3DPRESENT_PARAMETERS parameters = present_parameters();
	D3DVIEWPORT8 whole = { 0, 0, WIDTH, HEIGHT, 0.0f, 1.0f };
	D3DTexture *texture;
	D3DLOCKED_RECT r;
	void *device = 0;
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters, (D3DDevice **)&device);
	if (!device)
	{
		printf("FAIL passed no device\n");
		return 1;
	}
	printf("backend %s\n", port_backend_name());
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
	D3DDevice_GetDepthStencilSurface(&depth);
	D3DDevice_SetRenderTarget(back, depth);
	use_own_program();
	D3DDevice_SetViewport(&whole);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	texture = D3DDevice_CreateTexture2(16, 16, 1, 1, 0, (D3DFORMAT)0x12, D3DRTYPE_TEXTURE);
	D3DTexture_LockRect(texture, 0, &r, NULL, 0);
	for (int y = 0; y < 16; y++)
		for (int x = 0; x < 16; x++)
			((DWORD *)((BYTE *)r.pBits + y * r.Pitch))[x] = 0xff40c080u;
	D3DTexture_UnlockRect(texture, 0);
	/* (the third address mode is left as it is: a flat read does not use it) */
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSU, 3);
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSV, 3);
	D3DDevice_SetTextureStageState(0, D3DTSS_MAGFILTER, 1);
	D3DDevice_SetTextureStageState(0, D3DTSS_MINFILTER, 1);
	D3DDevice_SetTextureStageState(0, D3DTSS_MIPFILTER, 0);
	D3DDevice_SetTextureStageState(0, D3DTSS_ALPHAKILL, 0);
	D3DDevice_SetTexture(0, texture);
	program(1, 0);

	if (!on)
	{
		/* the same scene, and nothing counted */
		D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 0);
		D3DDevice_Clear(0, NULL, 0xf3, 0xff102030, 1.0f, 0);
		D3DDevice_SetRenderState(D3DRS_FILLMODE, 0x1b01);
		D3DDevice_SetRenderState(D3DRS_SRCBLEND, 0x309);
		D3DDevice_SetTextureStageState(0, D3DTSS_COLORKEYOP, 1);
		sheet(100, 100, 0xffffffff);
		D3DDevice_SetPixelShader(0);
		sheet(200, 100, 0xff0000ff);
		printf("note pixel %08lx %08lx %08lx\n", pixel(116, 116), pixel(216, 116), pixel(300, 116));
		TEST_CHECK("passed", "without the setting no draw or clear is counted", totals_are(0, 0, 0, 0, 0, 0) &&
			port_passed_unset_of(-1, D3DRS_ZFUNC) == 0 && port_passed_unset_of(0, D3DTSS_MAXANISOTROPY) == 0);
		TEST_CHECK("passed", "without the setting no set is counted", row_is(-1, D3DRS_FILLMODE, 0, 0, 0, 0, 0) &&
			row_is(-1, D3DRS_SRCBLEND, 0, 0, 0, 0, 0) && row_is(0, D3DTSS_COLORKEYOP, 0, 0, 0, 0, 0));
		printf("done %d\n", test_failures);
		return test_failures != 0;
	}

	/* ---- the four kinds ---- */
	TEST_CHECK("passed", "a read state with a value its reader knows: done", row_is(-1, D3DRS_CULLMODE, 1, 0, 0, 0, 0));
	D3DDevice_Clear(0, NULL, 0xf3, 0xff102030, 1.0f, 0);
	TEST_CHECK("passed", "a clear is counted", totals_are(0, 1, 0, 0, 0, 0));
	/* lighting off is what a device of vertex programs does anyway */
	D3DDevice_SetRenderState(D3DRS_LIGHTING, 0);
	TEST_CHECK("passed", "a state not read, with the value the device does anyway: same",
		row_is(-1, D3DRS_LIGHTING, 0, 1, 0, 0, 0));
	D3DDevice_SetRenderState(D3DRS_LIGHTING, 1);
	TEST_CHECK("passed", "the same state with another value: over", row_is(-1, D3DRS_LIGHTING, 0, 1, 0, 1, 0));
	D3DDevice_SetRenderState(D3DRS_LIGHTING, 0);
	/* triangles as lines (0x1b01) where the device fills them */
	D3DDevice_SetRenderState(D3DRS_FILLMODE, 0x1b01);
	TEST_CHECK("passed", "a state not read, with another value: over", row_is(-1, D3DRS_FILLMODE, 0, 0, 0, 1, 0));
	sheet(100, 100, 0xffffffff);
	TEST_CHECK("passed", "a draw under it is counted for it", row_is(-1, D3DRS_FILLMODE, 0, 0, 0, 1, 1) &&
		totals_are(1, 1, 0, 0, 0, 0));
	TEST_CHECK("passed", "and for no state that is carried out", row_is(-1, D3DRS_LIGHTING, 0, 2, 0, 1, 0) &&
		row_is(-1, D3DRS_CULLMODE, 1, 0, 0, 0, 0));
	D3DDevice_SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
	sheet(100, 100, 0xffffffff);
	TEST_CHECK("passed", "set right again, a draw is counted for it no longer", row_is(-1, D3DRS_FILLMODE, 0, 1, 0, 1, 1));

	/* ---- a state read before the game set it ---- */
	/* two draws so far. The depth clip control is read by every draw and
	   was never set; the cull mode was set; the depth function is read
	   under the depth test, which is off; the line width by lines alone;
	   the second stage has no texture */
	TEST_CHECK("passed", "a read state never set: each draw is counted for it",
		port_passed_unset_of(-1, D3DRS_DEPTHCLIPCONTROL) == 2);
	TEST_CHECK("passed", "a state that was set: none", port_passed_unset_of(-1, D3DRS_CULLMODE) == 0 &&
		port_passed_unset_of(-1, D3DRS_COLORWRITEENABLE) == 0 && port_passed_unset_of(0, D3DTSS_ADDRESSU) == 0);
	TEST_CHECK("passed", "a state read under a switch that is off, or by another kind of draw: none",
		port_passed_unset_of(-1, D3DRS_ZFUNC) == 0 && port_passed_unset_of(-1, D3DRS_LINEWIDTH) == 0 &&
		port_passed_unset_of(-1, D3DRS_SHADOWFUNC) == 0);
	TEST_CHECK("passed", "a state not read: none", port_passed_unset_of(-1, D3DRS_SPECULARENABLE) == 0);
	TEST_CHECK("passed", "a stage state never set, on the stage the draws read", port_passed_unset_of(0, D3DTSS_MAXANISOTROPY) == 2);
	TEST_CHECK("passed", "and on a stage they do not read: none", port_passed_unset_of(1, D3DTSS_MAXANISOTROPY) == 0);
	TEST_CHECK("passed", "a stage state read by another kind of read (the border's colour, the pushing mode's matrix): none",
		port_passed_unset_of(0, D3DTSS_BORDERCOLOR) == 0 && port_passed_unset_of(0, D3DTSS_BUMPENVMAT00) == 0);
	D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 0);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
	sheet(100, 100, 0xffffffff);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	TEST_CHECK("passed", "once set, no draw more", port_passed_unset_of(-1, D3DRS_DEPTHCLIPCONTROL) == 2);
	TEST_CHECK("passed", "with the depth test on, its function is read", port_passed_unset_of(-1, D3DRS_ZFUNC) == 1);
	/* a state the game's source does not name */
	D3DDevice_SetRenderState((D3DRENDERSTATETYPE)0x60, 7);
	sheet(100, 100, 0xffffffff);
	TEST_CHECK("passed", "a state with no rule: over, and its draws counted", row_is(-1, 0x60, 0, 0, 0, 1, 1));
	D3DDevice_SetRenderState((D3DRENDERSTATETYPE)0x60, 0);

	/* ---- a reader's value, and the reader's switch ---- */
	/* 0x309 is no blend factor (the last one before the constant's four is
	   0x308): the blend's reader takes it as one */
	D3DDevice_SetRenderState(D3DRS_SRCBLEND, 0x309);
	TEST_CHECK("passed", "a read state with a value its reader does not know: value",
		row_is(-1, D3DRS_SRCBLEND, 0, 0, 1, 0, 0));
	sheet(100, 100, 0xffffffff);
	TEST_CHECK("passed", "with the blend off no draw is counted for a blend factor",
		row_is(-1, D3DRS_SRCBLEND, 0, 0, 1, 0, 0));
	D3DDevice_SetRenderState(D3DRS_DESTBLEND, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
	sheet(100, 100, 0xffffffff);
	sheet(100, 100, 0xffffffff);
	TEST_CHECK("passed", "with the blend on each draw is", row_is(-1, D3DRS_SRCBLEND, 0, 0, 1, 0, 2));
	D3DDevice_SetRenderState(D3DRS_SRCBLEND, 1);
	sheet(100, 100, 0xffffffff);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	TEST_CHECK("passed", "a factor the reader knows: done, and no draw more", row_is(-1, D3DRS_SRCBLEND, 1, 0, 1, 0, 2));
	/* the blend's constant colour, never set: three draws were blended, none by it */
	TEST_CHECK("passed", "the blend's colour, not set: not read by a blend with no constant factor",
		port_passed_unset_of(-1, D3DRS_BLENDCOLOR) == 0);
	D3DDevice_SetRenderState(D3DRS_SRCBLEND, 0x8001);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
	sheet(100, 100, 0xffffffff);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_SRCBLEND, 1);
	TEST_CHECK("passed", "and read by one with a constant factor", port_passed_unset_of(-1, D3DRS_BLENDCOLOR) == 1);

	/* ---- a stage's states ---- */
	/* a colour key: the texel's own colour is drawn, not the key's answer */
	D3DDevice_SetTextureStageState(0, D3DTSS_COLORKEYOP, 1);
	D3DDevice_SetTextureStageState(1, D3DTSS_COLORKEYOP, 1);
	TEST_CHECK("passed", "a stage state not read, with another value: over", row_is(0, D3DTSS_COLORKEYOP, 0, 0, 0, 1, 0) &&
		row_is(1, D3DTSS_COLORKEYOP, 0, 0, 0, 1, 0));
	sheet(100, 100, 0xffffffff);
	TEST_CHECK("passed", "a draw that reads a texel on the stage is counted for it", row_is(0, D3DTSS_COLORKEYOP, 0, 0, 0, 1, 1));
	TEST_CHECK("passed", "and not for a stage with no texture", row_is(1, D3DTSS_COLORKEYOP, 0, 0, 0, 1, 0));
	program(0, 0);
	sheet(100, 100, 0xffffffff);
	TEST_CHECK("passed", "a draw whose program reads no texel there is not", row_is(0, D3DTSS_COLORKEYOP, 0, 0, 0, 1, 1));
	program(1, 0);
	D3DDevice_SetTextureStageState(0, D3DTSS_COLORKEYOP, 0);
	D3DDevice_SetTextureStageState(1, D3DTSS_COLORKEYOP, 0);
	D3DDevice_SetTextureStageState(1, D3DTSS_TEXCOORDINDEX, 1);
	TEST_CHECK("passed", "a stage's own coordinates: same", row_is(1, D3DTSS_TEXCOORDINDEX, 0, 1, 0, 0, 0));
	D3DDevice_SetTextureStageState(1, D3DTSS_TEXCOORDINDEX, 0);
	TEST_CHECK("passed", "another stage's: over", row_is(1, D3DTSS_TEXCOORDINDEX, 0, 1, 0, 1, 0));
	D3DDevice_SetTextureStageState(1, D3DTSS_TEXCOORDINDEX, 1);
	/* an address mode past the four the reader knows */
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSU, 7);
	sheet(100, 100, 0xffffffff);
	TEST_CHECK("passed", "a stage state's value its reader does not know: value, its draw counted",
		row_is(0, D3DTSS_ADDRESSU, 1, 0, 1, 0, 1));
	/* the border's address: its colour is read now, and was never set */
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSU, 4);
	sheet(100, 100, 0xffffffff);
	TEST_CHECK("passed", "with the border's address mode the border's colour is read",
		port_passed_unset_of(0, D3DTSS_BORDERCOLOR) == 1);
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSU, 3);
	TEST_CHECK("passed", "the third address mode, not set: not read by a flat texture's read",
		port_passed_unset_of(0, D3DTSS_ADDRESSW) == 0);

	/* ---- the fog factor, read with no fog output ---- */
	{
		unsigned long fog[2];
		port_passed_fog(fog);
		TEST_CHECK("passed", "control: no draw has read the fog register", fog[0] == 0 && fog[1] == 0);
		/* the fog's colour, not set yet: read with fog on by a program that
		   reads the fog register, and by no other */
		D3DDevice_SetRenderState(D3DRS_FOGENABLE, 1);
		sheet(400, 100, 0xffffffff);
		TEST_CHECK("passed", "the fog's colour, not set: not read by a program that does not read the fog register",
			port_passed_unset_of(-1, D3DRS_FOGCOLOR) == 0);
		fog_program();
		sheet(400, 100, 0xffffffff);
		TEST_CHECK("passed", "and read by one that does", port_passed_unset_of(-1, D3DRS_FOGCOLOR) == 1);
		port_passed_fog(fog);
		/* this test's vertex program writes a place, a colour and one
		   stage's coordinates, and no fog output */
		TEST_CHECK("passed", "with fog on such a draw is counted, and as one whose vertex program wrote no fog output",
			fog[0] == 1 && fog[1] == 1);
		D3DDevice_SetRenderState(D3DRS_FOGENABLE, 0);
		D3DDevice_SetRenderState(D3DRS_FOGCOLOR, 0xff00ff);
		sheet(400, 100, 0xffffffff);
		port_passed_fog(fog);
		TEST_CHECK("passed", "with fog off a program that names the fog register is not counted", fog[0] == 1 && fog[1] == 1);
		D3DDevice_SetRenderState(D3DRS_FOGENABLE, 1);
		sheet(400, 100, 0xffffffff);
		port_passed_fog(fog);
		TEST_CHECK("passed", "with fog on it is again", fog[0] == 2 && fog[1] == 2);
		TEST_CHECK("passed", "the factor is then 1: the pixel is the texel, with nothing of the fog's colour",
			pixel(416, 116) == 0xff40c080);
		program(1, 0);
		sheet(400, 100, 0xffffffff);
		port_passed_fog(fog);
		TEST_CHECK("passed", "a program that does not read the register is not counted", fog[0] == 2 && fog[1] == 2);
		D3DDevice_SetRenderState(D3DRS_FOGENABLE, 0);
	}

	/* ---- the picture, and the rest of the list ---- */
	D3DDevice_Clear(0, NULL, 0xf3, 0xff102030, 1.0f, 0);
	D3DDevice_SetRenderState(D3DRS_FILLMODE, 0x1b01);
	D3DDevice_SetRenderState(D3DRS_SRCBLEND, 0x309);
	D3DDevice_SetTextureStageState(0, D3DTSS_COLORKEYOP, 1);
	sheet(100, 100, 0xffffffff);
	port_passed_totals(totals);
	{
		unsigned long draws = totals[0];
		TEST_CHECK("passed", "control: every draw so far had a pixel program", totals_are(draws, 2, 0, 0, 0, 0));
		D3DDevice_SetPixelShader(0);
		sheet(200, 100, 0xff0000ff);
		TEST_CHECK("passed", "a draw with no pixel program, a texture on its first stage",
			totals_are(draws + 1, 2, 1, 1, 0, 0));
		D3DDevice_SetTexture(0, NULL);
		sheet(200, 100, 0xff0000ff);
		TEST_CHECK("passed", "and one with no texture there", totals_are(draws + 2, 2, 2, 1, 0, 0));
		D3DDevice_SetTexture(0, texture);
		program(1, 1);
		sheet(100, 100, 0xffffffff);
		TEST_CHECK("passed", "a draw whose program has a compare word", totals_are(draws + 3, 2, 2, 1, 1, 0));
		program(1, 0);
		printf("note pixel %08lx %08lx %08lx\n", pixel(116, 116), pixel(216, 116), pixel(300, 116));
		TEST_CHECK("passed", "the scene is drawn as the device draws it: the texel, the bare colour, the clear",
			g_pixels[116 * WIDTH + 116] == 0xff40c080 && g_pixels[116 * WIDTH + 216] == 0xff0000ff &&
			g_pixels[116 * WIDTH + 300] == 0xff102030);
		/* a clear of the depth alone, then one with a bit past the six known */
		D3DDevice_Clear(0, NULL, 1, 0, 1.0f, 0);
		TEST_CHECK("passed", "a clear of known bits has no unknown one", totals_are(draws + 3, 3, 2, 1, 1, 0));
		D3DDevice_Clear(0, NULL, 0x101, 0, 1.0f, 0);
		TEST_CHECK("passed", "a clear with a bit the clear does not know", totals_are(draws + 3, 4, 2, 1, 1, 1));
	}
	port_passed_others(others);
	TEST_CHECK("passed", "control: no scissors, scale or constant mode yet", !others[0] && !others[1] && !others[2]);
	{
		static LONG one[4] = { 10, 10, 20, 20 };
		D3DDevice_SetScissors(0, FALSE, NULL);
		D3DDevice_SetBackBufferScale(1.0f, 1.0f);
		D3DDevice_SetShaderConstantMode(0x11);
		port_passed_others(others);
		TEST_CHECK("passed", "the game's own three calls are not counted", !others[0] && !others[1] && !others[2]);
		D3DDevice_SetScissors(1, FALSE, one);
		D3DDevice_SetScissors(0, FALSE, NULL);
		D3DDevice_SetBackBufferScale(0.5f, 1.0f);
		D3DDevice_SetBackBufferScale(1.0f, 1.0f);
		D3DDevice_SetShaderConstantMode(0);
		D3DDevice_SetShaderConstantMode(0x11);
		port_passed_others(others);
		TEST_CHECK("passed", "a scissor rectangle, a smaller back buffer and another constant mode are, once each",
			others[0] == 1 && others[1] == 1 && others[2] == 1);
	}
	printf("done %d\n", test_failures);
	if (stop)
	{
		fflush(NULL);
		_exit(test_failures != 0);
	}
	return test_failures != 0;
}
