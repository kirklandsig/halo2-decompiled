/* port/graphics/pixel_test.cpp: tests of the pixel stage (graphics_pixel.c):
   textures, the game's pixel program words, the alpha test, the blend and
   the cull mode, drawn the way the game draws its loading text:
   function_35b90's vertex constants for a 640 x 480 window (its transform
   rows at 81 and the texture scale at 85, its six registers at 86),
   function_12fa0's window registers, the game's built-in vertex program
   (g_43f2b0, copied by test.py into game_program.h), and each glyph as
   function_363a0 sends it: a fan of four corners, each the colour
   (register 9), the texture coordinate (register 3) and the place
   (register 0). port/graphics/test.py runs it as it runs draw_test.cpp:
   headless, with the Vulkan backend (which hands these draws to the
   software path), with the backend's check, and so on.

   Frame 4 is one the test computes itself, byte for byte (test.py
   compares the frame file): the font texture as function_1eff0 makes it
   and function_1f5c0 fills it (format 0x1d, linear, a 0x0fff border) with
   function_35b90's pixel program, blend and states, through the linear
   filter and through the point filter; a swizzled 32-bit texture, a
   palette texture and a compressed block; blend modes from function_142f0's
   tables; the alpha test; the cull mode; the pixel program's input and
   output mappings and its final combiner. Frame 5 has text with partial
   alphas at a place off the pixel grid: no copy, the test checks what the
   text's callers rely on (opaque glyph pixels in the glyph's colour, the
   transparent border leaving the frame alone) and prints a checksum,
   which must be the same in every run. Frame 6 is the depth test as the
   game's 3D draws set it (w in 24-bit depth units), every pixel and the
   depth words known, then two visibility tests over it as function_20bb0
   makes them (its push words, the draw, the end call, the result: the
   pixels the draw passed the depth test with). Frame 7: a texture and colours across a quad that
   goes into the depth (weighed through 1/w), the stencil test in
   function_15370's modes, a cube map's six faces, the dot-product
   texture modes (function_023540's program, and the two reflection
   modes), and the mip levels (at each pixel where a quad goes into the
   depth). */

#include "test.h"
#include "game_program.h"   /* g_43f2b0's words as game_program (test.py) */

extern "C" void *__cdecl malloc(unsigned int size);
extern "C" void *__cdecl memset(void *block, int value, unsigned int size);
extern "C" int __cdecl memcmp(const void *a, const void *b, unsigned int size);
extern "C" int __cdecl strncmp(const char *a, const char *b, unsigned int size);
extern "C" char *__cdecl strstr(const char *text, const char *part);

static void *g_device;
static D3DSurface *g_back;
static D3DSurface *g_depth;
static DWORD const g_width = 640, g_height = 480;
static DWORD *g_expected;
static unsigned char *g_read;
static int g_frames;
static D3DPIXELSHADERDEF g_program;   /* filled again for each draw, as the game fills g_484f68 */

static D3DPRESENT_PARAMETERS present_parameters(DWORD width, DWORD height)
{
	D3DPRESENT_PARAMETERS parameters;
	unsigned char *bytes = (unsigned char *)&parameters;
	for (unsigned i = 0; i < sizeof(parameters); i++)
		bytes[i] = 0;
	parameters.FullScreen_RefreshRateInHz = 60;
	parameters.Flags = D3DPRESENTFLAG_LOCKABLE_BACKBUFFER;
	parameters.SwapEffect = D3DSWAPEFFECT_DISCARD;
	parameters.EnableAutoDepthStencil = true;
	parameters.AutoDepthStencilFormat = D3DFMT_D24S8;
	parameters.BackBufferFormat = D3DFMT_A8R8G8B8;
	parameters.BackBufferWidth = width;
	parameters.BackBufferHeight = height;
	parameters.FullScreen_PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
	return parameters;
}

static DWORD checksum(unsigned char const *bytes, DWORD size)
{
	DWORD sum = 2166136261u;
	for (DWORD i = 0; i < size; i++)
		sum = (sum ^ bytes[i]) * 16777619u;
	return sum;
}

/* ---- the test's own copy ---- */

static void expect_pixel(long x, long y, DWORD mask, DWORD color)
{
	if (x < 0 || y < 0 || x >= (long)g_width || y >= (long)g_height)
		return;
	DWORD *pixel = &g_expected[y * g_width + x];
	*pixel = (*pixel & ~mask) | (color & mask);
}

static void expect_rectangle(long x0, long y0, long x1, long y1, DWORD mask, DWORD color)
{
	for (long y = y0; y < y1; y++)
		for (long x = x0; x < x1; x++)
			expect_pixel(x, y, mask, color);
}

static DWORD expected_at(long x, long y)
{
	return g_expected[y * g_width + x];
}

static bool backend_holds_expected(void)
{
	unsigned bytes = g_width * g_height * 4;
	return port_backend_read_back_buffer(g_read, bytes) == bytes && memcmp(g_read, g_expected, bytes) == 0;
}

/* the first pixel that differs, for the log */
static void show_difference(char const *what)
{
	unsigned bytes = g_width * g_height * 4;
	if (port_backend_read_back_buffer(g_read, bytes) != bytes)
		return;
	DWORD const *read = (DWORD const *)g_read;
	for (DWORD i = 0; i < g_width * g_height; i++)
		if (read[i] != g_expected[i])
		{
			printf("note %s: first difference at %lu, %lu: %08lx, expected %08lx\n", what,
				(unsigned long)(i % g_width), (unsigned long)(i / g_width), (unsigned long)read[i],
				(unsigned long)g_expected[i]);
			return;
		}
}

static DWORD read_pixel(long x, long y)
{
	return ((DWORD const *)g_read)[y * g_width + x];
}

/* ---- what the game does ---- */

static void set_viewport(DWORD x, DWORD y, DWORD width, DWORD height)
{
	D3DVIEWPORT8 viewport = { x, y, width, height, 0.0f, 1.0f };
	D3DDevice_SetViewport(&viewport);
}

static void clear(DWORD color)
{
	set_viewport(0, 0, g_width, g_height);
	D3DDevice_Clear(0, NULL, 0xf0, color, 1.0f, 0);
	expect_rectangle(0, 0, g_width, g_height, 0xffffffffu, color);
}

/* function_12fa0's window registers (-86 and -85) and function_35b90's for
   a 640 x 480 window with no offset: the transform rows at 81 (place to
   -1 .. 1 with the half-pixel taken back), register 85 the texture
   coordinates' scale (1 for a linear texture, one over the size for a
   swizzled one), and the six at 86 (material +0x48 to +0x54, the three
   choices of +8, +9, +10, the coordinate offsets, +0x28 to +0x3c) as the
   loading text has them */
static void set_text_registers(float scale_u, float scale_v)
{
	float window[48];
	for (int i = 0; i < 48; i++)
		window[i] = 0.0f;
	window[40] = (float)g_width * 0.5f;
	window[41] = (float)g_height * -0.5f;
	window[42] = 16777215.0f;
	window[44] = (float)g_width * 0.5f + 0.5f;
	window[45] = (float)g_height * 0.5f + 0.5f;
	D3DDevice_SetVertexShaderConstant(-96, window, 12);
	float inverse_x = 1.0f / (float)g_width, inverse_y = 1.0f / (float)g_height;
	float transform[20];
	for (int i = 0; i < 20; i++)
		transform[i] = 0.0f;
	transform[0] = inverse_x * 2.0f;
	transform[3] = 0.0f - (inverse_x + 1.0f);
	transform[5] = inverse_y * -2.0f;
	transform[7] = inverse_y + 0.0f + 1.0f;
	transform[11] = 0.5f;
	transform[15] = 1.0f;
	transform[16] = scale_u;
	transform[17] = scale_v;
	transform[19] = 1.0f;
	float constants[24];
	for (int i = 0; i < 24; i++)
		constants[i] = 0.0f;
	constants[5] = 1.0f;
	constants[7] = 1.0f;
	constants[9] = 1.0f;
	constants[16] = 1.0f;
	constants[17] = 1.0f;
	D3DDevice_SetVertexShaderConstant(81, transform, 5);
	D3DDevice_SetVertexShaderConstant(86, constants, 6);
}

/* function_363a0: one glyph's quad, a fan of four corners going round
   clockwise on the screen (function_1f3a0's order) */
static void glyph(float x, float y, float width, float height, float u, float v, DWORD color, bool clockwise = true)
{
	float xs[4] = { x, x + width, x + width, x };
	float ys[4] = { y, y, y + height, y + height };
	float us[4] = { u, u + width, u + width, u };
	float vs[4] = { v, v, v + height, v + height };
	D3DDevice::Begin(D3DPT_TRIANGLEFAN);
	for (int k = 0; k < 4; k++)
	{
		int i = clockwise ? k : 3 - k;
		D3DDevice_SetVertexDataColor(9, color);
		D3DDevice_SetVertexData2f(3, us[i], vs[i]);
		D3DDevice_SetVertexData2f(0, xs[i], ys[i]);
	}
	D3DDevice::End();
}

/* a solid quad in one colour (the texture coordinates unused) */
static void solid(float x0, float y0, float x1, float y1, DWORD color, bool clockwise = true)
{
	glyph(x0, y0, x1 - x0, y1 - y0, 0.0f, 0.0f, color, clockwise);
}

/* function_35b90's states for the text (not preserved), with
   function_142f0's blend mode 0 */
static void text_states(void)
{
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x10101);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ZBIAS, 0);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0x901);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_SRCBLEND, 770);
	D3DDevice_SetRenderState(D3DRS_DESTBLEND, 771);
	D3DDevice_SetRenderState(D3DRS_BLENDOP, 32774);
}

/* function_35b90's sampler states on a stage: the address modes 3 (not
   wrapped), the filters 2 (linear) or 1 (point, material +0x96) */
static void sampler_states(DWORD stage, DWORD filter, DWORD address = 3)
{
	D3DDevice_SetTextureStageState(stage, D3DTSS_ADDRESSU, address);
	D3DDevice_SetTextureStageState(stage, D3DTSS_ADDRESSV, address);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MAGFILTER, filter);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MINFILTER, filter);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MIPFILTER, filter);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MAXANISOTROPY, 0);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MIPMAPLODBIAS, 0);
	D3DDevice_SetTextureStageState(stage, D3DTSS_MAXMIPLEVEL, 0);
	D3DDevice_SetTextureStageState(stage, D3DTSS_COLORSIGN, 0);
	D3DDevice_SetTextureStageState(stage, D3DTSS_ALPHAKILL, 0);
}

/* function_35b90's pixel program for a material with a texture on stage
   0 only and the colours given (pack_color4f's words): stage 0 multiplies
   T0 by C0 and T1 by C1, stage 1 T2 by its C0 and T0 by the vertex colour
   into R0; the final combiner gives R0 */
static void text_program(DWORD color0)
{
	memset(&g_program, 0, sizeof(g_program));
	g_program.PSTextureModes = 1;
	g_program.PSConstant0[0] = color0;
	g_program.PSConstant1[0] = 0xffffffffu;
	g_program.PSConstant0[1] = 0xffffffffu;
	for (int i = 4; i < 8; i++)
		g_program.PSConstant0[i] = 0;
	g_program.PSRGBOutputs[0] = 0x89;
	g_program.PSAlphaOutputs[0] = 0x89;
	g_program.PSRGBInputs[0] = 0x8010902;
	g_program.PSAlphaInputs[0] = 0x18111912;
	g_program.PSRGBInputs[1] = 0xa010804;
	g_program.PSRGBOutputs[1] = 0xac;
	g_program.PSAlphaInputs[1] = 0x1a111814;
	g_program.PSAlphaOutputs[1] = 0xac;
	g_program.PSCombinerCount = 0x11102;
	g_program.PSFinalCombinerInputsABCD = 0xc;
	g_program.PSFinalCombinerInputsEFG = 0x1c00;
	D3DDevice_SetPixelShaderProgram(&g_program);
}

/* a program whose result is one register's colour and alpha (the final
   combiner's D and G, no general stage): T0 (8) or V0 (4) */
static void plain_program(DWORD texture_modes, DWORD reg)
{
	memset(&g_program, 0, sizeof(g_program));
	g_program.PSTextureModes = texture_modes;
	g_program.PSCombinerCount = 0x11100;
	g_program.PSFinalCombinerInputsABCD = reg;
	g_program.PSFinalCombinerInputsEFG = (0x10 | reg) << 8;
	D3DDevice_SetPixelShaderProgram(&g_program);
}

/* the font: 256 x 256 (function_1eff0: bitmap format 9, flags 0x810, so
   linear: g_450768[1][9] = 0x1d), filled by function_1f5c0's rule: the
   glyph's rectangle and one texel around it set to 0x0fff, then the
   glyph's own words */
static D3DTexture *g_font;
static D3DLOCKED_RECT g_font_lock;

static void font_put(long x, long y, long width, long height, WORD const *pixels)
{
	for (long row = y - 1; row < y + height + 1; row++)
		for (long column = x - 1; column < x + width + 1; column++)
			if (row >= 0 && column >= 0 && row < 255 && column < 255)
				*(WORD *)((BYTE *)g_font_lock.pBits + row * g_font_lock.Pitch + column * 2) = 0x0fff;
	for (long row = 0; row < height; row++)
		for (long column = 0; column < width; column++)
			*(WORD *)((BYTE *)g_font_lock.pBits + (y + row) * g_font_lock.Pitch + (x + column) * 2) =
				pixels[row * width + column];
}

