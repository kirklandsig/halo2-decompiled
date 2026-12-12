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
   depth words known. */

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
		D3DDevice_Swap(0);
		g_frames++;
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
		/* 0: v9 to the colour output (3) */
		own[1] = 0;
		own[2] = (1u << 21) | (9u << 9) | 0x1bu;
		own[3] = 2u << 26;
		own[4] = (0xfu << 12) | (1u << 11) | (3u << 3);
		/* 4: v0 to temporary 12, the position */
		own[5] = 0;
		own[6] = (1u << 21) | (0u << 9) | 0x1bu;
		own[7] = 2u << 26;
		own[8] = (0xfu << 24) | (12u << 20);
		/* 8: the position's x, y and z times constant 10 (the scale);
		   with it the reciprocal of temporary 12's w (into temporary 1) */
		own[9] = 0;
		own[10] = (3u << 25) | (2u << 21) | (10u << 13) | 0x1bu;
		own[11] = (12u << 28) | (1u << 26) | (3u << 11) | (0x1bu << 17) | (0xffu << 2) | 3u;
		own[12] = (1u << 28) | (1u << 16) | (0xeu << 12) | (1u << 11) | (0u << 3);
		/* 12: the position times temporary 1's w, plus constant 11 (the
		   centre); the last */
		own[13] = 0;
		own[14] = (4u << 21) | (11u << 13) | 0x1bu;
		own[15] = (12u << 28) | (1u << 26) | (1u << 11) | (1u << 13) | (0xffu << 17) | (0x1bu << 2);
		own[16] = (3u << 28) | (0xeu << 12) | (1u << 11) | (0u << 3) | 1u;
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
		struct local
		{
			/* a corner before the division: the place that lands on x, y
			   in the window at that w */
			static void corner(float x, float y, float w, DWORD color)
			{
				D3DDevice_SetVertexDataColor(9, color);
				D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (x - 320.5f) * w / 320.0f, (y - 240.5f) * w / -240.0f, 0.0f, w);
			}
			/* a quad with corners in the window and a w at its left and
			   right edges */
			static void quad(float x0, float y0, float x1, float y1, float w_left, float w_right, DWORD color)
			{
				D3DDevice_Begin(D3DPT_QUADLIST);
				corner(x0, y0, w_left, color);
				corner(x1, y0, w_right, color);
				corner(x1, y1, w_right, color);
				corner(x0, y1, w_left, color);
				D3DDevice_End();
			}
		};
		/* far, nearer, then farther than both: the nearer wins wherever
		   they meet, whatever the order */
		local::quad(40, 40, 200, 140, 4000, 4000, 0xffc02020);
		local::quad(120, 80, 280, 180, 2000, 2000, 0xff20c020);
		local::quad(20, 20, 300, 200, 6000, 6000, 0xff2020c0);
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
		local::quad(120, 80, 280, 180, 2000, 2000, 0xffe0e020);
		local::quad(20, 20, 300, 200, 5999, 5999, 0xffffffff);
		expect_rectangle(120, 80, 280, 180, 0xffffffffu, 0xffe0e020);
		TEST_CHECK("pixel", "a second pass with the equal test over the same corners draws exactly the first pass's "
			"visible pixels; another depth draws none", backend_holds_expected());
		/* w across a quad is weighed through one over w: a quad from w
		   1000 at its left edge to 9000 at its right crosses a flat one at
		   3000 three quarters of the way (one quarter if w itself were
		   weighed on the screen) */
		D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
		D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
		local::quad(100, 300, 300, 360, 3000, 3000, 0xff20c0c0);
		local::quad(100, 300, 300, 360, 1000, 9000, 0xffc020c0);
		expect_rectangle(100, 300, 250, 360, 0xffffffffu, 0xffc020c0);
		expect_rectangle(250, 300, 300, 360, 0xffffffffu, 0xff20c0c0);
		/* beyond the far plane, wholly nearer than the near one: not
		   drawn */
		local::quad(400, 300, 500, 360, 20000000.0f, 20000000.0f, 0xffffffff);
		local::quad(520, 300, 600, 360, 50, 50, 0xffffffff);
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
		D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
		D3DDevice_Swap(0);
		g_frames++;
		printf("frame %d %lu %lu %08lx\n", g_frames, (unsigned long)g_width, (unsigned long)g_height,
			(unsigned long)checksum((unsigned char const *)g_expected, g_width * g_height * 4));
	}

	/* ---- the totals ---- */
	{
		unsigned long counts[8];
		port_backend_counts(counts);
		TEST_CHECK("pixel", "with the check, every presented frame's image was compared with the memory: none differed",
			counts[6] == (checking ? (unsigned long)g_frames : 0) && counts[7] == 0);
		(void)drawing;
		D3DResource_Release(g_font);
		D3DResource_Release(g_back);
		D3DResource_Release(g_depth);
		D3DDevice_Release();
	}
	printf("done %d failures\n", test_failures);
	return test_failures ? 1 : 0;
}