/* a 10 x 12 glyph: a frame with a bar (opaque white) inside transparent
   white */
static WORD g_glyph[12 * 10];
static bool glyph_opaque(long x, long y)
{
	return x == 0 || x == 9 || y == 0 || y == 11 || y == 6;
}

/* function_358d0's order, walked side by side: a column bit, then a row
   bit, while both sides have bits, then the longer side's */
static DWORD swizzled(DWORD x, DWORD y, DWORD width, DWORD height)
{
	DWORD offset = 0;
	int place = 0;
	for (DWORD bit = 1; bit < width || bit < height; bit <<= 1)
	{
		if (bit < width)
			offset |= ((x & bit) ? 1u : 0u) << place++;
		if (bit < height)
			offset |= ((y & bit) ? 1u : 0u) << place++;
	}
	return offset;
}

static DWORD clamp_byte(long value)
{
	return value < 0 ? 0 : value > 255 ? 255 : (DWORD)value;
}

/* the test's own vertex programs end as the game's programs do (16 words,
   four instructions): v9 to the colour output (3); the place (v0) into
   temporary 12; its x, y and z times constant 10 (function_12fa0's scale,
   register -86) with the reciprocal of its w paired (so in temporary 1);
   then times temporary 1's w plus constant 11 (the centre, register -85)
   into the position, the last instruction */
static void own_program_tail(DWORD *words)
{
	/* v9 to the colour output (3) */
	words[0] = 0;
	words[1] = (1u << 21) | (9u << 9) | 0x1bu;
	words[2] = 2u << 26;
	words[3] = (0xfu << 12) | (1u << 11) | (3u << 3);
	/* v0 to temporary 12, the position */
	words[4] = 0;
	words[5] = (1u << 21) | (0u << 9) | 0x1bu;
	words[6] = 2u << 26;
	words[7] = (0xfu << 24) | (12u << 20);
	/* the position's x, y and z times constant 10 (the scale); with it
	   the reciprocal of temporary 12's w (into temporary 1) */
	words[8] = 0;
	words[9] = (3u << 25) | (2u << 21) | (10u << 13) | 0x1bu;
	words[10] = (12u << 28) | (1u << 26) | (3u << 11) | (0x1bu << 17) | (0xffu << 2) | 3u;
	words[11] = (1u << 28) | (1u << 16) | (0xeu << 12) | (1u << 11) | (0u << 3);
	/* the position times temporary 1's w, plus constant 11 (the centre);
	   the last */
	words[12] = 0;
	words[13] = (4u << 21) | (11u << 13) | 0x1bu;
	words[14] = (12u << 28) | (1u << 26) | (1u << 11) | (1u << 13) | (0xffu << 17) | (0x1bu << 2);
	words[15] = (3u << 28) | (0xeu << 12) | (1u << 11) | (0u << 3) | 1u;
}

/* a corner before the division: the place that lands on x, y in the
   window at that w */
static void corner(float x, float y, float w, DWORD color)
{
	D3DDevice_SetVertexDataColor(9, color);
	D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (x - 320.5f) * w / 320.0f, (y - 240.5f) * w / -240.0f, 0.0f, w);
}

/* a quad with corners in the window and a w at its left and right edges */
static void quad(float x0, float y0, float x1, float y1, float w_left, float w_right, DWORD color)
{
	D3DDevice_Begin(D3DPT_QUADLIST);
	corner(x0, y0, w_left, color);
	corner(x1, y0, w_right, color);
	corner(x1, y1, w_right, color);
	corner(x0, y1, w_left, color);
	D3DDevice_End();
}

/* frame 7's quads: a colour and stage 0's first texture coordinate at the
   left and at the right edge, each edge at its own w */
static void slanted_quad(float x0, float y0, float x1, float y1, float w_left, float w_right, DWORD color_left,
	DWORD color_right, float u_left, float u_right)
{
	D3DDevice_Begin(D3DPT_QUADLIST);
	D3DDevice_SetVertexData4f(8, u_left, 0.5f, 0.0f, 1.0f);
	corner(x0, y0, w_left, color_left);
	D3DDevice_SetVertexData4f(8, u_right, 0.5f, 0.0f, 1.0f);
	corner(x1, y0, w_right, color_right);
	corner(x1, y1, w_right, color_right);
	D3DDevice_SetVertexData4f(8, u_left, 0.5f, 0.0f, 1.0f);
	corner(x0, y1, w_left, color_left);
	D3DDevice_End();
}

/* a flat quad whose four texture coordinate sets are the same at every
   corner (registers 8, 10, 11 and 12, which frame 7's program sends to
   the four texture outputs) */
static void coordinate_quad(float x0, float y0, float x1, float y1, float const sets[4][4])
{
	static int const registers[4] = { 8, 10, 11, 12 };
	for (int i = 0; i < 4; i++)
		D3DDevice_SetVertexData4f(registers[i], sets[i][0], sets[i][1], sets[i][2], sets[i][3]);
	quad(x0, y0, x1, y1, 1000.0f, 1000.0f, 0xffffffff);
}

/* function_15370's stencil modes 1 to 6, as it sets them */
static void stencil_mode(int mode)
{
	if (mode == 0)
	{
		D3DDevice_SetRenderState(D3DRS_STENCILENABLE, FALSE);
		return;
	}
	D3DDevice_SetRenderState(D3DRS_STENCILENABLE, TRUE);
	D3DDevice_SetRenderState(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
	D3DDevice_SetRenderState(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
	D3DDevice_SetRenderState(D3DRS_STENCILPASS, mode == 1 || mode == 2 || mode == 5 ? D3DSTENCILOP_REPLACE :
		D3DSTENCILOP_KEEP);
	D3DDevice_SetRenderState(D3DRS_STENCILFUNC, mode == 1 || mode == 2 ? D3DCMP_ALWAYS : mode == 4 ? D3DCMP_NOTEQUAL :
		D3DCMP_EQUAL);
	D3DDevice_SetRenderState(D3DRS_STENCILREF, mode == 2 ? 255 : mode == 5 ? 2 : 0);
	D3DDevice_SetRenderState(D3DRS_STENCILMASK, mode == 1 || mode == 2 ? 255 : mode == 6 ? 3 : 1);
	D3DDevice_SetRenderState(D3DRS_STENCILWRITEMASK, mode == 1 || mode == 2 ? 255 : mode == 5 ? 2 : 0);
}

/* a cube map's texel as the test fills it: the face in the red, the
   column in the green, the row in the blue */
static DWORD cube_texel(DWORD face, DWORD x, DWORD y)
{
	return 0xff000000u | ((face * 40 + 20) << 16) | ((x * 60 + 10) << 8) | (y * 60 + 10);
}

int main()
{
	D3DPRESENT_PARAMETERS parameters = present_parameters(g_width, g_height);
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters,
		(D3DDevice **)&g_device);
	if (!g_device)
	{
		printf("FAIL pixel no device\n");
		return 1;
	}
	char const *backend = port_backend_name();
	bool drawing = strncmp(backend, "vulkan", 6) == 0;
	bool checking = drawing && strstr(backend, "checked") != NULL;
	printf("backend %s\n", backend);
	g_expected = (DWORD *)malloc(g_width * g_height * 4);
	g_read = (unsigned char *)malloc(g_width * g_height * 4);
	for (DWORD i = 0; i < g_width * g_height; i++)
		g_expected[i] = 0;
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &g_back);
	D3DDevice_GetDepthStencilSurface(&g_depth);
	D3DDevice_SetRenderTarget(g_back, g_depth);
	D3DDevice_LoadVertexShaderProgram(game_program, 0);
	D3DDevice_SelectVertexShaderDirect(NULL, 0);

	/* the font texture and one glyph in it */
	g_font = D3DDevice_CreateTexture2(256, 256, 1, 1, 0, (D3DFORMAT)0x1d, D3DRTYPE_TEXTURE);
	TEST_CHECK("pixel", "the font texture (256 x 256, format 0x1d) is made and locks", g_font != NULL);
	if (!g_font)
		return 1;
	D3DTexture_LockRect(g_font, 0, &g_font_lock, NULL, 0);
	for (long y = 0; y < 12; y++)
		for (long x = 0; x < 10; x++)
			g_glyph[y * 10 + x] = glyph_opaque(x, y) ? 0xffff : 0x0fff;
	font_put(1, 1, 10, 12, g_glyph);
	/* a second glyph: four columns of alphas 15, 10, 5, 0 */
	WORD shades[12 * 4];
	for (long y = 0; y < 12; y++)
		for (long x = 0; x < 4; x++)
			shades[y * 4 + x] = (WORD)(((15 - 5 * x) << 12) | 0x0fff);
	font_put(13, 1, 4, 12, shades);
	D3DTexture_UnlockRect(g_font, 0);

	/* ---- frame 1 to 3: nothing to check yet, the device's first frames ---- */
	clear(0xff000000);
	for (int i = 0; i < 3; i++)
	{
		D3DDevice_Swap(0);
		g_frames++;
		printf("frame %d %lu %lu %08lx\n", g_frames, (unsigned long)g_width, (unsigned long)g_height,
			(unsigned long)checksum((unsigned char const *)g_expected, g_width * g_height * 4));
	}

	/* ---- frame 4: every pixel known ---- */
	clear(0x80102030);
	set_text_registers(1.0f, 1.0f);
	text_states();
	D3DDevice_SetTexture(0, (D3DBaseTexture *)g_font);
	{
		/* the text through the linear filter: corners on pixel corners,
		   texture coordinates on texel centres, so every pixel is its
		   texel; opaque white times the colour, transparent leaves the
		   frame (and the alpha byte, not written) */
		sampler_states(0, 2);
		text_program(0xffffffffu);
		glyph(100, 100, 10, 12, 1, 1, 0xff3080c0);
		for (long y = 0; y < 12; y++)
			for (long x = 0; x < 10; x++)
				if (glyph_opaque(x, y))
					expect_pixel(100 + x, 100 + y, 0x00ffffffu, 0xff3080c0);
		bool same = backend_holds_expected();
		if (!same)
			show_difference("text, linear");
		TEST_CHECK("pixel", "function_35b90's text: the font's opaque texels in the glyph's colour, the transparent "
			"border and inside leave the frame, the alpha byte not written (write mask 0x10101)", same);
		/* the point filter (material +0x96) gives the same */
		sampler_states(0, 1);
		glyph(120, 100, 10, 12, 1, 1, 0xffc08030);
		for (long y = 0; y < 12; y++)
			for (long x = 0; x < 10; x++)
				if (glyph_opaque(x, y))
					expect_pixel(120 + x, 100 + y, 0x00ffffffu, 0xffc08030);
		same = backend_holds_expected();
		if (!same)
			show_difference("text, point");
		TEST_CHECK("pixel", "the same glyph through the point filter: the same texels", same);
		/* the material's colour (C0, pack_color4f's word) multiplies:
		   half of each channel's 0xfe */
		sampler_states(0, 2);
		text_program(0xff000000u);
		glyph(140, 100, 10, 12, 1, 1, 0xffffffff);
		for (long y = 0; y < 12; y++)
			for (long x = 0; x < 10; x++)
				if (glyph_opaque(x, y))
					expect_pixel(140 + x, 100 + y, 0x00ffffffu, 0xff000000);
		same = backend_holds_expected();
		TEST_CHECK("pixel", "the material's colour (the program's first constant) multiplies the texel: black gives black",
			same);
		/* the copy: the caller's words change after the call */
		text_program(0xffffffffu);
		g_program.PSConstant0[0] = 0;
		glyph(160, 100, 10, 12, 1, 1, 0xff00ff00);
		for (long y = 0; y < 12; y++)
			for (long x = 0; x < 10; x++)
				if (glyph_opaque(x, y))
					expect_pixel(160 + x, 100 + y, 0x00ffffffu, 0xff00ff00);
		same = backend_holds_expected();
		TEST_CHECK("pixel", "the program is copied at the call: the caller's later change to g_484f68's words does not "
			"reach the draw", same);
		/* opaque and fully transparent columns of the shaded glyph */
		glyph(180, 100, 4, 12, 13, 1, 0xffffffff);
		for (long y = 0; y < 12; y++)
			expect_pixel(180, 100 + y, 0x00ffffffu, 0xffffffff);
		/* the middle columns: alpha 10/15 and 5/15 of white over the clear
		   (the last, alpha 0, leaves it) */
		port_backend_read_back_buffer(g_read, g_width * g_height * 4);
		bool blended = true;
		for (long y = 0; y < 12; y++)
			for (long x = 1; x < 3; x++)
			{
				DWORD got = read_pixel(180 + x, 100 + y);
				float a = (float)(15 - 5 * x) / 15.0f;
				DWORD background = 0x80102030;
				for (int c = 0; c < 3; c++)
				{
					long d = (long)((background >> (16 - 8 * c)) & 0xff);
					long want = (long)(255.0f * a + (float)d * (1.0f - a) + 0.5f);
					long have = (long)((got >> (16 - 8 * c)) & 0xff);
					if (have < want - 1 || have > want + 1)
						blended = false;
				}
				if ((got >> 24) != 0x80)
					blended = false;
				g_expected[(100 + y) * g_width + 180 + x] = got;
			}
		same = backend_holds_expected();
		if (!same)
			show_difference("shades");
		TEST_CHECK("pixel", "a glyph's partial alphas blend: source alpha, one minus source alpha, added (function_142f0 "
			"mode 0), within one step", same && blended);
	}
	{
		/* a swizzled 32-bit texture, 8 x 4, in function_358d0's order, its
		   coordinates in fractions of its size (register 85: 1/8, 1/4),
		   through the point filter; the program gives T0 */
		D3DTexture *texture = D3DDevice_CreateTexture2(8, 4, 1, 1, 0, (D3DFORMAT)0x06, D3DRTYPE_TEXTURE);
		D3DLOCKED_RECT locked;
		D3DTexture_LockRect(texture, 0, &locked, NULL, 0);
		for (DWORD y = 0; y < 4; y++)
			for (DWORD x = 0; x < 8; x++)
				((DWORD *)locked.pBits)[swizzled(x, y, 8, 4)] = 0xff000000u | (x * 32 << 16) | (y * 64 << 8) | (x * 8 + y);
		D3DTexture_UnlockRect(texture, 0);
		D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
		D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
		set_text_registers(1.0f / 8.0f, 1.0f / 4.0f);
		D3DDevice_SetTexture(0, (D3DBaseTexture *)texture);
		sampler_states(0, 1);
		plain_program(1, 8);
		/* twice the size: each texel two pixels wide and high */
		glyph(200, 100, 16, 8, 0, 0, 0xffffffff);
		/* the coordinates are given in texels times the scale: the quad's
		   u runs 0 to 16 times 1/8 = 2 sizes: wrap shows it twice */
		bool same;
		for (DWORD y = 0; y < 8; y++)
			for (DWORD x = 0; x < 16; x++)
			{
				/* clamp (3): u from 0 to 2 sizes, so the right half is the
				   last column */
				DWORD tx = x < 8 ? x : 7, ty = y < 4 ? y : 3;
				expect_pixel(200 + x, 100 + y, 0xffffffffu, 0xff000000u | (tx * 32 << 16) | (ty * 64 << 8) | (tx * 8 + ty));
			}
		same = backend_holds_expected();
		if (!same)
			show_difference("swizzled, clamp");
		TEST_CHECK("pixel", "a swizzled texture is read in function_358d0's order, its coordinates in fractions of its "
			"size; past the edge the clamp (3) repeats the last texel", same);
		sampler_states(0, 1, 1);
		glyph(220, 100, 16, 8, 0, 0, 0xffffffff);
		for (DWORD y = 0; y < 8; y++)
			for (DWORD x = 0; x < 16; x++)
			{
				DWORD tx = x % 8, ty = y % 4;
				expect_pixel(220 + x, 100 + y, 0xffffffffu, 0xff000000u | (tx * 32 << 16) | (ty * 64 << 8) | (tx * 8 + ty));
			}
		same = backend_holds_expected();
		if (!same)
			show_difference("swizzled, wrap");
		TEST_CHECK("pixel", "the wrap (1) starts the texture again", same);
		D3DDevice_SetTexture(0, NULL);
		D3DResource_Release(texture);
	}
	{
		/* a palette texture (0x0b, swizzled 4 x 4) through the stage's
		   palette (function_1d3f0's 256 colours, size 3), and a compressed
		   4 x 4 block (0x0c): red and blue ends, the thirds between */
		D3DPalette *palette = D3DDevice_CreatePalette2((D3DPALETTESIZE)3);
		D3DCOLOR *colors = D3DPalette_Lock2(palette, 0);
		for (DWORD i = 0; i < 256; i++)
			colors[i] = 0xff000000u | (i << 16) | ((255 - i) << 8) | (i ^ 0x5a);
		D3DPalette_Unlock(palette);
		D3DTexture *indexed = D3DDevice_CreateTexture2(4, 4, 1, 1, 0, (D3DFORMAT)0x0b, D3DRTYPE_TEXTURE);
		D3DLOCKED_RECT locked;
		D3DTexture_LockRect(indexed, 0, &locked, NULL, 0);
		for (DWORD y = 0; y < 4; y++)
			for (DWORD x = 0; x < 4; x++)
				((BYTE *)locked.pBits)[swizzled(x, y, 4, 4)] = (BYTE)(y * 60 + x * 13);
		D3DTexture_UnlockRect(indexed, 0);
		set_text_registers(1.0f / 4.0f, 1.0f / 4.0f);
		D3DDevice_SetTexture(0, (D3DBaseTexture *)indexed);
		D3DDevice_SetPalette(0, palette);
		sampler_states(0, 1);
		glyph(250, 100, 4, 4, 0, 0, 0xffffffff);
		for (DWORD y = 0; y < 4; y++)
			for (DWORD x = 0; x < 4; x++)
			{
				DWORD i = y * 60 + x * 13;
				expect_pixel(250 + x, 100 + y, 0xffffffffu, 0xff000000u | (i << 16) | ((255 - i) << 8) | (i ^ 0x5a));
			}
		bool same = backend_holds_expected();
		if (!same)
			show_difference("palette");
		TEST_CHECK("pixel", "a palette texture's index reads the colour from the stage's palette", same);
		D3DTexture *block = D3DDevice_CreateTexture2(4, 4, 1, 1, 0, (D3DFORMAT)0x0c, D3DRTYPE_TEXTURE);
		D3DTexture_LockRect(block, 0, &locked, NULL, 0);
		BYTE *bytes = (BYTE *)locked.pBits;
		bytes[0] = 0x00; bytes[1] = 0xf8;   /* the first end: red */
		bytes[2] = 0x1f; bytes[3] = 0x00;   /* the second: blue */
		for (int row = 0; row < 4; row++)
			bytes[4 + row] = (BYTE)(0 | (1 << 2) | (2 << 4) | (3 << 6));
		D3DTexture_UnlockRect(block, 0);
		D3DDevice_SetTexture(0, (D3DBaseTexture *)block);
		glyph(260, 100, 4, 4, 0, 0, 0xffffffff);
		DWORD wanted[4] = { 0xffff0000u, 0xff0000ffu, 0xffaa0055u, 0xff5500aau };
		for (DWORD y = 0; y < 4; y++)
			for (DWORD x = 0; x < 4; x++)
				expect_pixel(260 + x, 100 + y, 0xffffffffu, wanted[x]);
		same = backend_holds_expected();
		if (!same)
			show_difference("block");
		TEST_CHECK("pixel", "a compressed block: its two ends and the two colours a third and two thirds between", same);
		D3DDevice_SetTexture(0, NULL);
		D3DDevice_SetPalette(0, NULL);
		D3DResource_Release(indexed);
		D3DResource_Release(block);
		D3DResource_Release(palette);
	}
	{
		/* function_142f0's blend modes over a known ground, with colours
		   whose results are whole bytes: 1 (the destination's colour, zero),
		   3 (one, one: added), 4 (reverse subtract), 5 (min), 6 (max) */
		static DWORD const source_factors[12] = { 770, 774, 774, 1, 1, 1, 1, 1, 32769, 32770, 0xffffffff, 0xffffffff };
		static DWORD const destination_factors[12] = { 771, 0, 768, 1, 1, 1, 1, 771, 32770, 32769, 0xffffffff,
			0xffffffff };
		static DWORD const operations[12] = { 32774, 32774, 32774, 32774, 32779, 32775, 32776, 32774, 32774, 32774,
			0xffffffff, 0xffffffff };
		static int const modes[5] = { 1, 3, 4, 5, 6 };
		DWORD const ground = 0xff6040a0, color = 0xff30c0ff;
		set_text_registers(1.0f, 1.0f);
		plain_program(0, 4);
		D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x10101);
		for (int m = 0; m < 5; m++)
		{
			int mode = modes[m];
			float x = 300.0f + 12.0f * (float)m;
			D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
			solid(x, 100, x + 10, 110, ground);
			expect_rectangle((long)x, 100, (long)x + 10, 110, 0x00ffffffu, ground);
			D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
			D3DDevice_SetRenderState(D3DRS_SRCBLEND, source_factors[mode]);
			D3DDevice_SetRenderState(D3DRS_DESTBLEND, destination_factors[mode]);
			D3DDevice_SetRenderState(D3DRS_BLENDOP, operations[mode]);
			solid(x, 100, x + 10, 110, color);
			DWORD result = 0;
			for (int c = 0; c < 3; c++)
			{
				long s = (long)((color >> (16 - 8 * c)) & 0xff), d = (long)((ground >> (16 - 8 * c)) & 0xff), v;
				switch (mode)
				{
				case 1: v = (s == 255) ? d : 0; break;   /* this source is 0x30, 0xc0, 0xff: only blue is whole */
				case 3: v = s + d; break;
				case 4: v = d - s; break;
				case 5: v = s < d ? s : d; break;
				default: v = s > d ? s : d; break;
				}
				result |= clamp_byte(v) << (16 - 8 * c);
			}
			if (mode == 1)
			{
				/* the destination's colour times the source: only the blue
				   (0xff) is a whole byte; the others are read back */
				port_backend_read_back_buffer(g_read, g_width * g_height * 4);
				DWORD got = read_pixel((long)x + 2, 102);
				long r = (long)((got >> 16) & 0xff), g = (long)((got >> 8) & 0xff);
				long want_r = (long)(0x60 * 0x30 / 255.0f + 0.5f), want_g = (long)(0x40 * 0xc0 / 255.0f + 0.5f);
				TEST_CHECK("pixel", "blend mode 1 (the destination's colour, zero): the two colours multiplied",
					r >= want_r - 1 && r <= want_r + 1 && g >= want_g - 1 && g <= want_g + 1 && (got & 0xff) == 0xa0);
				result = (result & 0xff) | (got & 0x00ffff00u);
			}
			expect_rectangle((long)x, 100, (long)x + 10, 110, 0x00ffffffu, result);
		}
		bool same = backend_holds_expected();
		if (!same)
			show_difference("blend modes");
		TEST_CHECK("pixel", "blend modes 3 (added, to the top), 4 (the destination less the source, from 0), 5 (the "
			"smaller), 6 (the larger) of function_142f0's tables", same);
		D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	}
	{
		/* the alpha test: greater than 0x7f (D3DCMP_GREATER) keeps alpha
		   0x80 and drops 0x7f */
		D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 1);
		D3DDevice_SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATER);
		D3DDevice_SetRenderState(D3DRS_ALPHAREF, 0x7f);
		solid(370, 100, 380, 110, 0x80ff0000);
		solid(380, 100, 390, 110, 0x7f00ff00);
		expect_rectangle(370, 100, 380, 110, 0x00ffffffu, 0x80ff0000);
		D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
		bool same = backend_holds_expected();
		if (!same)
			show_difference("alpha test");
		TEST_CHECK("pixel", "the alpha test (greater than the reference) keeps 0x80 and drops 0x7f", same);
	}
	{
		/* the cull mode: 0x901 (the text's) keeps the corners clockwise on
		   the screen and drops the others; 0x900 the reverse; 0 keeps both */
		DWORD modes[3] = { 0x901, 0x900, 0 };
		for (int m = 0; m < 3; m++)
		{
			float x = 400.0f + 24.0f * (float)m;
			D3DDevice_SetRenderState(D3DRS_CULLMODE, modes[m]);
			solid(x, 100, x + 10, 110, 0xff0000ff, true);
			solid(x + 12, 100, x + 22, 110, 0xffff00ff, false);
			if (m != 1)
				expect_rectangle((long)x, 100, (long)x + 10, 110, 0x00ffffffu, 0xff0000ff);
			if (m != 0)
				expect_rectangle((long)x + 12, 100, (long)x + 22, 110, 0x00ffffffu, 0xffff00ff);
		}
		D3DDevice_SetRenderState(D3DRS_CULLMODE, 0x901);
		bool same = backend_holds_expected();
		if (!same)
			show_difference("cull");
		TEST_CHECK("pixel", "the cull mode 0x901 keeps function_1f3a0's clockwise corners and drops the anticlockwise; "
			"0x900 the reverse; 0 keeps both", same);
	}
	{
		/* the pixel program's mappings: R0 = (1 - V0) times C0 (input
		   mapping 1, unsigned inverted), then scaled by 2 (output
		   mapping 2) in a second stage, R0 times one; and the final
		   combiner's mix: A (V0's alpha, 0 or 1) between its two
		   constants (render states PSFINALCOMBINERCONSTANT0 and 1) */
		memset(&g_program, 0, sizeof(g_program));
		g_program.PSCombinerCount = 0x11102;
		g_program.PSConstant0[0] = 0xffffffffu;
		g_program.PSRGBInputs[0] = (0x24u << 24) | (0x01u << 16);
		g_program.PSRGBOutputs[0] = 0xc0;
		g_program.PSAlphaInputs[0] = (0x14u << 24) | (0x11u << 16);
		g_program.PSAlphaOutputs[0] = 0xc0;
		g_program.PSRGBInputs[1] = (0x0cu << 24) | (0x20u << 16);   /* R0 times one (zero inverted) */
		g_program.PSRGBOutputs[1] = 0x100c0;                          /* scaled by 2 */
		g_program.PSAlphaInputs[1] = (0x1cu << 24) | (0x30u << 16);
		g_program.PSAlphaOutputs[1] = 0xc0;
		g_program.PSFinalCombinerInputsABCD = 0xc;
		g_program.PSFinalCombinerInputsEFG = 0x1c00;
		D3DDevice_SetPixelShaderProgram(&g_program);
		/* V0 = 0x30c0e0: 1 - V0 = 0xcf, 0x3f, 0x1f; doubled 0xff (top), 0x7e, 0x3e */
		solid(470, 100, 480, 110, 0xff30c0e0);
		expect_rectangle(470, 100, 480, 110, 0x00ffffffu, 0xffff7e3e);
		memset(&g_program, 0, sizeof(g_program));
		g_program.PSCombinerCount = 0x11100;
		g_program.PSFinalCombinerInputsABCD = (0x14u << 24) | (0x01u << 16) | (0x02u << 8);
		g_program.PSFinalCombinerInputsEFG = 0x1400;
		D3DDevice_SetPixelShaderProgram(&g_program);
		D3DDevice_SetRenderState(D3DRS_PSFINALCOMBINERCONSTANT0, 0xff11aa33);
		D3DDevice_SetRenderState(D3DRS_PSFINALCOMBINERCONSTANT1, 0xff2299cc);
		solid(490, 100, 500, 110, 0xff000000);
		solid(500, 100, 510, 110, 0x00000000);
		expect_rectangle(490, 100, 500, 110, 0x00ffffffu, 0xff11aa33);
		expect_rectangle(500, 100, 510, 110, 0x00ffffffu, 0xff2299cc);
		bool same = backend_holds_expected();
		if (!same)
			show_difference("program");
		TEST_CHECK("pixel", "the pixel program: an inverted input, an output scaled by 2 and kept within 1, the final "
			"combiner's mix between its two constants by an alpha of 0 or 1", same);
	}
	D3DDevice_SetTexture(0, (D3DBaseTexture *)g_font);
	D3DDevice_Swap(0);
	g_frames++;
	printf("frame %d %lu %lu %08lx\n", g_frames, (unsigned long)g_width, (unsigned long)g_height,
		(unsigned long)checksum((unsigned char const *)g_expected, g_width * g_height * 4));

	/* ---- frame 5: text off the pixel grid, partial alphas ---- */
	{
		clear(0xff202020);
		set_text_registers(1.0f, 1.0f);
		text_states();
		sampler_states(0, 2);
		text_program(0xffffffffu);
		D3DDevice_SetTexture(0, (D3DBaseTexture *)g_font);
		for (int i = 0; i < 20; i++)
		{
			float x = 50.0f + 15.25f * (float)i, y = 200.0f + 0.5f * (float)i;
			glyph(x, y, 10, 12, 1, 1, 0xffe0e0e0);
			glyph(x + 0.4f, y + 20.0f, 4, 12, 13, 1, 0xff80ff80);
		}
		/* a glyph on the grid among them: still exact */
		glyph(400, 300, 10, 12, 1, 1, 0xffff8000);
		unsigned bytes = g_width * g_height * 4;
		port_backend_read_back_buffer(g_read, bytes);
		bool exact = true, untouched = true;
		for (long y = 0; y < 12; y++)
			for (long x = 0; x < 10; x++)
				if (glyph_opaque(x, y) && (read_pixel(400 + x, 300 + y) & 0xffffff) != 0xff8000)
					exact = false;
		for (long x = 0; x < (long)g_width; x++)
			if (read_pixel(x, 150) != 0xff202020 || read_pixel(x, 400) != 0xff202020)
				untouched = false;
		TEST_CHECK("pixel", "text among glyphs off the grid: a glyph on the grid keeps its exact colour", exact);
		TEST_CHECK("pixel", "rows no glyph covers keep the clear", untouched);
		printf("drawn %d %08lx\n", g_frames + 1, (unsigned long)checksum(g_read, bytes));
		/* what the backend holds against the memory, through a lock: the
		   same frame; with the check the memory is the software path's,
		   and the two weigh the glyphs' coordinates across a triangle and
		   the four texels the filter reads each in its own single-precision
		   way, so a pixel can land either side of a rounding point */
		{
			unsigned long apart = 0;
			int most = 0;
			D3DLOCKED_RECT locked;
			D3DSurface_LockRect(g_back, &locked, NULL, 0);
			for (DWORD y = 0; y < g_height; y++)
				for (DWORD x = 0; x < g_width; x++)
				{
					DWORD a = ((DWORD *)((BYTE *)locked.pBits + y * locked.Pitch))[x], b = ((DWORD *)g_read)[y * g_width + x];
					if (a == b)
						continue;
					apart++;
					for (int shift = 0; shift < 32; shift += 8)
					{
						int d = (int)((a >> shift) & 0xff) - (int)((b >> shift) & 0xff);
						if (d < 0)
							d = -d;
						if (d > most)
							most = d;
					}
				}
			D3DSurface_UnlockRect(g_back);
			printf("apart %d %lu pixels, by at most %d\n", g_frames + 1, apart, most);
			TEST_CHECK("pixel", "the back buffer's memory holds the frame the backend drew, through a lock (with the "
				"check: the software path's frame, its filtered glyph pixels at most one step apart)",
				checking ? most <= 1 : apart == 0);
		}
		D3DDevice_Swap(0);
		g_frames++;
	}

	/* ---- before frame 6: a render target read as a texture, as the game
	   reads its own (function_1df20 makes linear headers over them, and
	   later passes read them as textures): a 64 x 32 linear texture whose
	   surface is the target of two clears, then drawn on the back buffer
	   on whole pixels, point read, through a program that gives texture
	   0. With the backend on it reads the target's own image, with no copy
	   to the memory. Frame 6 clears the back buffer after ---- */
	{
		D3DTexture *texture = D3DDevice_CreateTexture2(64, 32, 1, 1, 0, (D3DFORMAT)0x12, D3DRTYPE_TEXTURE);
		D3DSurface *level = texture ? D3DTexture_GetSurfaceLevel2(texture, 0) : NULL;
		unsigned long before[PORT_VULKAN_PIXEL_COUNTS], after[PORT_VULKAN_PIXEL_COUNTS];
		bool read = false;
		port_vulkan_pixel_counts(before);
		if (level)
		{
			D3DDevice_SetRenderTarget(level, NULL);
			set_viewport(0, 0, 64, 32);
			D3DDevice_Clear(0, NULL, 0xf0, 0xff204080, 1.0f, 0);
			set_viewport(8, 4, 16, 8);
			D3DDevice_Clear(0, NULL, 0xf0, 0x80c0a060, 1.0f, 0);
			D3DDevice_SetRenderTarget(g_back, g_depth);
			clear(0xff000000);
			set_text_registers(1.0f, 1.0f);
			text_states();
			D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
			D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
			sampler_states(0, 1);
			plain_program(1, 8);
			D3DDevice_SetTexture(0, (D3DBaseTexture *)texture);
			glyph(200, 100, 64, 32, 0, 0, 0xffffffff);
			port_backend_read_back_buffer(g_read, g_width * g_height * 4);
			read = true;
			for (long y = 0; y < 32; y++)
				for (long x = 0; x < 64; x++)
					if (read_pixel(200 + x, 100 + y) !=
						((x >= 8 && x < 24 && y >= 4 && y < 12) ? 0x80c0a060u : 0xff204080u))
						read = false;
			D3DDevice_SetTexture(0, NULL);
			D3DResource_Release(level);
		}
		if (texture)
			D3DResource_Release(texture);
		port_vulkan_pixel_counts(after);
		TEST_CHECK("pixel", drawing ? "a render target read as a texture: the back buffer holds its two clears, read "
			"from the target's own image" : "a render target read as a texture: the back buffer holds its two clears",
			read && (drawing ? after[16] > before[16] : after[16] == 0));
	}

	/* ---- frame 6: the depth test, as the game's 3D draws set it
	   (function_043a40, function_02b400: D3DRS_ZENABLE 2, w in the 24-bit
	   units function_13450's clip planes give, the far plane 16777215).
	   A program of the test's own ends as the game's programs do: the
	   place (v0) into the position, then the window transform with
	   function_12fa0's registers -86 and -85 (constants 10 and 11) and
	   the reciprocal of w paired with the scale's multiply (so in
	   temporary 1); v9 is the colour. Each corner is given before the
	   division, with the w the test chooses ---- */
	{
		set_viewport(0, 0, g_width, g_height);
		D3DDevice_Clear(0, NULL, 0xf0 | 1 | 2, 0xff000000, 1.0f, 0);
		expect_rectangle(0, 0, g_width, g_height, 0xffffffffu, 0xff000000);
		set_text_registers(1.0f, 1.0f);
		static DWORD own[1 + 4 * 4];
		own[0] = 4u << 16;
		own_program_tail(own + 1);
		D3DDevice_LoadVertexShaderProgram(own, 0);
		D3DDevice_SelectVertexShaderDirect(NULL, 0);
		plain_program(0, 4);
		D3DDevice_SetTexture(0, NULL);
		D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
		D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
		D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
		D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
		D3DDevice_SetRenderState(D3DRS_ZENABLE, 2);
		D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
		D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
		D3DDevice_SetDepthClipPlanes(100.0f, 16777215.0f, D3DSDCP_SET_VERTEXPROGRAM_PLANES);
		/* far, nearer, then farther than both: the nearer wins wherever
		   they meet, whatever the order */
		quad(40, 40, 200, 140, 4000, 4000, 0xffc02020);
		quad(120, 80, 280, 180, 2000, 2000, 0xff20c020);
		quad(20, 20, 300, 200, 6000, 6000, 0xff2020c0);
		expect_rectangle(20, 20, 300, 200, 0xffffffffu, 0xff2020c0);
		expect_rectangle(40, 40, 200, 140, 0xffffffffu, 0xffc02020);
		expect_rectangle(120, 80, 280, 180, 0xffffffffu, 0xff20c020);
		unsigned bytes = g_width * g_height * 4;
		TEST_CHECK("pixel", "the depth test (w, less or equal, written): the nearest of three quads wins wherever they "
			"meet, drawn far, near, farther", backend_holds_expected());
		/* a second pass over the same corners, equal and not written (as
		   the game's later passes over a surface) */
		D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_EQUAL);
		D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
		quad(120, 80, 280, 180, 2000, 2000, 0xffe0e020);
		quad(20, 20, 300, 200, 5999, 5999, 0xffffffff);
		expect_rectangle(120, 80, 280, 180, 0xffffffffu, 0xffe0e020);
		TEST_CHECK("pixel", "a second pass with the equal test over the same corners draws exactly the first pass's "
			"visible pixels; another depth draws none", backend_holds_expected());
		/* w across a quad is weighed through one over w: a quad from w
		   1000 at its left edge to 9000 at its right crosses a flat one at
		   3000 three quarters of the way (one quarter if w itself were
		   weighed on the screen) */
		D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
		D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
		quad(100, 300, 300, 360, 3000, 3000, 0xff20c0c0);
		quad(100, 300, 300, 360, 1000, 9000, 0xffc020c0);
		expect_rectangle(100, 300, 250, 360, 0xffffffffu, 0xffc020c0);
		expect_rectangle(250, 300, 300, 360, 0xffffffffu, 0xff20c0c0);
		/* beyond the far plane, wholly nearer than the near one: not
		   drawn */
		quad(400, 300, 500, 360, 20000000.0f, 20000000.0f, 0xffffffff);
		quad(520, 300, 600, 360, 50, 50, 0xffffffff);
		/* a triangle across the near plane (100): its left edge at w 2000
		   from 300, 409.5 to 300, 430.5, its third corner behind the eye
		   (w -100), placed so its two edges reach w 100 at 340, 400 and
		   340, 440 in the window. Cut there it is the trapezoid of those
		   four points (no pixel centre lies on its edges) */
		{
			float const along = (100.0f - 2000.0f) / (-100.0f - 2000.0f);
			float const ax = (300.0f - 320.5f) * 2000.0f / 320.0f, ay = (409.5f - 240.5f) * 2000.0f / -240.0f;
			float const by = (430.5f - 240.5f) * 2000.0f / -240.0f;
			float const px = (340.0f - 320.5f) * 100.0f / 320.0f, py = (400.0f - 240.5f) * 100.0f / -240.0f;
			float const cx = ax + (px - ax) / along, cy = ay + (py - ay) / along;
			DWORD const color = 0xff80c040;
			D3DDevice_Begin(D3DPT_TRIANGLELIST);
			D3DDevice_SetVertexDataColor(9, color);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, ax, ay, 0.0f, 2000.0f);
			D3DDevice_SetVertexDataColor(9, color);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, ax, by, 0.0f, 2000.0f);
			D3DDevice_SetVertexDataColor(9, color);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, cx, cy, 0.0f, -100.0f);
			D3DDevice_End();
			for (long row = 395; row < 446; row++)
				for (long column = 295; column < 346; column++)
				{
					float x = (float)column + 0.5f, y = (float)row + 0.5f;
					float top = 409.5f - (x - 300.0f) * 9.5f / 40.0f, bottom = 430.5f + (x - 300.0f) * 9.5f / 40.0f;
					if (x > 300.0f && x < 340.0f && y > top && y < bottom)
						expect_pixel(column, row, 0xffffffffu, color);
				}
		}
		TEST_CHECK("pixel", "w weighed through its reciprocal across a slanted quad; w beyond the depth clip planes draws "
			"nothing; a triangle across the near plane is cut where its w reaches it", backend_holds_expected());
		if (!backend_holds_expected())
			show_difference("depth");
		unsigned char *depth_words = (unsigned char *)malloc(bytes);
		bool depth_ok = port_backend_read_depth_buffer(depth_words, bytes) == bytes;
		struct check { long x, y; DWORD word; } const checks[] = {
			{ 10, 10, 0xffffff00u }, { 30, 30, 6000u << 8 }, { 60, 60, 4000u << 8 }, { 150, 100, 2000u << 8 },
			{ 260, 320, 3000u << 8 }, { 450, 330, 0xffffff00u }, { 560, 330, 0xffffff00u }, { 450, 430, 0xffffff00u },
			{ 20, 420, 0xffffff00u } };
		for (unsigned i = 0; depth_ok && i < sizeof(checks) / sizeof(checks[0]); i++)
		{
			DWORD word = *(DWORD *)(depth_words + ((size_t)checks[i].y * g_width + checks[i].x) * 4);
			if (word != checks[i].word)
			{
				printf("depth word at %ld %ld: %08lx, not %08lx\n", checks[i].x, checks[i].y, (unsigned long)word,
					(unsigned long)checks[i].word);
				depth_ok = false;
			}
		}
		/* in the cut triangle, w between the near plane and 2000 */
		if (depth_ok)
		{
			DWORD word = *(DWORD *)(depth_words + ((size_t)420 * g_width + 320) * 4) >> 8;
			depth_ok = word > 100 && word < 2000;
		}
		TEST_CHECK("pixel", "the depth words hold w (24 bits above the stencil byte) where the test wrote it, the clear "
			"elsewhere", depth_ok);
		/* the visibility tests over this depth buffer, as function_20bb0
		   makes them: its two push words (0x17c8: 1 clears the pixel
		   count, 0x17cc: 1 counts), the slot's draw, the end call with
		   index slot * 3 + set, the result read later. The first draw is
		   function_2e540's (no colour or depth write, w less or equal, no
		   cull, no blend, no alpha test): a square at w 3000 over 0, 0 to
		   320, 240, which every depth there passes but the w 2000 quad's
		   (160 x 100): 76,800 - 16,000 = 60,800 pixels. The second as
		   function_3bf20 adds the stencil (always, replace with 0): 100, 60
		   to 200, 120 at w 3500 lies on the w 4000 quad but where the w 2000
		   one covers 120, 80 to 200, 120: 6,000 - 3,200 = 2,800. Neither
		   changes a pixel or a depth word. */
		{
			struct visibility_test { DWORD index; long x0, y0, x1, y1; float w; bool stencil; UINT expected; };
			visibility_test const tests[] = {
				{ 4 * 3 + 1, 0, 0, 320, 240, 3000.0f, false, 60800 },
				{ 7 * 3 + 2, 100, 60, 200, 120, 3500.0f, true, 2800 } };
			unsigned long before[PORT_VISIBILITY_COUNTS];
			port_visibility_counts(before);
			unsigned char *depth_before = (unsigned char *)malloc(bytes);
			bool depth_kept = port_backend_read_depth_buffer(depth_before, bytes) == bytes;
			bool ended = true;
			D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0);
			D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
			D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
			for (unsigned t = 0; t < 2; t++)
			{
				if (tests[t].stencil)
				{
					D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 1);
					D3DDevice_SetRenderState(D3DRS_STENCILFUNC, D3DCMP_ALWAYS);
					D3DDevice_SetRenderState(D3DRS_STENCILREF, 0);
					D3DDevice_SetRenderState(D3DRS_STENCILMASK, 0xffffffff);
					D3DDevice_SetRenderState(D3DRS_STENCILWRITEMASK, 0xffffffff);
					D3DDevice_SetRenderState(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
					D3DDevice_SetRenderState(D3DRS_STENCILFAIL, D3DSTENCILOP_REPLACE);
					D3DDevice_SetRenderState(D3DRS_STENCILPASS, D3DSTENCILOP_REPLACE);
				}
				DWORD **device = (DWORD **)D3D__pDevice;
				DWORD volatile *push = device[0];
				if (push >= device[1])
				{
					DWORD full_size = D3D::CDevice::m_PushSegmentSize;
					push = D3D::MakeRequestedSpace(full_size >> 1, full_size);
				}
				push[0] = 0x817c8;
				push[1] = 1;
				push[2] = 1;
				device[0] = (DWORD *)(push + 3);
				quad((float)tests[t].x0, (float)tests[t].y0, (float)tests[t].x1, (float)tests[t].y1, tests[t].w,
					tests[t].w, 0xffffffff);
				ended = D3DDevice_EndVisibilityTest(tests[t].index) == S_OK && ended;
				if (tests[t].stencil)
					D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 0);
			}
			/* a draw after the end counts for no test */
			quad(0, 0, 320, 240, 3000.0f, 3000.0f, 0xffffffff);
			TEST_CHECK("pixel", "the visibility tests end with S_OK", ended);
			bool counted = true;
			for (int t = 1; t >= 0; t--)
			{
				UINT pixels = 0;
				ULONGLONG timestamp = 0;
				HRESULT status = D3DDevice_GetVisibilityTestResult(tests[t].index, &pixels, &timestamp);
				if (status != S_OK || pixels != tests[t].expected)
				{
					printf("visibility test %lu: %08lx, %u pixels, not %u\n", (unsigned long)tests[t].index,
						(unsigned long)status, pixels, tests[t].expected);
					counted = false;
				}
			}
			TEST_CHECK("pixel", "each visibility test's result is the pixels its draw passed the depth test with (60,800 "
				"and, with the stencil on, 2,800), read in either order; a draw after the end adds none", counted);
			unsigned char *depth_after = (unsigned char *)malloc(bytes);
			depth_kept = depth_kept && port_backend_read_depth_buffer(depth_after, bytes) == bytes &&
				memcmp(depth_before, depth_after, bytes) == 0;
			TEST_CHECK("pixel", "the visibility tests' draws (no colour, no depth write) leave every pixel and depth word "
				"as it was", depth_kept && backend_holds_expected());
			unsigned long after[PORT_VISIBILITY_COUNTS];
			port_visibility_counts(after);
			/* the backend counted the tests' draws itself (one query a pass,
			   each read); with the check, the software path's counts the
			   same */
			bool backend_counted = drawing ? after[4] - before[4] >= 2 && after[5] - before[5] == after[4] - before[4] &&
				after[6] == before[6] : after[4] == before[4];
			TEST_CHECK("pixel", drawing ? "the backend counted the tests' pixels with host queries, every one read and none "
				"lost; with the check the two paths' counts are the same" : "without the backend no query is made",
				backend_counted && after[2] == before[2] && after[0] - before[0] == 2 && after[1] - before[1] == 2);
			printf("visibility tests: %lu ended, %lu read, %lu different (largest %lu), queries %lu made %lu read %lu "
				"lost\n", after[0], after[1], after[2], after[3], after[4], after[5], after[6]);
			D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
		}
		D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
		D3DDevice_Swap(0);
		g_frames++;
		printf("frame %d %lu %lu %08lx\n", g_frames, (unsigned long)g_width, (unsigned long)g_height,
			(unsigned long)checksum((unsigned char const *)g_expected, g_width * g_height * 4));
	}

	/* ---- frame 7: weighing through 1/w, the stencil test, cube maps and
	   the dot-product texture modes. The test's own program, with four
	   instructions ahead that send registers 8, 10, 11 and 12 to the four
	   texture outputs (9 to 12) ---- */
	{
		set_viewport(0, 0, g_width, g_height);
		D3DDevice_Clear(0, NULL, 0xf0 | 1 | 2, 0xff000000, 1.0f, 0);
		expect_rectangle(0, 0, g_width, g_height, 0xffffffffu, 0xff000000);
		set_text_registers(1.0f, 1.0f);
		static DWORD own[1 + 8 * 4];
		static int const registers[4] = { 8, 10, 11, 12 };
		own[0] = 8u << 16;
		for (int i = 0; i < 4; i++)
		{
			own[1 + 4 * i] = 0;
			own[2 + 4 * i] = (1u << 21) | ((DWORD)registers[i] << 9) | 0x1bu;
			own[3 + 4 * i] = 2u << 26;
			own[4 + 4 * i] = (0xfu << 12) | (1u << 11) | ((9u + (DWORD)i) << 3);
		}
		own_program_tail(own + 17);
		D3DDevice_LoadVertexShaderProgram(own, 0);
		D3DDevice_SelectVertexShaderDirect(NULL, 0);
		D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
		D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
		D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
		D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
		D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
		unsigned bytes = g_width * g_height * 4;
		{
			/* a texture of four texels across a quad from w 1000 at its left
			   edge to 9000 at its right: a place a fraction t across the
			   screen is t / (9 - 8 t) along the quad, so the texels change
			   at 3/4, 9/10 and 27/28 of the 280 pixels (at 1/4, 1/2 and 3/4
			   if the coordinate were weighed on the screen) */
			static DWORD const texels[4] = { 0xffc02020, 0xff20c020, 0xff2020c0, 0xffc0c020 };
			D3DTexture *strip = D3DDevice_CreateTexture2(4, 1, 1, 1, 0, (D3DFORMAT)0x06, D3DRTYPE_TEXTURE);
			D3DLOCKED_RECT locked;
			D3DTexture_LockRect(strip, 0, &locked, NULL, 0);
			for (DWORD x = 0; x < 4; x++)
				((DWORD *)locked.pBits)[swizzled(x, 0, 4, 1)] = texels[x];
			D3DTexture_UnlockRect(strip, 0);
			D3DDevice_SetTexture(0, (D3DBaseTexture *)strip);
			sampler_states(0, 1);
			plain_program(1, 8);
			slanted_quad(40, 20, 320, 60, 1000, 9000, 0xffffffff, 0xffffffff, 0.0f, 1.0f);
			expect_rectangle(40, 20, 250, 60, 0xffffffffu, texels[0]);
			expect_rectangle(250, 20, 292, 60, 0xffffffffu, texels[1]);
			expect_rectangle(292, 20, 310, 60, 0xffffffffu, texels[2]);
			expect_rectangle(310, 20, 320, 60, 0xffffffffu, texels[3]);
			bool same = backend_holds_expected();
			if (!same)
				show_difference("texture through 1/w");
			TEST_CHECK("pixel", "a texture across a quad that goes into the depth (w 1000 to 9000) is weighed through 1/w: "
				"its first quarter covers three quarters of the quad on the screen", same);
			/* the same quad flat (one w): the texels change at the quarters */
			slanted_quad(340, 20, 620, 60, 3000, 3000, 0xffffffff, 0xffffffff, 0.0f, 1.0f);
			for (int i = 0; i < 4; i++)
				expect_rectangle(340 + 70 * i, 20, 410 + 70 * i, 60, 0xffffffffu, texels[i]);
			same = backend_holds_expected();
			if (!same)
				show_difference("texture, one w");
			TEST_CHECK("pixel", "the same quad at one w shows the four texels a quarter each", same);
			D3DDevice_SetTexture(0, NULL);
			D3DResource_Release(strip);
			/* the vertex colour from black to white across the same slant,
			   through a pixel program (the colour register) and with none:
			   at a pixel a fraction t across, t / (9 - 8 t) of white */
			bool weighed = true;
			for (int pass = 0; pass < 2; pass++)
			{
				long top = 70 + 40 * pass;
				if (pass == 0)
					plain_program(0, 4);
				else
					D3DDevice_SetPixelShaderProgram(NULL);
				slanted_quad(40, (float)top, 320, (float)top + 30, 1000, 9000, 0xff000000, 0xffffffff, 0.0f, 0.0f);
				port_backend_read_back_buffer(g_read, bytes);
				for (long y = top; y < top + 30; y++)
					for (long x = 40; x < 320; x++)
					{
						float t = ((float)(x - 40) + 0.5f) / 280.0f;
						long want = (long)(255.0f * t / (9.0f - 8.0f * t) + 0.5f);
						DWORD got = read_pixel(x, y);
						for (int c = 0; c < 3; c++)
						{
							long have = (long)((got >> (8 * c)) & 0xff);
							if (have < want - 1 || have > want + 1)
								weighed = false;
						}
						if ((got >> 24) != 0xff)
							weighed = false;
						g_expected[y * g_width + x] = got;
					}
			}
			/* three quarters of the way across: a quarter of white, not
			   three quarters */
			DWORD at = read_pixel(40 + 210, 80) & 0xff, raw = read_pixel(40 + 210, 120) & 0xff;
			TEST_CHECK("pixel", "a colour across the same slant is weighed through 1/w, through a pixel program and with "
				"none: a quarter of white three quarters of the way across", weighed && at >= 62 && at <= 66 && raw >= 62 &&
				raw <= 66 && backend_holds_expected());
		}
		{
			/* the stencil test in function_15370's modes, flat quads in the
			   vertex colour. Mode 2 writes 255 wherever it draws, mode 1
			   writes 0: the left half of a rectangle stays 255. Mode 4
			   (not equal to 0 under mask 1) then draws only there, mode 3
			   (equal) everywhere else; mode 5 draws where bit 0 is clear and
			   sets bit 1 (write mask 2); mode 6 (equal to 0 under mask 3)
			   draws where neither bit is set */
			plain_program(0, 4);
			stencil_mode(2);
			quad(40, 160, 120, 220, 1000, 1000, 0xff404040);
			stencil_mode(1);
			quad(80, 160, 120, 220, 1000, 1000, 0xff505050);
			expect_rectangle(40, 160, 80, 220, 0xffffffffu, 0xff404040);
			expect_rectangle(80, 160, 120, 220, 0xffffffffu, 0xff505050);
			stencil_mode(4);
			quad(20, 150, 200, 240, 1000, 1000, 0xffc02020);
			expect_rectangle(40, 160, 80, 220, 0xffffffffu, 0xffc02020);
			bool same = backend_holds_expected();
			if (!same)
				show_difference("stencil, not equal");
			TEST_CHECK("pixel", "the stencil test, function_15370's modes 2, 1 and 4: a draw that replaces the stencil with "
				"255, one that puts 0 back over half of it, then a larger draw kept to where the stencil is not 0", same);
			stencil_mode(3);
			quad(20, 150, 200, 240, 1000, 1000, 0xff20c020);
			for (long y = 150; y < 240; y++)
				for (long x = 20; x < 200; x++)
					if (!(x >= 40 && x < 80 && y >= 160 && y < 220))
						expect_pixel(x, y, 0xffffffffu, 0xff20c020);
			stencil_mode(5);
			quad(60, 155, 160, 230, 1000, 1000, 0xff2020c0);
			for (long y = 155; y < 230; y++)
				for (long x = 60; x < 160; x++)
					if (!(x >= 40 && x < 80 && y >= 160 && y < 220))
						expect_pixel(x, y, 0xffffffffu, 0xff2020c0);
			stencil_mode(6);
			quad(20, 150, 200, 240, 1000, 1000, 0xffc0c020);
			for (long y = 150; y < 240; y++)
				for (long x = 20; x < 200; x++)
					if (!(x >= 40 && x < 80 && y >= 160 && y < 220) && !(x >= 60 && x < 160 && y >= 155 && y < 230))
						expect_pixel(x, y, 0xffffffffu, 0xffc0c020);
			same = backend_holds_expected();
			if (!same)
				show_difference("stencil, equal");
			TEST_CHECK("pixel", "modes 3, 5 and 6: equal to 0 under mask 1 draws everywhere else; mode 5 draws where bit 0 "
				"is clear and sets bit 1 alone; equal to 0 under mask 3 then leaves both out", same);
			/* with the depth test: a draw the depth test keeps out leaves
			   the stencil (D3DRS_STENCILZFAIL keep), a nearer one replaces it */
			D3DDevice_SetRenderState(D3DRS_ZENABLE, 2);
			D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
			D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
			D3DDevice_SetDepthClipPlanes(100.0f, 16777215.0f, D3DSDCP_SET_VERTEXPROGRAM_PLANES);
			stencil_mode(0);
			quad(220, 160, 300, 220, 5000, 5000, 0xff808080);
			stencil_mode(2);
			quad(220, 160, 260, 220, 6000, 6000, 0xffffffff);
			quad(260, 160, 300, 220, 4000, 4000, 0xffe0e0e0);
			expect_rectangle(220, 160, 260, 220, 0xffffffffu, 0xff808080);
			expect_rectangle(260, 160, 300, 220, 0xffffffffu, 0xffe0e0e0);
			D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
			stencil_mode(0);
			same = backend_holds_expected();
			unsigned char *words = (unsigned char *)malloc(bytes);
			bool stencils = port_backend_read_depth_buffer(words, bytes) == bytes;
			struct check { long x, y; DWORD stencil; } const checks[] = {
				{ 10, 10, 0 }, { 50, 170, 255 }, { 100, 170, 2 }, { 150, 200, 2 }, { 30, 155, 0 }, { 190, 235, 0 },
				{ 70, 157, 2 }, { 240, 190, 0 }, { 280, 190, 255 } };
			for (unsigned i = 0; stencils && i < sizeof(checks) / sizeof(checks[0]); i++)
			{
				DWORD word = *(DWORD *)(words + ((size_t)checks[i].y * g_width + checks[i].x) * 4);
				if ((word & 0xff) != checks[i].stencil)
				{
					printf("stencil at %ld %ld: %02lx, not %02lx\n", checks[i].x, checks[i].y, (unsigned long)(word & 0xff),
						(unsigned long)checks[i].stencil);
					stencils = false;
				}
			}
			/* the depth words under the stencil: the nearer quad's w, the
			   first quad's where the farther one was kept out */
			if (stencils)
				stencils = (*(DWORD *)(words + ((size_t)190 * g_width + 280) * 4) >> 8) == 4000 &&
					(*(DWORD *)(words + ((size_t)190 * g_width + 240) * 4) >> 8) == 5000;
			TEST_CHECK("pixel", "the stencil bytes: 255, 2 and 0 where the modes left them; a draw the depth test keeps out "
				"leaves the stencil, a nearer one replaces it; the depth above the stencil byte is kept", same && stencils);

			/* the stencil's other two operations. A farther quad the depth
			   test keeps out, with the depth-fail operation replace and
			   reference 7: the stencil becomes 7, the colour and the depth
			   stay the nearer quad's. Then, with the alpha test on and the
			   stencil test failing (equal to 5 where it is 0) with the fail
			   operation replace: a quad whose alpha the alpha test drops
			   changes nothing (the tests come after the alpha test when a
			   failing one would change the stencil), one whose alpha passes
			   gets 5 and draws nothing */
			D3DDevice_SetRenderState(D3DRS_ZENABLE, 2);
			quad(320, 160, 380, 220, 3000, 3000, 0xff606060);
			D3DDevice_SetRenderState(D3DRS_STENCILENABLE, TRUE);
			D3DDevice_SetRenderState(D3DRS_STENCILFUNC, D3DCMP_ALWAYS);
			D3DDevice_SetRenderState(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
			D3DDevice_SetRenderState(D3DRS_STENCILZFAIL, D3DSTENCILOP_REPLACE);
			D3DDevice_SetRenderState(D3DRS_STENCILPASS, D3DSTENCILOP_KEEP);
			D3DDevice_SetRenderState(D3DRS_STENCILREF, 7);
			D3DDevice_SetRenderState(D3DRS_STENCILMASK, 255);
			D3DDevice_SetRenderState(D3DRS_STENCILWRITEMASK, 255);
			quad(320, 160, 380, 220, 8000, 8000, 0xffff0000);
			expect_rectangle(320, 160, 380, 220, 0xffffffffu, 0xff606060);
			D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
			D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 1);
			D3DDevice_SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATER);
			D3DDevice_SetRenderState(D3DRS_ALPHAREF, 0x7f);
			D3DDevice_SetRenderState(D3DRS_STENCILFUNC, D3DCMP_EQUAL);
			D3DDevice_SetRenderState(D3DRS_STENCILFAIL, D3DSTENCILOP_REPLACE);
			D3DDevice_SetRenderState(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
			D3DDevice_SetRenderState(D3DRS_STENCILREF, 5);
			quad(390, 160, 440, 220, 1000, 1000, 0x40c02020);
			quad(450, 160, 500, 220, 1000, 1000, 0xffc02020);
			D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
			stencil_mode(0);
			same = backend_holds_expected();
			if (!same)
				show_difference("stencil operations");
			stencils = port_backend_read_depth_buffer(words, bytes) == bytes;
			struct check const more[] = { { 350, 190, 7 }, { 415, 190, 0 }, { 475, 190, 5 }, { 385, 190, 0 } };
			for (unsigned i = 0; stencils && i < sizeof(more) / sizeof(more[0]); i++)
			{
				DWORD word = *(DWORD *)(words + ((size_t)more[i].y * g_width + more[i].x) * 4);
				if ((word & 0xff) != more[i].stencil)
				{
					printf("stencil at %ld %ld: %02lx, not %02lx\n", more[i].x, more[i].y, (unsigned long)(word & 0xff),
						(unsigned long)more[i].stencil);
					stencils = false;
				}
			}
			if (stencils)
				stencils = (*(DWORD *)(words + ((size_t)190 * g_width + 350) * 4) >> 8) == 3000;
			TEST_CHECK("pixel", "the depth-fail operation replaces the stencil under a quad the depth test keeps out; with "
				"the alpha test on, a pixel it drops leaves the stencil and one it keeps takes the fail operation",
				same && stencils);
			free(words);
		}
		{
			/* a cube map as the game makes one (function_0159b0: the cube
			   type, one size), each face locked and filled: the face in the
			   red, the column in the green, the row in the blue. The mode 3
			   program reads it at stage 0's coordinates as a direction; the
			   test's own table gives the texel: the direction's largest part
			   chooses the face, the other two over it the place */
			D3DCubeTexture *cube = (D3DCubeTexture *)D3DDevice_CreateTexture2(4, 4, 1, 1, 0, (D3DFORMAT)0x06,
				D3DRTYPE_CUBETEXTURE);
			TEST_CHECK("pixel", "a cube map (4 x 4, six faces) is made and its faces lock", cube != NULL);
			for (DWORD face = 0; cube && face < 6; face++)
			{
				D3DLOCKED_RECT locked;
				D3DCubeTexture_LockRect(cube, face, 0, &locked, NULL, 0);
				for (DWORD y = 0; y < 4; y++)
					for (DWORD x = 0; x < 4; x++)
						((DWORD *)locked.pBits)[swizzled(x, y, 4, 4)] = cube_texel(face, x, y);
				D3DCubeTexture_UnlockRect(cube, face, 0);
			}
			struct lookup { float x, y, z; DWORD face, column, row; } const lookups[] = {
				{ 1.0f, 0.6f, 0.3f, 0, 1, 0 }, { -1.0f, 0.6f, 0.3f, 1, 2, 0 }, { 0.3f, 1.0f, 0.6f, 2, 2, 3 },
				{ 0.3f, -1.0f, 0.6f, 3, 2, 0 }, { 0.3f, 0.6f, 1.0f, 4, 2, 0 }, { 0.3f, 0.6f, -1.0f, 5, 1, 0 },
				{ 4.0f, 2.4f, 1.2f, 0, 1, 0 }, { -0.25f, -0.15f, 0.075f, 1, 2, 3 } };
			D3DDevice_SetTexture(0, (D3DBaseTexture *)cube);
			sampler_states(0, 1);
			plain_program(3, 8);
			for (unsigned i = 0; i < sizeof(lookups) / sizeof(lookups[0]); i++)
			{
				float const sets[4][4] = { { lookups[i].x, lookups[i].y, lookups[i].z, 1.0f }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 },
					{ 0, 0, 0, 0 } };
				long x = 40 + 14 * (long)i;
				coordinate_quad((float)x, 260, (float)x + 10, 270, sets);
				expect_rectangle(x, 260, x + 10, 270, 0xffffffffu, cube_texel(lookups[i].face, lookups[i].column,
					lookups[i].row));
			}
			/* the same cube map through a header of the test's own, as the
			   game's map bitmaps come (a header the device did not make: the
			   faces found by their sizes, each rounded up to 128 bytes; a
			   4 x 4 face is 64) */
			static D3DCubeTexture own_cube;
			if (cube)
			{
				memcpy(&own_cube, cube, sizeof(own_cube));
				D3DDevice_SetTexture(0, (D3DBaseTexture *)&own_cube);
				for (unsigned i = 0; i < sizeof(lookups) / sizeof(lookups[0]); i++)
				{
					float const sets[4][4] = { { lookups[i].x, lookups[i].y, lookups[i].z, 1.0f }, { 0, 0, 0, 0 },
						{ 0, 0, 0, 0 }, { 0, 0, 0, 0 } };
					long x = 40 + 14 * (long)i;
					coordinate_quad((float)x, 300, (float)x + 10, 310, sets);
					expect_rectangle(x, 300, x + 10, 310, 0xffffffffu, cube_texel(lookups[i].face, lookups[i].column,
						lookups[i].row));
				}
				D3DDevice_SetTexture(0, (D3DBaseTexture *)cube);
			}
			bool same = backend_holds_expected();
			if (!same)
				show_difference("cube map");
			TEST_CHECK("pixel", "texture mode 3 reads a cube map at a direction: the largest part chooses one of the six "
				"faces, the other two the texel on it, whatever the direction's length; through the device's header "
				"and through one of the test's own", same);

			/* the dot-product modes. function_023540's program: a flat
			   texture on stage 0 whose texel is a vector (mapping 1: 0x8080ff
			   is 0, 0, 1), a dot product on stage 1, and stage 2's flat
			   texture read at stage 1's and stage 2's products (modes
			   0x2621, mappings 0x11) */
			static DWORD const normals[3] = { 0xffff8080, 0xff80ff80, 0xff8080ff };
			D3DTexture *vectors[3];
			for (int n = 0; n < 3; n++)
			{
				D3DLOCKED_RECT locked;
				vectors[n] = D3DDevice_CreateTexture2(2, 2, 1, 1, 0, (D3DFORMAT)0x06, D3DRTYPE_TEXTURE);
				D3DTexture_LockRect(vectors[n], 0, &locked, NULL, 0);
				for (DWORD i = 0; i < 4; i++)
					((DWORD *)locked.pBits)[i] = normals[n];
				D3DTexture_UnlockRect(vectors[n], 0);
			}
			D3DTexture *grid = D3DDevice_CreateTexture2(4, 4, 1, 1, 0, (D3DFORMAT)0x06, D3DRTYPE_TEXTURE);
			{
				D3DLOCKED_RECT locked;
				D3DTexture_LockRect(grid, 0, &locked, NULL, 0);
				for (DWORD y = 0; y < 4; y++)
					for (DWORD x = 0; x < 4; x++)
						((DWORD *)locked.pBits)[swizzled(x, y, 4, 4)] = cube_texel(6, x, y);
				D3DTexture_UnlockRect(grid, 0);
			}
			for (DWORD stage = 0; stage < 4; stage++)
				sampler_states(stage, 1);
			D3DDevice_SetTexture(0, (D3DBaseTexture *)vectors[2]);
			D3DDevice_SetTexture(2, (D3DBaseTexture *)grid);
			memset(&g_program, 0, sizeof(g_program));
			g_program.PSTextureModes = 0x2621;
			g_program.PSDotMapping = 0x11;
			g_program.PSCombinerCount = 0x11100;
			g_program.PSFinalCombinerInputsABCD = 0xa;
			g_program.PSFinalCombinerInputsEFG = 0x1a00;
			D3DDevice_SetPixelShaderProgram(&g_program);
			{
				/* the vector is 0, 0, 1: the products are the third
				   coordinates, 0.375 and 0.625: the texel in column 1, row 2 */
				float const sets[4][4] = { { 0.5f, 0.5f, 0, 1 }, { 9, 9, 0.375f, 0 }, { 9, 9, 0.625f, 0 }, { 0, 0, 0, 0 } };
				coordinate_quad(40, 280, 50, 290, sets);
				expect_rectangle(40, 280, 50, 290, 0xffffffffu, cube_texel(6, 1, 2));
				/* another vector (0, 1, 0): the second coordinates count */
				D3DDevice_SetTexture(0, (D3DBaseTexture *)vectors[1]);
				float const others[4][4] = { { 0.5f, 0.5f, 0, 1 }, { 9, 0.875f, 9, 0 }, { 9, 0.125f, 9, 0 }, { 0, 0, 0, 0 } };
				coordinate_quad(54, 280, 64, 290, others);
				expect_rectangle(54, 280, 64, 290, 0xffffffffu, cube_texel(6, 3, 0));
			}
			same = backend_holds_expected();
			if (!same)
				show_difference("dot products, flat");
			TEST_CHECK("pixel", "function_023540's texture modes (0x2621, mappings 0x11): stage 2's texture is read at the "
				"two dot products of stage 1's and stage 2's coordinates with stage 0's texel as a signed vector", same);
			/* the reflection modes: dot products on stages 1, 2 and 3 make a
			   vector; stage 2 (mode 11) reads its cube map at it, stage 3
			   (mode 12) at the eye's reflection about it, the eye being the
			   three stages' fourth coordinates */
			D3DDevice_SetTexture(2, (D3DBaseTexture *)cube);
			D3DDevice_SetTexture(3, (D3DBaseTexture *)cube);
			struct reflection { int vector; float rows[3][4]; DWORD at[3], mirrored[3]; } const reflections[] = {
				/* the vector 0, 0, 1 and rows whose third parts are 1, 0.6,
				   0.3: the direction 1, 0.6, 0.3; the eye 0, 1, 0 reflects
				   to 0.83, -0.50, 0.25 */
				{ 2, { { 9, 9, 1.0f, 0 }, { 9, 9, 0.6f, 1 }, { 9, 9, 0.3f, 0 } }, { 0, 1, 0 }, { 0, 1, 3 } },
				/* the vector 1, 0, 0 and rows whose first parts are 0.3, 1,
				   0.6: the direction 0.3, 1, 0.6; the eye 1, 0, 0 reflects
				   to -0.88, 0.41, 0.25 */
				{ 0, { { 0.3f, 9, 9, 1 }, { 1.0f, 9, 9, 0 }, { 0.6f, 9, 9, 0 } }, { 2, 2, 3 }, { 1, 2, 1 } } };
			for (unsigned i = 0; i < sizeof(reflections) / sizeof(reflections[0]); i++)
			{
				float sets[4][4] = { { 0.5f, 0.5f, 0, 1 } };
				for (int row = 0; row < 3; row++)
					for (int c = 0; c < 4; c++)
						sets[1 + row][c] = reflections[i].rows[row][c];
				D3DDevice_SetTexture(0, (D3DBaseTexture *)vectors[reflections[i].vector]);
				for (int output = 0; output < 2; output++)
				{
					long x = 80 + 28 * (long)i + 14 * output;
					DWORD const *texel = output ? reflections[i].mirrored : reflections[i].at;
					memset(&g_program, 0, sizeof(g_program));
					g_program.PSTextureModes = 1 | (17 << 5) | (11 << 10) | (12 << 15);
					g_program.PSDotMapping = 0x111;
					g_program.PSCombinerCount = 0x11100;
					g_program.PSFinalCombinerInputsABCD = 0xa + (DWORD)output;
					g_program.PSFinalCombinerInputsEFG = (0x1a + (DWORD)output) << 8;
					D3DDevice_SetPixelShaderProgram(&g_program);
					coordinate_quad((float)x, 280, (float)x + 10, 290, sets);
					expect_rectangle(x, 280, x + 10, 290, 0xffffffffu, cube_texel(texel[0], texel[1], texel[2]));
				}
			}
			same = backend_holds_expected();
			if (!same)
				show_difference("reflection modes");
			TEST_CHECK("pixel", "texture modes 17, 11 and 12: three dot products make a vector; stage 2 reads its cube map "
				"at the vector, stage 3 at the eye's reflection about it (the eye in the fourth coordinates)", same);
			for (DWORD stage = 0; stage < 4; stage++)
				D3DDevice_SetTexture(stage, NULL);
			for (int n = 0; n < 3; n++)
				D3DResource_Release(vectors[n]);
			D3DResource_Release(grid);
			if (cube)
				D3DResource_Release(cube);
		}
		{
			/* the mip levels. An 8 x 8 texture of four levels, each level in
			   one colour, across quads 32 pixels wide at one w: the texture
			   coordinate's change gives half a texel a pixel (magnified:
			   level 0), 2 (one level down), 4 (two), 16 (past the last: the
			   last). function_47ea0's filters: 1, 1, 1 (the nearest level)
			   or 2, 2, 2 (two levels weighed) */
			static DWORD const level_colors[4] = { 0xffc02020, 0xff20c020, 0xff2020c0, 0xffc0c020 };
			static float const texels_a_pixel[4] = { 0.5f, 2.0f, 4.0f, 16.0f };
			D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
			D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
			D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
			stencil_mode(0);
			D3DTexture *levels = D3DDevice_CreateTexture2(8, 8, 1, 4, 0, (D3DFORMAT)0x06, D3DRTYPE_TEXTURE);
			for (UINT level = 0; level < 4; level++)
			{
				D3DLOCKED_RECT locked;
				DWORD size = 8u >> level;
				D3DTexture_LockRect(levels, level, &locked, NULL, 0);
				for (DWORD i = 0; i < size * size; i++)
					((DWORD *)locked.pBits)[i] = level_colors[level];
				D3DTexture_UnlockRect(levels, level);
			}
			D3DDevice_SetTexture(0, (D3DBaseTexture *)levels);
			plain_program(1, 8);
			sampler_states(0, 1, 1);
			for (int i = 0; i < 4; i++)
			{
				long x = 40 + 40 * (long)i;
				slanted_quad((float)x, 330, (float)x + 32, 350, 1000, 1000, 0xffffffff, 0xffffffff, 0.0f,
					texels_a_pixel[i] * 4.0f);
				expect_rectangle(x, 330, x + 32, 350, 0xffffffffu, level_colors[i]);
			}
			bool same = backend_holds_expected();
			if (!same)
				show_difference("mip levels, the nearest");
			TEST_CHECK("pixel", "the mip levels with function_47ea0's point filters: half a texel a pixel reads level 0, "
				"2 texels a pixel level 1, 4 level 2, 16 the last level; each level where its lock gave it", same);
			/* the linear mip filter: 2 texels a pixel is level 1; two to the
			   power 1.25 and 1.5 weigh levels 1 and 2 a quarter and a half */
			sampler_states(0, 2, 1);
			{
				static float const rates[4] = { 0.5f, 2.0f, 2.37841423f, 2.82842712f };
				static DWORD const colors[4] = { 0xffc02020, 0xff20c020, 0xff209848, 0xff207070 };
				for (int i = 0; i < 4; i++)
				{
					long x = 220 + 40 * (long)i;
					slanted_quad((float)x, 330, (float)x + 32, 350, 1000, 1000, 0xffffffff, 0xffffffff, 0.0f,
						rates[i] * 4.0f);
					expect_rectangle(x, 330, x + 32, 350, 0xffffffffu, colors[i]);
				}
			}
			same = backend_holds_expected();
			if (!same)
				show_difference("mip levels, weighed");
			TEST_CHECK("pixel", "the linear mip filter weighs two levels: a quarter and a half of the way from level 1 "
				"to level 2 give those mixtures of their colours", same);
			/* no mip filter (function_21a80's 0): level 0 however small; the
			   largest level at 2: level 2 even where magnified; the level
			   bias, a float's bits: one level further, one level nearer */
			sampler_states(0, 1, 1);
			D3DDevice_SetTextureStageState(0, D3DTSS_MIPFILTER, D3DTEXF_NONE);
			slanted_quad(400, 330, 432, 350, 1000, 1000, 0xffffffff, 0xffffffff, 0.0f, 16.0f);
			expect_rectangle(400, 330, 432, 350, 0xffffffffu, level_colors[0]);
			sampler_states(0, 1, 1);
			D3DDevice_SetTextureStageState(0, D3DTSS_MAXMIPLEVEL, 2);
			slanted_quad(440, 330, 472, 350, 1000, 1000, 0xffffffff, 0xffffffff, 0.0f, 2.0f);
			expect_rectangle(440, 330, 472, 350, 0xffffffffu, level_colors[2]);
			sampler_states(0, 1, 1);
			{
				float bias = 1.0f;
				DWORD word;
				memcpy(&word, &bias, sizeof(word));
				D3DDevice_SetTextureStageState(0, D3DTSS_MIPMAPLODBIAS, word);
				slanted_quad(480, 330, 512, 350, 1000, 1000, 0xffffffff, 0xffffffff, 0.0f, 8.0f);
				expect_rectangle(480, 330, 512, 350, 0xffffffffu, level_colors[2]);
				bias = -1.0f;
				memcpy(&word, &bias, sizeof(word));
				D3DDevice_SetTextureStageState(0, D3DTSS_MIPMAPLODBIAS, word);
				slanted_quad(520, 330, 552, 350, 1000, 1000, 0xffffffff, 0xffffffff, 0.0f, 16.0f);
				expect_rectangle(520, 330, 552, 350, 0xffffffffu, level_colors[1]);
			}
			sampler_states(0, 1, 1);
			same = backend_holds_expected();
			if (!same)
				show_difference("mip filter none, largest level, level bias");
			TEST_CHECK("pixel", "no mip filter reads level 0 however small the texture is drawn; the largest level at 2 "
				"reads level 2 even where magnified; a level bias of 1 and of -1 moves one level", same);
			/* the level at each pixel where the quad goes into the depth: w
			   from 1000 at the left edge to 4000 at the right, 320 pixels,
			   the first coordinate from 0 to 80 (the texture 8 texels
			   across): the texels a pixel at a fraction t across are
			   8e6 / (4000 - 3000 t)^2, from a half to 8, and the nearest
			   level changes where that passes 2^0.5, 2^1.5 and 2^2.5 (t at
			   0.5405, 0.7727 and 0.9369; the pixels' middles past 412.97,
			   487.28 and 539.82). Worked out once for the triangle, the
			   level would be one level for each of the quad's halves */
			slanted_quad(240, 360, 560, 380, 1000, 4000, 0xffffffff, 0xffffffff, 0.0f, 80.0f);
			expect_rectangle(240, 360, 413, 380, 0xffffffffu, level_colors[0]);
			expect_rectangle(413, 360, 487, 380, 0xffffffffu, level_colors[1]);
			expect_rectangle(487, 360, 540, 380, 0xffffffffu, level_colors[2]);
			expect_rectangle(540, 360, 560, 380, 0xffffffffu, level_colors[3]);
			same = backend_holds_expected();
			if (!same)
				show_difference("mip levels at each pixel");
			TEST_CHECK("pixel", "where the texture coordinate is weighed through 1/w the mip level is worked out at "
				"each pixel: four levels across one quad, each changing where the texels a pixel pass its bound",
				same);
			D3DDevice_SetTexture(0, NULL);
			D3DResource_Release(levels);
			/* a texture the game makes itself over its map's pixel data
			   (texture_cache_bitmap_build_texture's header words): the levels
			   one after the other with nothing between (function_135a30) */
			{
				static DWORD const own_colors[4] = { 0xff804020, 0xff208040, 0xff402080, 0xff808020 };
				DWORD *texels = (DWORD *)port_video_alloc(85 * 4, 0x1000);
				D3DTexture made;
				DWORD at = 0;
				for (int level = 0; texels && level < 4; level++)
					for (DWORD i = 0; i < (64u >> (2 * level)); i++)
						texels[at++] = own_colors[level];
				memset(&made, 0, sizeof(made));
				made.Common = 0x40001;
				made.Format = 9 | ((2 | (0x06 << 4)) << 4) | (4 << 16) | (3 << 20) | (3 << 24);
				made.Data = texels ? port_video_physical(texels) & 0xfffffff : 0;
				D3DDevice_SetTexture(0, (D3DBaseTexture *)&made);
				for (int i = 0; i < 4; i++)
				{
					long x = 40 + 40 * (long)i;
					slanted_quad((float)x, 360, (float)x + 32, 380, 1000, 1000, 0xffffffff, 0xffffffff, 0.0f,
						texels_a_pixel[i] * 4.0f);
					expect_rectangle(x, 360, x + 32, 380, 0xffffffffu, own_colors[i]);
				}
				same = texels != NULL && backend_holds_expected();
				if (!same)
					show_difference("mip levels of a texture the game made");
				TEST_CHECK("pixel", "a texture header built as texture_cache_bitmap_build_texture builds it: its levels "
					"are read one after the other in the pixel data, as function_135a30 finds them", same);
				D3DDevice_SetTexture(0, NULL);
			}
			/* border colours of the stage's own. The game passes a
			   material's border colour (unknown_020560.cpp) and sets
			   0x46000000 itself (unknown_254200.cpp); the first level's
			   draws read a texture with a transparent white border. A 4 x 4
			   texture in one colour under the border address mode: the
			   first coordinate from -1 to 1 across a quad reads the border
			   in its left half; and a quarter of a texel into the texture
			   under the linear filter, three quarters of the border */
			{
				static DWORD const borders[3] = { 0xff40c080, 0x00ffffff, 0x46000000 };
				D3DTexture *flat = D3DDevice_CreateTexture2(4, 4, 1, 1, 0, (D3DFORMAT)0x06, D3DRTYPE_TEXTURE);
				D3DLOCKED_RECT locked;
				D3DTexture_LockRect(flat, 0, &locked, NULL, 0);
				for (DWORD i = 0; i < 16; i++)
					((DWORD *)locked.pBits)[i] = 0xffc02020;
				D3DTexture_UnlockRect(flat, 0);
				D3DDevice_SetTexture(0, (D3DBaseTexture *)flat);
				plain_program(1, 8);
				sampler_states(0, 1, 4);
				for (int i = 0; i < 3; i++)
				{
					long x = 40 + 40 * (long)i;
					D3DDevice_SetTextureStageState(0, D3DTSS_BORDERCOLOR, borders[i]);
					slanted_quad((float)x, 450, (float)x + 32, 470, 1000, 1000, 0xffffffff, 0xffffffff, -1.0f, 1.0f);
					expect_rectangle(x, 450, x + 16, 470, 0xffffffffu, borders[i]);
					expect_rectangle(x + 16, 450, x + 32, 470, 0xffffffffu, 0xffc02020);
				}
				sampler_states(0, 2, 4);
				D3DDevice_SetTextureStageState(0, D3DTSS_BORDERCOLOR, 0xff404040);
				slanted_quad(160, 450, 192, 470, 1000, 1000, 0xffffffff, 0xffffffff, -0.0625f, -0.0625f);
				expect_rectangle(160, 450, 192, 470, 0xffffffffu, 0xff603838);
				same = backend_holds_expected();
				if (!same)
					show_difference("border colours");
				TEST_CHECK("pixel", "a border colour of the stage's own (opaque, transparent white, unknown_254200.cpp's "
					"0x46000000): outside the texture the border colour, inside the texel, and under the linear filter "
					"the two weighed", same);
				D3DDevice_SetTextureStageState(0, D3DTSS_BORDERCOLOR, 0);
				sampler_states(0, 1, 1);
				D3DDevice_SetTexture(0, NULL);
				D3DResource_Release(flat);
			}
		}
		{
			/* fog. The game turns fog on at start-up (unknown_01cf50.cpp),
			   sets the fog colour (unknown_03bcb0.cpp) and nothing else of
			   it: the factor is the vertex program's fog output (output 5),
			   which a pixel program reads as the fog register's alpha in its
			   final combiner. The test's program with one instruction more,
			   register 13 to the fog output; the pixel program mixes the
			   vertex colour and the fog colour by the factor (A the fog
			   register's alpha, B the vertex colour, C the fog colour) */
			static DWORD fogged[1 + 9 * 4];
			static int const registers[5] = { 8, 10, 11, 12, 13 };
			static int const outputs[5] = { 9, 10, 11, 12, 5 };
			static float const factors[5] = { 1.0f, 0.0f, 0.25f, 2.0f, -1.0f };
			static DWORD const colors[5] = { 0xffffffff, 0xff2040c0, 0xff5870d0, 0xffffffff, 0xff2040c0 };
			fogged[0] = 9u << 16;
			for (int i = 0; i < 5; i++)
			{
				fogged[1 + 4 * i] = 0;
				fogged[2 + 4 * i] = (1u << 21) | ((DWORD)registers[i] << 9) | 0x1bu;
				fogged[3 + 4 * i] = 2u << 26;
				fogged[4 + 4 * i] = (0xfu << 12) | (1u << 11) | ((DWORD)outputs[i] << 3);
			}
			own_program_tail(fogged + 21);
			D3DDevice_LoadVertexShaderProgram(fogged, 0);
			D3DDevice_SelectVertexShaderDirect(NULL, 0);
			D3DDevice_SetRenderState(D3DRS_FOGENABLE, 1);
			D3DDevice_SetRenderState(D3DRS_FOGCOLOR, 0x002040c0);
			memset(&g_program, 0, sizeof(g_program));
			g_program.PSCombinerCount = 0x11100;
			g_program.PSFinalCombinerInputsABCD = (0x13u << 24) | (0x04u << 16) | (0x03u << 8);
			g_program.PSFinalCombinerInputsEFG = 0x14u << 8;
			D3DDevice_SetPixelShaderProgram(&g_program);
			for (int i = 0; i < 5; i++)
			{
				long x = 40 + 40 * (long)i;
				D3DDevice_SetVertexData4f(13, factors[i], 0.0f, 0.0f, 1.0f);
				quad((float)x, 390, (float)x + 32, 410, 1000, 1000, 0xffffffff);
				expect_rectangle(x, 390, x + 32, 410, 0xffffffffu, colors[i]);
			}
			bool same = backend_holds_expected();
			if (!same)
				show_difference("fog factors");
			TEST_CHECK("pixel", "fog: the vertex program's fog output is the fog register's alpha; a final combiner that "
				"mixes by it gives the pixel at 1, the fog colour at 0, a quarter of the pixel at 0.25, and keeps the "
				"factor within 0 to 1", same);
			/* the factor from 0 at the left edge (w 1000) to 1 at the right
			   (w 9000) is weighed through 1/w as the colours are: a place a
			   fraction t across is t / (9 - 8 t) along, so three quarters of
			   the way across the factor is a quarter */
			D3DDevice_Begin(D3DPT_QUADLIST);
			D3DDevice_SetVertexData4f(13, 0.0f, 0.0f, 0.0f, 1.0f);
			corner(280, 390, 1000, 0xffffffff);
			D3DDevice_SetVertexData4f(13, 1.0f, 0.0f, 0.0f, 1.0f);
			corner(600, 390, 9000, 0xffffffff);
			corner(600, 410, 9000, 0xffffffff);
			D3DDevice_SetVertexData4f(13, 0.0f, 0.0f, 0.0f, 1.0f);
			corner(280, 410, 1000, 0xffffffff);
			D3DDevice_End();
			{
				bool weighed = true;
				unsigned bytes = g_width * g_height * 4;
				port_backend_read_back_buffer(g_read, bytes);
				for (long y = 390; y < 410; y++)
					for (long x = 280; x < 600; x++)
					{
						float t = ((float)(x - 280) + 0.5f) / 320.0f, factor = t / (9.0f - 8.0f * t);
						DWORD got = read_pixel(x, y);
						long red = (long)((got >> 16) & 0xff), green = (long)((got >> 8) & 0xff), blue = (long)(got & 0xff);
						long want_red = (long)(factor * 255.0f + (1.0f - factor) * 32.0f + 0.5f);
						long want_green = (long)(factor * 255.0f + (1.0f - factor) * 64.0f + 0.5f);
						long want_blue = (long)(factor * 255.0f + (1.0f - factor) * 192.0f + 0.5f);
						if (red < want_red - 1 || red > want_red + 1 || green < want_green - 1 || green > want_green + 1 ||
							blue < want_blue - 1 || blue > want_blue + 1 || (got >> 24) != 0xff)
							weighed = false;
						g_expected[y * g_width + x] = got;
					}
				TEST_CHECK("pixel", "the fog factor across a quad that goes into the depth is weighed through 1/w, as "
					"the colours are: a quarter of the way to the pixel's own colour three quarters of the way across",
					weighed);
			}
			/* fog off (D3DRS_FOGENABLE 0), and a vertex program that writes
			   no fog output: the factor is 1, the pixel as it is */
			D3DDevice_SetRenderState(D3DRS_FOGENABLE, 0);
			D3DDevice_SetVertexData4f(13, 0.0f, 0.0f, 0.0f, 1.0f);
			quad(40, 420, 72, 440, 1000, 1000, 0xffffffff);
			expect_rectangle(40, 420, 72, 440, 0xffffffffu, 0xffffffff);
			D3DDevice_SetRenderState(D3DRS_FOGENABLE, 1);
			{
				/* the same program without the instruction that writes the
				   fog output */
				static DWORD unfogged[1 + 8 * 4];
				unfogged[0] = 8u << 16;
				memcpy(unfogged + 1, fogged + 1, 16 * sizeof(DWORD));
				own_program_tail(unfogged + 17);
				D3DDevice_LoadVertexShaderProgram(unfogged, 0);
				D3DDevice_SelectVertexShaderDirect(NULL, 0);
			}
			quad(80, 420, 112, 440, 1000, 1000, 0xffffffff);
			expect_rectangle(80, 420, 112, 440, 0xffffffffu, 0xffffffff);
			same = backend_holds_expected();
			if (!same)
				show_difference("fog off, no fog output");
			TEST_CHECK("pixel", "with fog off, or under a vertex program that writes no fog output, the factor is 1: the "
				"pixel as it is", same);
		}
		D3DDevice_Swap(0);
		g_frames++;
		printf("frame %d %lu %lu %08lx\n", g_frames, (unsigned long)g_width, (unsigned long)g_height,
			(unsigned long)checksum((unsigned char const *)g_expected, g_width * g_height * 4));
	}

	/* ---- the totals ---- */
	{
		unsigned long counts[8];
		port_backend_counts(counts);
		TEST_CHECK("pixel", "with the check, every presented frame's image was compared with the memory: none differed "
			"by more than one step in a byte",
			counts[6] == (checking ? (unsigned long)g_frames : 0) && counts[7] == 0);
		{
			/* the backend's pixel stage: with the backend on every draw
			   through the pixel stage is the backend's, none left to the
			   software path; only frame 5's off-grid glyphs one step apart */
			unsigned long c[PORT_VULKAN_PIXEL_COUNTS];
			port_vulkan_pixel_counts(c);
			TEST_CHECK("pixel", drawing ? "the backend drew every draw through the pixel stage (textures, programs, "
				"blends, the alpha, depth and stencil tests, 1/w), leaving none to the software path" :
				"without the backend no draw goes through its pixel stage",
				drawing ? c[0] > 50 && c[1] + c[2] + c[3] + c[4] + c[5] == 0 : c[0] == 0);
			TEST_CHECK("pixel", "with the check, the frames one step apart in more than a few pixels: frame 5's alone; "
				"no depth buffer a depth step apart (the test's depths come out exact)",
				c[14] == (checking ? 1u : 0u) && c[15] == 0);
			printf("backend pixel stage: %lu draws, %lu left to the software path, %lu texture images, %lu uploads, "
				"%lu samplers, %lu pipelines; checked pixels one step apart %lu, two to four %lu, more %lu\n", c[0],
				c[1] + c[2] + c[3] + c[4] + c[5], c[6], c[7], c[8], c[9], c[11], c[12], c[13]);
		}
		{
			/* the backend makes each shape of pixel stage drawn (the
			   program's words, the texture modes, the alpha test, the depth
			   on w) into a host shader: the host device takes them all */
			unsigned long shaders[3];
			port_vulkan_shader_counts(shaders);
			TEST_CHECK("pixel", drawing ? "the host device took every pixel stage shape drawn as a shader, refusing none" :
				"without the backend no pixel stage shape is made into a host shader",
				drawing ? shaders[0] > 0 && shaders[1] == 0 && shaders[2] == 0 : shaders[0] == 0);
			printf("pixel stage shapes made into host shaders: %lu (refused %lu)\n", shaders[0], shaders[1]);
		}
		D3DResource_Release(g_font);
		D3DResource_Release(g_back);
		D3DResource_Release(g_depth);
		D3DDevice_Release();
	}
	printf("done %d failures\n", test_failures);
	return test_failures ? 1 : 0;
}
