/* port/graphics/pixel_test.cpp: tests of the pixel stage (graphics_pixel.c):
   textures, the game's pixel program words, the alpha test, the blend and
   the cull mode, drawn the way the game draws its loading text:
   interface_quad_set_material's vertex constants for a 640 x 480 window (its transform
   rows at 81 and the texture scale at 85, its six registers at 86),
   render_view_set_constants's window registers, the game's built-in vertex program
   (g_vertex_shader_builtin_code, copied by test.py into game_program.h), and each glyph as
   interface_quad_draw_corners sends it: a fan of four corners, each the colour
   (register 9), the texture coordinate (register 3) and the place
   (register 0). port/graphics/test.py runs it as it runs draw_test.cpp:
   headless, with the Vulkan backend (which hands these draws to the
   software path), with the backend's check, and so on.

   Frame 4 is one the test computes itself, byte for byte (test.py
   compares the frame file): the font texture as font_render_cache_initialize makes it
   and font_render_cache_add_character fills it (format 0x1d, linear, a 0x0fff border) with
   interface_quad_set_material's pixel program, blend and states, through the linear
   filter and through the point filter; a swizzled 32-bit texture, a
   palette texture and a compressed block; blend modes from render_state_set_blend_mode's
   tables; the alpha test; the cull mode; the pixel program's input and
   output mappings and its final combiner. Frame 5 has text with partial
   alphas at a place off the pixel grid: no copy, the test checks what the
   text's callers rely on (opaque glyph pixels in the glyph's colour, the
   transparent border leaving the frame alone) and prints a checksum,
   which must be the same in every run. Frame 6 is the depth test as the
   game's 3D draws set it (w in 24-bit depth units), every pixel and the
   depth words known, then two visibility tests over it as visibility_slots_draw
   makes them (its push words, the draw, the end call, the result: the
   pixels the draw passed the depth test with). Frame 7: a texture and colours across a quad that
   goes into the depth (weighed through 1/w), the stencil test in
   render_state_set_stencil_mode's modes, a cube map's six faces, the dot-product
   texture modes (light_transfer_set_section_offsets's program, and the two reflection
   modes), the mip levels (at each pixel where a quad goes into the
   depth), and the levels of a cube map and of the dot-product reads, whose
   place is worked out at the pixel. Frame 8: 300 large triangles, most of
   them with corners far outside the window, whose pixels must be the same
   from both paths. Frame 9: random texels through the linear and point
   filters between texels, under the four address modes, magnified and
   minified, with the alpha test: the same from both paths too. Frame 10:
   random sources blended over random ground under every blend factor and
   operation: the same from both paths where the backend's shaders blend
   themselves. */

#include "test.h"
#include "game_program.h"   /* g_vertex_shader_builtin_code's words as game_program (test.py) */

extern "C" char *__cdecl getenv(char const *name);

extern "C" void *__cdecl malloc(unsigned int size);
extern "C" void *__cdecl memset(void *block, int value, unsigned int size);
extern "C" int __cdecl memcmp(const void *a, const void *b, unsigned int size);
extern "C" int __cdecl strncmp(const char *a, const char *b, unsigned int size);
extern "C" char *__cdecl strstr(const char *text, const char *part);
/* round 352: the host C library's, for the textures' compare switch */
extern "C" char *__cdecl getenv(const char *name);
extern "C" int __cdecl strcmp(const char *a, const char *b);

static void *g_device;
static D3DSurface *g_back;
static D3DSurface *g_depth;
/* round 348: frame 7's swizzled target read as a texture, kept past the
   frame's present so that the check compares the backend's image of it
   with the memory there */
static D3DTexture *g_swizzled_read;
static DWORD const g_width = 640, g_height = 480;
static DWORD *g_expected;
static unsigned char *g_read;
static int g_frames;
static D3DPIXELSHADERDEF g_program;   /* filled again for each draw, as the game fills g_render_pixel_shader_definition */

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

/* render_view_set_constants's window registers (-86 and -85) and interface_quad_set_material's for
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

/* interface_quad_draw_corners: one glyph's quad, a fan of four corners going round
   clockwise on the screen (text_draw_glyph_quad's order) */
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

/* interface_quad_set_material's states for the text (not preserved), with
   render_state_set_blend_mode's blend mode 0 */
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

/* interface_quad_set_material's sampler states on a stage: the address modes 3 (not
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

/* interface_quad_set_material's pixel program for a material with a texture on stage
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

/* the font: 256 x 256 (font_render_cache_initialize: bitmap format 9, flags 0x810, so
   linear: g_texture_hardware_format_table[1][9] = 0x1d), filled by font_render_cache_add_character's rule: the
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

/* bitmap_get_swizzled_offsets's order, walked side by side: a column bit, then a row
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
   temporary 12; its x, y and z times constant 10 (render_view_set_constants's scale,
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

/* render_state_set_stencil_mode's stencil modes 1 to 6, as it sets them */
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

/* a volume's texel as the test fills it (round 343): the column in the
   red, the row in the green, the slice in the blue, steps of 60 so two
   neighbours weighed by a half are a whole byte */
static DWORD volume_texel(DWORD x, DWORD y, DWORD z)
{
	return 0xff000000u | ((x * 60 + 10) << 16) | ((y * 60 + 10) << 8) | (z * 60 + 10);
}

/* a swizzled volume's order, as the public descriptions of the graphics
   unit give it: a column bit, a row bit and a slice bit in turn from the
   lowest, while each side has bits */
static DWORD swizzled3(DWORD x, DWORD y, DWORD z, DWORD width, DWORD height, DWORD depth)
{
	DWORD offset = 0;
	int place = 0;
	for (DWORD bit = 1; bit < width || bit < height || bit < depth; bit <<= 1)
	{
		if (bit < width)
			offset |= ((x & bit) ? 1u : 0u) << place++;
		if (bit < height)
			offset |= ((y & bit) ? 1u : 0u) << place++;
		if (bit < depth)
			offset |= ((z & bit) ? 1u : 0u) << place++;
	}
	return offset;
}

/* a cube map with levels as the test fills it, each level of each face in
   one colour: the face in the red, the level in the green (falling) and
   in the blue (rising), so two levels weighed give a colour between */
static DWORD level_texel(DWORD face, DWORD level)
{
	return 0xff000000u | ((face * 40 + 20) << 16) | ((0xc0 - level * 0x20) << 8) | (0x20 + level * 0x20);
}

/* a quad whose four texture coordinate sets are one at its left edge and
   another at its right, each edge at its own w (registers 8, 10, 11 and
   12, as coordinate_quad) */
static void edge_quad(float x0, float y0, float x1, float y1, float w_left, float w_right, float const left[4][4],
	float const right[4][4])
{
	static int const registers[4] = { 8, 10, 11, 12 };
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
		D3DDevice_SetVertexData4f(registers[i], left[i][0], left[i][1], left[i][2], left[i][3]);
	corner(x0, y0, w_left, 0xffffffff);
	for (int i = 0; i < 4; i++)
		D3DDevice_SetVertexData4f(registers[i], right[i][0], right[i][1], right[i][2], right[i][3]);
	corner(x1, y0, w_right, 0xffffffff);
	corner(x1, y1, w_right, 0xffffffff);
	for (int i = 0; i < 4; i++)
		D3DDevice_SetVertexData4f(registers[i], left[i][0], left[i][1], left[i][2], left[i][3]);
	corner(x0, y1, w_left, 0xffffffff);
	D3DDevice_End();
}

/* runs of levels along a row of pixels from x: each run's length and the
   colour expected in it */
struct level_run { long length; DWORD color; };
static void expect_runs(long x, long y0, long y1, struct level_run const *runs, int count)
{
	for (int i = 0; i < count; i++)
	{
		expect_rectangle(x, y0, x + runs[i].length, y1, 0xffffffffu, runs[i].color);
		x += runs[i].length;
	}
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
	/* what a card may lack: the exact count of a visibility test's pixels
	   and compute shaders. The software path and the memory stand in */
	bool counting = drawing && port_vulkan_queries_precise() != 0;
	bool computing = drawing && port_vulkan_computes() != 0;
	printf("card counts %d computes %d\n", counting, computing);      /* for test.py */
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

	if (getenv("PIXEL_TEST_SHAPE_FIRST"))
	{
		/* round 373, for test.py's test of the shapes kept from run to run:
		   one shape no other draw here has (through a stipple pattern), so
		   that every shape after it has another number than in a run
		   without it; the clear below takes its pixels */
		static DWORD pattern[32];
		pattern[0] = 1;
		set_text_registers(1.0f, 1.0f);
		text_states();
		D3DDevice_SetStipple(pattern);
		D3DDevice_SetRenderState(D3DRS_STIPPLEENABLE, 1);
		solid(0, 0, 64, 64, 0xffffffff);
		D3DDevice_SetRenderState(D3DRS_STIPPLEENABLE, 0);
	}

	/* ---- frame 1 to 3: nothing to check yet, the device's first frames;
	   each cleared, as the device flips (round 349: the back buffer is
	   the other memory after each Swap) ---- */
	for (int i = 0; i < 3; i++)
	{
		clear(0xff000000);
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
		TEST_CHECK("pixel", "interface_quad_set_material's text: the font's opaque texels in the glyph's colour, the transparent "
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
		TEST_CHECK("pixel", "the program is copied at the call: the caller's later change to g_render_pixel_shader_definition's words does not "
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
		TEST_CHECK("pixel", "a glyph's partial alphas blend: source alpha, one minus source alpha, added (render_state_set_blend_mode "
			"mode 0), within one step", same && blended);
	}
	{
		/* a swizzled 32-bit texture, 8 x 4, in bitmap_get_swizzled_offsets's order, its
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
		TEST_CHECK("pixel", "a swizzled texture is read in bitmap_get_swizzled_offsets's order, its coordinates in fractions of its "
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
		/* a point sprite as the weather draws its points (view_projection_and_weather.cpp:
		   point sprites on, a point's size through the vertex program;
		   weather_particles_set_shader's pixel program for points: stage 3 reads a flat
		   texture, and the colour is the vertex colour times that texel):
		   the sprite's texture coordinates run across the square on stage 3,
		   0, 0 at its top left, so a 4 x 4 texture point-filtered over a
		   point 8 pixels square gives each texel 2 x 2 pixels. The program
		   is the test's own: v3's first part to the point size output (6),
		   then the game's ending (own_program_tail) */
		D3DTexture *sprite = D3DDevice_CreateTexture2(4, 4, 1, 1, 0, (D3DFORMAT)0x06, D3DRTYPE_TEXTURE);
		D3DLOCKED_RECT locked;
		D3DTexture_LockRect(sprite, 0, &locked, NULL, 0);
		for (DWORD y = 0; y < 4; y++)
			for (DWORD x = 0; x < 4; x++)
				((DWORD *)locked.pBits)[swizzled(x, y, 4, 4)] = 0xff000000u | ((x * 80 + 10) << 16) | ((y * 70 + 5) << 8) |
					(x * 16 + y * 4);
		D3DTexture_UnlockRect(sprite, 0);
		static DWORD sized[1 + 5 * 4];
		sized[0] = 5u << 16;
		sized[1] = 0;
		sized[2] = (1u << 21) | (3u << 9) | 0x1bu;
		sized[3] = 2u << 26;
		sized[4] = (0xfu << 12) | (1u << 11) | (6u << 3);
		own_program_tail(sized + 5);
		D3DDevice_LoadVertexShaderProgram(sized, 0);
		D3DDevice_SelectVertexShaderDirect(NULL, 0);
		set_text_registers(1.0f, 1.0f);
		/* weather_particles_set_shader (points) */
		memset(&g_program, 0, sizeof(g_program));
		g_program.PSCombinerCount = 0x11101;
		g_program.PSTextureModes = 1u << 15;
		g_program.PSAlphaOutputs[0] = 0xc0;
		g_program.PSRGBOutputs[0] = 0xc0;
		g_program.PSRGBInputs[0] = 0xc4cb0000;
		g_program.PSAlphaInputs[0] = 0xd4db1010;
		g_program.PSC0Mapping = 0xffffffff;
		g_program.PSC1Mapping = 0xffffffff;
		g_program.PSFinalCombinerInputsABCD = 0x0c200000;
		g_program.PSFinalCombinerInputsEFG = 0x1c80;
		g_program.PSFinalCombinerConstants = 0x1ff;
		D3DDevice_SetPixelShaderProgram(&g_program);
		D3DDevice_SetTexture(3, (D3DBaseTexture *)sprite);
		sampler_states(3, 1);
		D3DDevice_SetRenderState(D3DRS_POINTSPRITEENABLE, TRUE);
		D3DDevice_Begin(D3DPT_POINTLIST);
		D3DDevice_SetVertexData4f(3, 8.0f, 0.0f, 0.0f, 1.0f);
		corner(404.0f, 124.0f, 1.0f, 0xffffffff);
		D3DDevice_End();
		D3DDevice_SetRenderState(D3DRS_POINTSPRITEENABLE, FALSE);
		for (DWORD y = 0; y < 8; y++)
			for (DWORD x = 0; x < 8; x++)
				expect_pixel(400 + x, 120 + y, 0xffffffffu, 0xff000000u | (((x / 2) * 80 + 10) << 16) |
					(((y / 2) * 70 + 5) << 8) | ((x / 2) * 16 + (y / 2) * 4));
		bool same = backend_holds_expected();
		if (!same)
			show_difference("point sprite");
		TEST_CHECK("pixel", "a point sprite 8 pixels square (the program's point size): stage 3's coordinates run "
			"across it from its top left, each texel of a 4 x 4 texture over 2 x 2 pixels (weather_particles_set_shader's program "
			"for points)", same);
		D3DDevice_SetTexture(3, NULL);
		D3DResource_Release(sprite);
		/* the program and pixel program the blocks after it draw with */
		D3DDevice_LoadVertexShaderProgram(game_program, 0);
		D3DDevice_SelectVertexShaderDirect(NULL, 0);
		plain_program(1, 8);
	}
	{
		/* a palette texture (0x0b, swizzled 4 x 4) through the stage's
		   palette (palette_create_from_colors's 256 colours, size 3), and a compressed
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
		/* render_state_set_blend_mode's blend modes over a known ground, with colours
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
			"smaller), 6 (the larger) of render_state_set_blend_mode's tables", same);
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
		TEST_CHECK("pixel", "the cull mode 0x901 keeps text_draw_glyph_quad's clockwise corners and drops the anticlockwise; "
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
	{
		/* the general stages' constants set as states between draws of one
		   program, as shader_submit_changed_pixel_constants sends those that changed (lane 7's
		   round 351): 10 and the stage for the first constant, 18 and the
		   stage for the second. R0 = C0 + C1 on stage 0, times stage 0's
		   alpha plus C0 on stage 1, each with a byte of its own; then the
		   last stage's second constant, which no stage here reads, and the
		   state past the sixteen, which must not reach the word after them
		   (stage 0's alpha would be 0). The program set again brings its own
		   constants back */
		static struct { DWORD state, value, color; } const steps[5] = {
			{ 10, 0xff400000, 0xff401010 }, { 18, 0xff005000, 0xff405010 }, { 11, 0xff000060, 0xff405060 },
			{ 25, 0xffffffff, 0xff405060 }, { 26, 0xc, 0xff405060 }
		};
		memset(&g_program, 0, sizeof(g_program));
		g_program.PSCombinerCount = 0x11102;
		g_program.PSConstant0[0] = 0xff100000u;
		g_program.PSConstant1[0] = 0xff001000u;
		g_program.PSConstant0[1] = 0xff000010u;
		g_program.PSRGBInputs[0] = 0x01200220;
		g_program.PSRGBOutputs[0] = 0xc00;
		g_program.PSRGBInputs[1] = 0x0c1c0120;
		g_program.PSRGBOutputs[1] = 0xc00;
		g_program.PSAlphaInputs[0] = 0x11300000;
		g_program.PSAlphaOutputs[0] = 0xc0;
		g_program.PSAlphaInputs[1] = 0x1c300000;
		g_program.PSAlphaOutputs[1] = 0xc0;
		g_program.PSFinalCombinerInputsABCD = 0xc;
		g_program.PSFinalCombinerInputsEFG = 0x1c00;
		D3DDevice_SetPixelShaderProgram(&g_program);
		solid(520, 100, 524, 110, 0xffffffff);
		expect_rectangle(520, 100, 524, 110, 0x00ffffffu, 0xff101010);
		for (int i = 0; i < 5; i++)
		{
			DWORD left = 524 + 4 * i;
			D3DDevice_SetRenderState((D3DRENDERSTATETYPE)steps[i].state, steps[i].value);
			solid(left, 100, left + 4, 110, 0xffffffff);
			expect_rectangle(left, 100, left + 4, 110, 0x00ffffffu, steps[i].color);
		}
		D3DDevice_SetPixelShaderProgram(&g_program);
		solid(544, 100, 548, 110, 0xffffffff);
		expect_rectangle(544, 100, 548, 110, 0x00ffffffu, 0xff101010);
		bool same = backend_holds_expected();
		if (!same)
			show_difference("constants as states");
		TEST_CHECK("pixel", "a general stage's constants set as states after the program (shader_submit_changed_pixel_constants) are the next "
			"draw's, and the program set again brings its own back", same);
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
			/* since round 342 the backend's shaders blend themselves where
			   the host device reads its colour attachment in the order the
			   pixels are drawn: then not one pixel apart */
			TEST_CHECK("pixel", "the back buffer's memory holds the frame the backend drew, through a lock (with the "
				"check: the software path's frame, its blended glyph pixels at most one step apart where the host "
				"device blends, none where the shaders blend themselves)",
				checking && !port_vulkan_blending_shapes() ? most <= 1 : apart == 0);
		}
		D3DDevice_Swap(0);
		g_frames++;
	}

	/* ---- before frame 6: a render target read as a texture, as the game
	   reads its own (render_target_create makes linear headers over them, and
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

	/* ---- round 351: a render target read as a texture by a draw into
	   that same target, as the game draws over the back buffer with the
	   back buffer's own pixels on a stage (a scratch print in the game
	   found one such draw in every frame of the title menus). The 64 x
	   32 texture's surface gets the two clears again
	   and then a quad over its right half that reads its left half
	   through stage 0; drawn on the back buffer after, both halves hold
	   the two clears. With the backend on, the draw reads a copy of the
	   target's image that the host device makes: no image comes to the
	   memory for it ---- */
	{
		D3DTexture *texture = D3DDevice_CreateTexture2(64, 32, 1, 1, 0, (D3DFORMAT)0x12, D3DRTYPE_TEXTURE);
		D3DSurface *level = texture ? D3DTexture_GetSurfaceLevel2(texture, 0) : NULL;
		unsigned long carry_before[7], carry_after[7], targets_before[8], targets_after[8];
		bool read = false;
		port_vulkan_carry_counts(carry_before);
		port_backend_counts(targets_before);
		memcpy(carry_after, carry_before, sizeof(carry_after));
		memcpy(targets_after, targets_before, sizeof(targets_after));
		if (level)
		{
			D3DDevice_SetRenderTarget(level, NULL);
			set_viewport(0, 0, 64, 32);
			D3DDevice_Clear(0, NULL, 0xf0, 0xff204080, 1.0f, 0);
			set_viewport(8, 4, 16, 8);
			D3DDevice_Clear(0, NULL, 0xf0, 0x80c0a060, 1.0f, 0);
			set_viewport(0, 0, 64, 32);
			set_text_registers(1.0f, 1.0f);
			text_states();
			D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
			D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
			sampler_states(0, 1);
			plain_program(1, 8);
			D3DDevice_SetTexture(0, (D3DBaseTexture *)texture);
			glyph(32, 0, 32, 32, 0, 0, 0xffffffff);
			port_vulkan_carry_counts(carry_after);
			port_backend_counts(targets_after);
			D3DDevice_SetRenderTarget(g_back, g_depth);
			clear(0xff000000);
			glyph(200, 100, 64, 32, 0, 0, 0xffffffff);
			port_backend_read_back_buffer(g_read, g_width * g_height * 4);
			read = true;
			for (long y = 0; y < 32; y++)
				for (long x = 0; x < 64; x++)
					if (read_pixel(200 + x, 100 + y) !=
						((x % 32 >= 8 && x % 32 < 24 && y >= 4 && y < 12) ? 0x80c0a060u : 0xff204080u))
						read = false;
			D3DDevice_SetTexture(0, NULL);
			D3DResource_Release(level);
		}
		if (texture)
			D3DResource_Release(texture);
		TEST_CHECK("pixel", drawing ? "a render target read as a texture by a draw into that same target: its right half "
			"holds what its left half held, read from a copy of the target's image made on the host device, with no "
			"image copied to the memory for it" : "a render target read as a texture by a draw into that same target: "
			"its right half holds what its left half held",
			read && (drawing ? carry_after[5] == carry_before[5] + 1 &&
				(checking || targets_after[4] == targets_before[4]) : carry_after[5] == carry_before[5]));
		printf("note a target read by a draw into it: copies made on the host device %lu, images copied to the memory "
			"%lu\n", carry_after[5] - carry_before[5], targets_after[4] - targets_before[4]);
	}

	/* ---- round 352: the depth buffer's memory read as a linear 32-bit
	   colour texture of its own size and pitch, as the title menus' draw
	   that reads the back buffer on one stage reads it on another, once a
	   frame: each texel is the depth buffer's word there (the 24-bit depth
	   above the stencil byte), read as blue (the stencil), green, red and
	   alpha. The depth and stencil are cleared to two values (all of them,
	   then a rectangle), and a 64 x 32 corner of the texture is drawn on
	   the back buffer on whole pixels, point read, with no blend and no
	   alpha test: each pixel must hold the word the depth buffer's memory
	   holds there, as a lock gives it after. With the backend on the words
	   are made from the depth image on the host device: no image comes to
	   the memory for the read (one comes at the lock) ---- */
	{
		static D3DTexture words;
		D3DLOCKED_RECT locked;
		unsigned long made_before[2], made_after[2], targets_before[8], targets_after[8];
		bool read = true;
		DWORD wrong = 0, first_got = 0, first_wanted = 0;
		memset(&words, 0, sizeof(words));
		words.Common = 0x40001;
		words.Data = g_depth->Data;
		words.Format = 0x11229;          /* linear, flat, 0x12 (32 bits, with alpha), one level */
		words.Size = ((g_width * 4 / 64 - 1) << 24) | ((g_height - 1) << 12) | (g_width - 1);
		port_vulkan_depth_colour_counts(made_before);
		port_backend_counts(targets_before);
		D3DDevice_SetRenderTarget(g_back, g_depth);
		set_viewport(0, 0, g_width, g_height);
		D3DDevice_Clear(0, NULL, 1 | 2, 0, 0.25f, 0x5a);
		set_viewport(16, 8, 32, 16);
		D3DDevice_Clear(0, NULL, 1 | 2, 0, 0.75f, 0xa5);
		clear(0xff000000);
		set_text_registers(1.0f, 1.0f);
		text_states();
		D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
		D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
		D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
		sampler_states(0, 1);
		plain_program(1, 8);
		D3DDevice_SetTexture(0, (D3DBaseTexture *)&words);
		glyph(200, 100, 64, 32, 0, 0, 0xffffffff);
		D3DDevice_SetTexture(0, NULL);
		port_vulkan_depth_colour_counts(made_after);
		port_backend_counts(targets_after);
		port_backend_read_back_buffer(g_read, g_width * g_height * 4);
		D3DSurface_LockRect(g_depth, &locked, NULL, 0);
		for (long y = 0; y < 32; y++)
			for (long x = 0; x < 64; x++)
			{
				DWORD wanted = ((DWORD const *)((BYTE const *)locked.pBits + y * locked.Pitch))[x];
				if (read_pixel(200 + x, 100 + y) != wanted)
				{
					if (!wrong++)
					{
						first_got = read_pixel(200 + x, 100 + y);
						first_wanted = wanted;
					}
					read = false;
				}
			}
		/* the two cleared values are both in the corner read */
		read = read && ((DWORD const *)locked.pBits)[0] != ((DWORD const *)((BYTE const *)locked.pBits +
			10 * locked.Pitch))[20];
		TEST_CHECK("pixel", computing ? "the depth buffer's memory read as a 32-bit colour texture: each pixel holds the "
			"depth buffer's word, the words made from the depth image on the host device, with no image copied to "
			"the memory for the read" : "the depth buffer's memory read as a 32-bit colour texture: each pixel holds "
			"the depth buffer's word",
			read && (computing ? made_after[0] == made_before[0] + 1 && targets_after[4] == targets_before[4] :
				made_after[0] == made_before[0]));
		printf("note the depth buffer read as a colour texture: words made on the host device %lu, left to the memory "
			"%lu, images copied to the memory before the lock %lu; %lu pixels wrong (the first %08lx, wanted %08lx)\n",
			made_after[0] - made_before[0], made_after[1] - made_before[1], targets_after[4] - targets_before[4],
			(unsigned long)wrong, (unsigned long)first_got, (unsigned long)first_wanted);
	}

	/* ---- round 353: a depth target's image parked for a colour target
	   over its memory, as the title menus put a 160 x 120 colour target
	   over the first light pass's 512 x 512 shadow map in every frame:
	   the memory beneath keeps the depth target's words where the colour
	   target does not draw. A 64 x 32 depth target over a texture's memory
	   gets two clears (all of it, then a rectangle) and is locked once for
	   its words, then gets the same two clears again; a 64 x 16 colour
	   target over the same memory (the depth target's first 16 rows) gets
	   a quad, with no clear. A lock of the memory then holds the quad's
	   colour where it drew and the depth target's words everywhere else.
	   With the backend on, the depth image's words are carried on the host
	   device when the colour target comes: no image comes to the memory
	   before the lock ---- */
	{
		D3DTexture *memory = D3DDevice_CreateTexture2(64, 32, 1, 1, 0, (D3DFORMAT)0x12, D3DRTYPE_TEXTURE);
		static D3DSurface depth_surface, colour_surface, strip_surface;
		static DWORD depth_words[64 * 32];
		D3DLOCKED_RECT locked;
		unsigned long carried_before = port_vulkan_depth_carried(), carried_after = carried_before;
		unsigned long targets_before[8], targets_drawn[8];
		bool words = memory != NULL;
		DWORD wrong = 0, first_got = 0, first_wanted = 0;
		memset(&depth_surface, 0, sizeof(depth_surface));
		depth_surface.Common = 0x50001;
		depth_surface.Data = memory ? memory->Data : 0;
		depth_surface.Format = 0x12e29;
		depth_surface.Size = (3u << 24) | (31u << 12) | 63u;
		colour_surface = depth_surface;
		colour_surface.Format = 0x11229;
		strip_surface = colour_surface;
		strip_surface.Size = (3u << 24) | (15u << 12) | 63u;
		port_backend_counts(targets_before);
		memcpy(targets_drawn, targets_before, sizeof(targets_drawn));
		if (memory)
		{
			for (int pass = 0; pass < 2; pass++)
			{
				D3DDevice_SetRenderTarget(&colour_surface, &depth_surface);
				set_viewport(0, 0, 64, 32);
				D3DDevice_Clear(0, NULL, 1 | 2, 0, 0.25f, 0x5a);
				set_viewport(16, 8, 32, 16);
				D3DDevice_Clear(0, NULL, 1 | 2, 0, 0.75f, 0xa5);
				if (pass == 0)
				{
					/* the depth target's words, as a lock gives them */
					D3DDevice_SetRenderTarget(g_back, g_depth);
					D3DTexture_LockRect(memory, 0, &locked, NULL, 0);
					for (int y = 0; y < 32; y++)
						memcpy(depth_words + y * 64, (BYTE const *)locked.pBits + y * locked.Pitch, 64 * 4);
					D3DTexture_UnlockRect(memory, 0);
				}
			}
			port_backend_counts(targets_before);
			carried_before = port_vulkan_depth_carried();
			D3DDevice_SetRenderTarget(&strip_surface, NULL);
			set_viewport(0, 0, 64, 16);
			D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
			D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
			D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
			D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
			D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
			D3DDevice_SetTexture(0, NULL);
			set_text_registers(1.0f, 1.0f);
			plain_program(0, 4);
			solid(8, 2, 24, 6, 0xff3366cc);
			D3DDevice_SetRenderTarget(g_back, g_depth);
			set_viewport(0, 0, g_width, g_height);
			carried_after = port_vulkan_depth_carried();
			port_backend_counts(targets_drawn);
			D3DTexture_LockRect(memory, 0, &locked, NULL, 0);
			for (int y = 0; y < 32; y++)
				for (int x = 0; x < 64; x++)
				{
					DWORD got = ((DWORD const *)((BYTE const *)locked.pBits + y * locked.Pitch))[x];
					bool in_quad = x >= 8 && x < 24 && y >= 2 && y < 6;
					DWORD wanted = in_quad ? 0xff3366ccu : depth_words[y * 64 + x];
					bool same = got == wanted;
					if (in_quad)
					{
						same = true;
						for (int shift = 0; shift < 32; shift += 8)
						{
							int a = (int)((got >> shift) & 0xff), b = (int)((wanted >> shift) & 0xff);
							if (a - b > 1 || b - a > 1)
								same = false;
						}
					}
					if (!same)
					{
						if (!wrong++)
						{
							first_got = got;
							first_wanted = wanted;
						}
						words = false;
					}
				}
			D3DTexture_UnlockRect(memory, 0);
			/* the two depth clears differ, so the words do */
			words = words && depth_words[0] != depth_words[10 * 64 + 20];
			D3DDevice_SetRenderState(D3DRS_CULLMODE, 0x901);
			plain_program(3, 8);
			D3DResource_Release(memory);
		}
		TEST_CHECK("pixel", computing && !checking ? "a depth target's image parked for a colour target over its memory: "
			"the memory holds the colour target's quad where it drew and the depth target's words elsewhere, the depth "
			"image's words carried on the host device, with no image copied to the memory before the lock" :
			"a depth target's image parked for a colour target over its memory: the memory holds the colour target's "
			"quad where it drew and the depth target's words elsewhere",
			words && (computing && !checking ? carried_after == carried_before + 1 &&
				targets_drawn[4] == targets_before[4] : carried_after == carried_before));
		printf("note a depth image parked: words carried on the host device %lu, images copied to the memory before the "
			"lock %lu; %lu words wrong (the first %08lx, wanted %08lx)\n", carried_after - carried_before,
			targets_drawn[4] - targets_before[4], (unsigned long)wrong, (unsigned long)first_got,
			(unsigned long)first_wanted);
	}

	/* ---- round 352: a texture whose bytes are written again between two
	   draws of a frame, through the pointer its lock gave before the first
	   (no lock between), as the game may write a texture it reads: each
	   draw reads the bytes the memory held when it was drawn. Round 357
	   (lane 2's request 2 of its round 242): before the second write the
	   test waits until the device is done with the texture, as the game
	   does before it writes over or frees a texture's memory
	   (render_target_release waits while an entry's textures are busy, through
	   D3DResource_IsBusy, render_targets_update frees an entry only when none
	   is, and fixup_group_release_resources waits through
	   BlockUntilNotBusy); a write with no wait would race the console's
	   own drawing, and the software path's queued draws
	   (HALO2_PORT_RASTER_QUEUE) are drawn at that wait. A 64 x 32 linear texture drawn on whole pixels, point read,
	   then a row of it and its last texel written, then drawn again
	   beside. With the backend on its image is filled at both draws: each
	   texture's bytes are compared at a draw with the copy the backend
	   kept when it last filled the image (since round 352; their hash at
	   each draw with HALO2_PORT_VULKAN_TEXTURE_COMPARE=0, as before) ---- */
	{
		D3DTexture *texture = D3DDevice_CreateTexture2(64, 32, 1, 1, 0, (D3DFORMAT)0x12, D3DRTYPE_TEXTURE);
		D3DLOCKED_RECT locked;
		unsigned long before[PORT_VULKAN_PIXEL_COUNTS], after[PORT_VULKAN_PIXEL_COUNTS], compared_before[4],
			compared_after[4];
		char const *compare = getenv("HALO2_PORT_VULKAN_TEXTURE_COMPARE");
		bool comparing = !(compare && !strcmp(compare, "0"));
		bool read = false;
		DWORD wrong = 0;
		port_vulkan_pixel_counts(before);
		port_vulkan_texture_compare_counts(compared_before);
		if (texture)
		{
			D3DTexture_LockRect(texture, 0, &locked, NULL, 0);
			for (long y = 0; y < 32; y++)
				for (long x = 0; x < 64; x++)
					((DWORD *)((BYTE *)locked.pBits + y * locked.Pitch))[x] =
						0xff000000u | ((DWORD)x * 4 << 16) | ((DWORD)y * 8 << 8) | 0x40;
			D3DTexture_UnlockRect(texture, 0);
			D3DDevice_SetRenderTarget(g_back, g_depth);
			clear(0xff000000);
			set_text_registers(1.0f, 1.0f);
			text_states();
			D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
			D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
			D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
			sampler_states(0, 1);
			plain_program(1, 8);
			D3DDevice_SetTexture(0, (D3DBaseTexture *)texture);
			glyph(200, 100, 64, 32, 0, 0, 0xffffffff);
			D3DResource_BlockUntilNotBusy((D3DResource *)texture);
			for (long x = 0; x < 64; x++)
				((DWORD *)((BYTE *)locked.pBits + 5 * locked.Pitch))[x] = 0xff10c040u + (DWORD)x;
			((DWORD *)((BYTE *)locked.pBits + 31 * locked.Pitch))[63] = 0xff0000ffu;
			glyph(300, 100, 64, 32, 0, 0, 0xffffffff);
			D3DDevice_SetTexture(0, NULL);
			port_backend_read_back_buffer(g_read, g_width * g_height * 4);
			read = true;
			for (long y = 0; y < 32; y++)
				for (long x = 0; x < 64; x++)
				{
					DWORD first = 0xff000000u | ((DWORD)x * 4 << 16) | ((DWORD)y * 8 << 8) | 0x40;
					DWORD second = y == 5 ? 0xff10c040u + (DWORD)x : (y == 31 && x == 63) ? 0xff0000ffu : first;
					if (read_pixel(200 + x, 100 + y) != first)
						wrong++;
					if (read_pixel(300 + x, 100 + y) != second)
						wrong++;
				}
			read = wrong == 0;
			D3DResource_Release(texture);
		}
		port_vulkan_pixel_counts(after);
		port_vulkan_texture_compare_counts(compared_after);
		TEST_CHECK("pixel", drawing ? "a texture written again between two draws of a frame: each draw reads the bytes "
			"it was drawn with, the image filled at both (the bytes compared with the kept copy, or with the switch "
			"hashed)" : "a texture written again between two draws of a frame: each draw reads the bytes it was drawn "
			"with",
			read && (drawing ? after[7] == before[7] + 2 && (comparing ? compared_after[1] > compared_before[1] &&
				compared_after[3] > 0 : compared_after[0] == compared_before[0]) : after[7] == before[7]));
		printf("note a texture written again between two draws: images filled %lu, compares %lu, of them changed %lu, "
			"bytes kept %lu; %lu pixels wrong\n", after[7] - before[7], compared_after[0] - compared_before[0],
			compared_after[1] - compared_before[1], compared_after[3], (unsigned long)wrong);
	}

	/* ---- round 362: a busy test marks the tested texture's own memory
	   alone. Two 64 x 32 linear textures, A and B, each drawn on whole
	   pixels, point read; then A's busy test answers not busy and A's
	   rows are written with no other wait between (as the texture cache
	   fills a block it let go once texture_cache_entry_busy said no, or
	   render_targets_update reuses an entry's data); then both drawn again
	   beside. Then a busy test of a header of type 0 over A's last page
	   (A is two pages; a common word of one reference, as
	   fixup_group_has_resource's vertex words), other rows of A written
	   (in both pages), and both drawn a third
	   time. Each draw reads the bytes the memory holds then. With the
	   backend on, A's image is filled at each of its three draws (its
	   bytes compared with the kept copy, changed) and B's once: its
	   second draw's compare is left out (the epoch stands for it), and its
	   third compared (the type 0 test moved the whole epoch). With
	   HALO2_PORT_VULKAN_BUSY_OWN=0 every busy test moves the whole epoch,
	   so B's second draw is compared too; with it at 2 the type 0 test
	   marks its first page alone (A's last), so B's third compare is left out
	   too. test.py checks the counts by run (the "busy own" line) ---- */
	{
		D3DTexture *a = D3DDevice_CreateTexture2(64, 32, 1, 1, 0, (D3DFORMAT)0x12, D3DRTYPE_TEXTURE);
		D3DTexture *b = D3DDevice_CreateTexture2(64, 32, 1, 1, 0, (D3DFORMAT)0x12, D3DRTYPE_TEXTURE);
		D3DLOCKED_RECT locked_a, locked_b;
		unsigned long before[PORT_VULKAN_PIXEL_COUNTS], after[PORT_VULKAN_PIXEL_COUNTS], compared_before[4],
			compared_after[4];
		unsigned long long epochs_before[4] = {0, 0, 0, 0}, epochs_after[4] = {0, 0, 0, 0}, busy_before[5],
			busy_after[5];
		bool read = false, answers = false;
		DWORD wrong = 0;
		port_vulkan_pixel_counts(before);
		port_vulkan_texture_compare_counts(compared_before);
		port_vulkan_texture_epoch_counts(epochs_before);
		port_busy_counts(busy_before);
		if (a && b)
		{
			D3DTexture_LockRect(a, 0, &locked_a, NULL, 0);
			D3DTexture_LockRect(b, 0, &locked_b, NULL, 0);
			for (long y = 0; y < 32; y++)
				for (long x = 0; x < 64; x++)
				{
					((DWORD *)((BYTE *)locked_a.pBits + y * locked_a.Pitch))[x] =
						0xff000000u | ((DWORD)x * 4 << 16) | ((DWORD)y * 8 << 8) | 0x20;
					((DWORD *)((BYTE *)locked_b.pBits + y * locked_b.Pitch))[x] =
						0xff000000u | ((DWORD)y * 8 << 16) | ((DWORD)x * 4 << 8) | 0x80;
				}
			D3DTexture_UnlockRect(a, 0);
			D3DTexture_UnlockRect(b, 0);
			D3DDevice_SetRenderTarget(g_back, g_depth);
			clear(0xff000000);
			set_text_registers(1.0f, 1.0f);
			text_states();
			D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
			D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
			D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
			sampler_states(0, 1);
			plain_program(1, 8);
			D3DDevice_SetTexture(0, (D3DBaseTexture *)a);
			glyph(100, 100, 64, 32, 0, 0, 0xffffffff);
			D3DDevice_SetTexture(0, (D3DBaseTexture *)b);
			glyph(100, 200, 64, 32, 0, 0, 0xffffffff);
			/* A's busy test, then A's rows written */
			answers = D3DResource_IsBusy((D3DResource *)a) == FALSE;
			for (long y = 0; y < 32; y += 3)
				for (long x = 0; x < 64; x++)
					((DWORD *)((BYTE *)locked_a.pBits + y * locked_a.Pitch))[x] = 0xff20a0c0u + (DWORD)x;
			D3DDevice_SetTexture(0, (D3DBaseTexture *)a);
			glyph(200, 100, 64, 32, 0, 0, 0xffffffff);
			D3DDevice_SetTexture(0, (D3DBaseTexture *)b);
			glyph(200, 200, 64, 32, 0, 0, 0xffffffff);
			/* a busy test of a header of type 0 over A's last page (the
			   whole epoch, or with the switch at 2 that page), then other
			   rows of A written */
			{
				D3DResource words;
				words.Common = 1;
				words.Data = a->Data + 4096;
				words.Lock = 0;
				answers = answers && D3DResource_IsBusy(&words) == FALSE;
			}
			for (long y = 1; y < 32; y += 3)
				for (long x = 0; x < 64; x++)
					((DWORD *)((BYTE *)locked_a.pBits + y * locked_a.Pitch))[x] = 0xff6040e0u + (DWORD)x;
			D3DDevice_SetTexture(0, (D3DBaseTexture *)a);
			glyph(300, 100, 64, 32, 0, 0, 0xffffffff);
			D3DDevice_SetTexture(0, (D3DBaseTexture *)b);
			glyph(300, 200, 64, 32, 0, 0, 0xffffffff);
			D3DDevice_SetTexture(0, NULL);
			port_backend_read_back_buffer(g_read, g_width * g_height * 4);
			read = true;
			for (long y = 0; y < 32; y++)
				for (long x = 0; x < 64; x++)
				{
					DWORD first = 0xff000000u | ((DWORD)x * 4 << 16) | ((DWORD)y * 8 << 8) | 0x20;
					DWORD second = y % 3 == 0 ? 0xff20a0c0u + (DWORD)x : first;
					DWORD third = y % 3 == 1 ? 0xff6040e0u + (DWORD)x : second;
					DWORD other = 0xff000000u | ((DWORD)y * 8 << 16) | ((DWORD)x * 4 << 8) | 0x80;
					wrong += read_pixel(100 + x, 100 + y) != first;
					wrong += read_pixel(200 + x, 100 + y) != second;
					wrong += read_pixel(300 + x, 100 + y) != third;
					wrong += read_pixel(100 + x, 200 + y) != other;
					wrong += read_pixel(200 + x, 200 + y) != other;
					wrong += read_pixel(300 + x, 200 + y) != other;
				}
			read = wrong == 0;
			D3DResource_Release(a);
			D3DResource_Release(b);
		}
		port_vulkan_pixel_counts(after);
		port_vulkan_texture_compare_counts(compared_after);
		port_vulkan_texture_epoch_counts(epochs_after);
		port_busy_counts(busy_after);
		TEST_CHECK("pixel", drawing ? "a busy test, then the tested texture's memory written: each draw reads the bytes "
			"the memory holds (the tested texture's image filled again, the other's not)" : "a busy test, then the "
			"tested texture's memory written: each draw reads the bytes the memory holds",
			answers && read && (drawing ? after[7] == before[7] + 4 : after[7] == before[7]));
		/* the left-out compares, compares, textures marked, busy tests of a
		   texture marking its own memory, of type 0 and of any other kind
		   moving the whole epoch, of type 0 marking its first page */
		printf("busy own %llu %lu %llu %llu %llu %llu %llu\n", epochs_after[0] - epochs_before[0],
			compared_after[0] - compared_before[0], busy_after[1] - busy_before[1], busy_after[0] - busy_before[0],
			busy_after[2] - busy_before[2], busy_after[3] - busy_before[3], busy_after[4] - busy_before[4]);
		printf("note a busy test, then the tested texture's memory written: images filled %lu, compares %lu (left out "
			"%llu), kept textures marked %llu; busy tests of a texture on its own memory %llu, of type 0 and of other "
			"kinds on the whole epoch %llu and %llu, of type 0 on its first page %llu; %lu pixels wrong\n",
			after[7] - before[7], compared_after[0] - compared_before[0], epochs_after[0] - epochs_before[0],
			busy_after[1] - busy_before[1], busy_after[0] - busy_before[0], busy_after[2] - busy_before[2],
			busy_after[3] - busy_before[3], busy_after[4] - busy_before[4], (unsigned long)wrong);
	}

	/* ---- round 363: a lock is the wait before the game's own writes.
	   Since round 363 a present leaves the memory's epoch where it is, so
	   the lock is all that stands between a texture's draw and its next
	   one when the game writes it (round 363's reading: every write of the
	   game's own into a texture's memory follows a lock in the same
	   function). A 64 x 32 linear texture C, drawn once; then locked as
	   bitmap_lock_pixels locks the font cache's glyphs (no unlock after) and
	   a row and a texel written, with no other wait or clear before the
	   next draw, and drawn again beside; then locked as placeholder_textures_create
	   does (lock, write, unlock), another row written, and drawn a third
	   time. Each draw reads the bytes the memory holds then; with the
	   backend on, C's image is filled at each of its three draws ---- */
	{
		D3DTexture *c = D3DDevice_CreateTexture2(64, 32, 1, 1, 0, (D3DFORMAT)0x12, D3DRTYPE_TEXTURE);
		D3DLOCKED_RECT locked;
		unsigned long before[PORT_VULKAN_PIXEL_COUNTS], after[PORT_VULKAN_PIXEL_COUNTS];
		bool read = false;
		DWORD wrong = 0;
		port_vulkan_pixel_counts(before);
		if (c)
		{
			D3DTexture_LockRect(c, 0, &locked, NULL, 0);
			for (long y = 0; y < 32; y++)
				for (long x = 0; x < 64; x++)
					((DWORD *)((BYTE *)locked.pBits + y * locked.Pitch))[x] =
						0xff000000u | ((DWORD)x * 4 << 16) | ((DWORD)y * 8 << 8) | 0x60;
			D3DTexture_UnlockRect(c, 0);
			D3DDevice_SetRenderTarget(g_back, g_depth);
			clear(0xff000000);
			set_text_registers(1.0f, 1.0f);
			text_states();
			D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
			D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
			D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
			sampler_states(0, 1);
			plain_program(1, 8);
			D3DDevice_SetTexture(0, (D3DBaseTexture *)c);
			glyph(100, 300, 64, 32, 0, 0, 0xffffffff);
			/* bitmap_lock_pixels's lock: the bits, then the rows, no unlock */
			D3DTexture_LockRect(c, 0, &locked, NULL, D3DLOCK_NOOVERWRITE);
			for (long x = 0; x < 64; x++)
				((DWORD *)((BYTE *)locked.pBits + 9 * locked.Pitch))[x] = 0xff40e020u + (DWORD)x;
			((DWORD *)((BYTE *)locked.pBits + 30 * locked.Pitch))[2] = 0xffff00ffu;
			glyph(200, 300, 64, 32, 0, 0, 0xffffffff);
			/* placeholder_textures_create's: lock, write, unlock */
			D3DTexture_LockRect(c, 0, &locked, NULL, 0);
			for (long x = 0; x < 64; x++)
				((DWORD *)((BYTE *)locked.pBits + 20 * locked.Pitch))[x] = 0xffc02080u + (DWORD)x;
			D3DTexture_UnlockRect(c, 0);
			glyph(300, 300, 64, 32, 0, 0, 0xffffffff);
			D3DDevice_SetTexture(0, NULL);
			port_backend_read_back_buffer(g_read, g_width * g_height * 4);
			for (long y = 0; y < 32; y++)
				for (long x = 0; x < 64; x++)
				{
					DWORD first = 0xff000000u | ((DWORD)x * 4 << 16) | ((DWORD)y * 8 << 8) | 0x60;
					DWORD second = y == 9 ? 0xff40e020u + (DWORD)x : (y == 30 && x == 2) ? 0xffff00ffu : first;
					DWORD third = y == 20 ? 0xffc02080u + (DWORD)x : second;
					wrong += read_pixel(100 + x, 300 + y) != first;
					wrong += read_pixel(200 + x, 300 + y) != second;
					wrong += read_pixel(300 + x, 300 + y) != third;
				}
			read = wrong == 0;
			D3DResource_Release(c);
		}
		port_vulkan_pixel_counts(after);
		TEST_CHECK("pixel", drawing ? "a texture locked and written between two draws, with no other wait: each draw "
			"reads the bytes the memory holds (the image filled at each of the three)" : "a texture locked and written "
			"between two draws, with no other wait: each draw reads the bytes the memory holds",
			read && (drawing ? after[7] == before[7] + 3 : after[7] == before[7]));
		printf("note a texture locked and written between two draws: images filled %lu; %lu pixels wrong\n",
			after[7] - before[7], (unsigned long)wrong);
	}

	/* ---- frame 6: the depth test, as the game's 3D draws set it
	   (function_043a40, function_02b400: D3DRS_ZENABLE 2, w in the 24-bit
	   units depth_range_apply_parameters's clip planes give, the far plane 16777215).
	   A program of the test's own ends as the game's programs do: the
	   place (v0) into the position, then the window transform with
	   render_view_set_constants's registers -86 and -85 (constants 10 and 11) and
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
		/* the visibility tests over this depth buffer, as visibility_slots_draw
		   makes them: its two push words (0x17c8: 1 clears the pixel
		   count, 0x17cc: 1 counts), the slot's draw, the end call with
		   index slot * 3 + set, the result read later. The first draw is
		   lens_flare_draw_test_quad's (no colour or depth write, w less or equal, no
		   cull, no blend, no alpha test): a square at w 3000 over 0, 0 to
		   320, 240, which every depth there passes but the w 2000 quad's
		   (160 x 100): 76,800 - 16,000 = 60,800 pixels. The second as
		   water_draw_visibility_quad adds the stencil (always, replace with 0): 100, 60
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
			bool backend_counted = counting ? after[4] - before[4] >= 2 && after[5] - before[5] == after[4] - before[4] &&
				after[6] == before[6] : after[4] == before[4];
			TEST_CHECK("pixel", counting ? "the backend counted the tests' pixels with host queries, every one read and none "
				"lost; with the check the two paths' counts are the same" : "without the backend, or a card that counts "
				"exactly, no query is made",
				backend_counted && after[2] == before[2] && after[0] - before[0] == 2 && after[1] - before[1] == 2);
			printf("visibility tests: %lu ended, %lu read, %lu different (largest %lu), queries %lu made %lu read %lu "
				"lost\n", after[0], after[1], after[2], after[3], after[4], after[5], after[6]);
			D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
		}
		/* what is laid on a surface (decal_layer_set_render_state: the depth test on w,
		   less or equal, not written, the depth offset on at -200.0 with
		   the slope 0.0). A floor at w 6000, written; then with the offset
		   on, a mark 150 steps of the depth word behind the floor is drawn
		   (tested 200 steps nearer, so 50 before the floor) and one 250
		   steps behind it is not; with the offset off again the first is
		   not drawn either */
		{
			float const offset = -200.0f, slope = 0.0f;
			DWORD offset_word, slope_word;
			memcpy(&offset_word, &offset, sizeof(offset_word));
			memcpy(&slope_word, &slope, sizeof(slope_word));
			D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
			D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
			quad(340, 20, 620, 120, 6000, 6000, 0xff303030);
			expect_rectangle(340, 20, 620, 120, 0xffffffffu, 0xff303030);
			D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
			D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 1);
			D3DDevice_SetRenderState(D3DRS_POLYGONOFFSETZOFFSET, offset_word);
			D3DDevice_SetRenderState(D3DRS_POLYGONOFFSETZSLOPESCALE, slope_word);
			quad(350, 30, 430, 110, 6150, 6150, 0xffd0a020);
			expect_rectangle(350, 30, 430, 110, 0xffffffffu, 0xffd0a020);
			quad(440, 30, 520, 110, 6250, 6250, 0xffffffff);
			D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 0);
			quad(530, 30, 610, 110, 6150, 6150, 0xffffffff);
			TEST_CHECK("pixel", "the depth offset with the depth test on w (decal_layer_set_render_state: -200.0, the slope 0.0): what "
				"lies 150 steps behind a surface is drawn on it, what lies 250 behind is not, and neither once the offset "
				"is off", backend_holds_expected());
			if (!backend_holds_expected())
				show_difference("depth offset on w");
			/* the offset is 200 of the depth word's own steps, to the
			   step, on both depth formats and near as far: behind floors
			   at five w a mark 200 steps behind is drawn (at an equal
			   word), one 201 behind is not. (From w 2^22 on a float over
			   its reciprocal is no longer sure to a step) */
			{
				static float const floors[5] = { 300, 6000, 70000, 1000003, 4000000 };
				for (int i = 0; i < 5; i++)
				{
					float const w = floors[i];
					int const x = 340 + 56 * i;
					D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_ALWAYS);
					D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
					quad(x, 20, x + 56, 120, w, w, 0xff505050);
					expect_rectangle(x, 20, x + 56, 120, 0xffffffffu, 0xff505050);
					D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
					D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
					D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 1);
					quad(x + 4, 24, x + 52, 64, w + 200, w + 200, 0xffd0a020);
					expect_rectangle(x + 4, 24, x + 52, 64, 0xffffffffu, 0xffd0a020);
					quad(x + 4, 70, x + 52, 110, w + 201, w + 201, 0xffffffff);
					D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 0);
				}
			}
			TEST_CHECK("pixel", "the depth offset of -200.0 on w is 200 steps of the depth word, to the step, over floors at "
				"five w: a mark 200 steps behind is drawn, one 201 behind is not", backend_holds_expected());
			if (!backend_holds_expected())
				show_difference("200 steps");
			/* a mark in its surface's own plane, from other corners than
			   the surface's: a floor from w 4000 at its left edge to 12000
			   at its right, and over its middle a mark whose corners' w are
			   the floor's at their columns (one over w runs evenly across
			   the screen). The two depths are a last bit apart at some
			   pixels either way; with the offset on every pixel of the mark
			   is drawn */
			struct floor
			{
				static float w(float x)
				{
					float const along = (x - 340.0f) / 280.0f;
					return 1.0f / (1.0f / 4000.0f + along * (1.0f / 12000.0f - 1.0f / 4000.0f));
				}
			};
			D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
			quad(340, 140, 620, 250, 4000, 12000, 0xff404040);
			expect_rectangle(340, 140, 620, 250, 0xffffffffu, 0xff404040);
			D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 0);
			D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 1);
			quad(377, 150, 583, 240, floor::w(377.0f), floor::w(583.0f), 0xff20a0d0);
			expect_rectangle(377, 150, 583, 240, 0xffffffffu, 0xff20a0d0);
			D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 0);
			TEST_CHECK("pixel", "a mark in its surface's own plane, from other corners, is drawn at every pixel with the "
				"depth offset on w", backend_holds_expected());
			if (!backend_holds_expected())
				show_difference("mark in the plane");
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
	   texture outputs (9 to 12).
	   Where its draws lie in the window, for whoever adds one (a draw that
	   blends with what is there must have a place of its own): rows 20 to
	   60 the texture through 1/w; rows 70 to 140, columns 40 to 320, the
	   colour slants (read back, not expected rectangles); rows 70 to 140,
	   columns 330 to 570, the levels of cube maps and dot-product reads;
	   rows 150 to 240 the stencil tests; rows 250 to 320 the cube map and
	   dot-product reads (columns 40 to 160), a swizzled target read as a
	   texture twice (columns 170 to 313, round 348) and the triangles far
	   outside the window (columns 330 to 620); rows 330 to 380 the mip levels;
	   rows 390 to 440 fog; rows 450 to 470 the border colours ---- */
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
			/* the stencil test in render_state_set_stencil_mode's modes, flat quads in the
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
			TEST_CHECK("pixel", "the stencil test, render_state_set_stencil_mode's modes 2, 1 and 4: a draw that replaces the stencil with "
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
			/* a cube map as the game makes one (texture_build_cubemap: the cube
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

			/* the dot-product modes. light_transfer_set_section_offsets's program: a flat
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
			TEST_CHECK("pixel", "light_transfer_set_section_offsets's texture modes (0x2621, mappings 0x11): stage 2's texture is read at the "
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
			   last). texture_stage_set_sampler_flags's filters: 1, 1, 1 (the nearest level)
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
			TEST_CHECK("pixel", "the mip levels with texture_stage_set_sampler_flags's point filters: half a texel a pixel reads level 0, "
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
			/* no mip filter (render_filter_depth_of_field's 0): level 0 however small; the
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
			   one after the other with nothing between (bitmap_locate_pixel) */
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
					"are read one after the other in the pixel data, as bitmap_locate_pixel finds them", same);
				D3DDevice_SetTexture(0, NULL);
			}
			/* border colours of the stage's own. The game passes a
			   material's border colour (render_filters_and_visibility.cpp) and sets
			   0x46000000 itself (radar_blip_rendering.cpp); the first level's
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
				TEST_CHECK("pixel", "a border colour of the stage's own (opaque, transparent white, radar_blip_rendering.cpp's "
					"0x46000000): outside the texture the border colour, inside the texel, and under the linear filter "
					"the two weighed", same);
				D3DDevice_SetTextureStageState(0, D3DTSS_BORDERCOLOR, 0);
				sampler_states(0, 1, 1);
				D3DDevice_SetTexture(0, NULL);
				D3DResource_Release(flat);
			}
		}
		{
			/* the level of detail of the reads whose place is worked out at
			   the pixel (since round 341): a cube map at a direction (mode
			   3), a flat texture at two dot products (mode 9), a cube map at
			   three (mode 11) and at the eye's reflection (mode 12). The
			   game's map programs read cube maps with mip levels so. A cube
			   map of 64 x 64 and seven levels, each level of each face in
			   one colour; the place on a face is a part of the direction
			   over its largest, from -1 to 1 across 64 texels, so a change
			   of r / 32 a pixel is r texels a pixel */
			D3DCubeTexture *faces = (D3DCubeTexture *)D3DDevice_CreateTexture2(64, 64, 1, 7, 0, (D3DFORMAT)0x06,
				D3DRTYPE_CUBETEXTURE);
			TEST_CHECK("pixel", "a cube map with mip levels (64 x 64, seven levels, six faces) is made and every level of "
				"every face locks", faces != NULL);
			for (DWORD face = 0; faces && face < 6; face++)
				for (UINT level = 0; level < 7; level++)
				{
					D3DLOCKED_RECT locked;
					DWORD size = 64u >> level;
					D3DCubeTexture_LockRect(faces, face, level, &locked, NULL, 0);
					for (DWORD i = 0; i < size * size; i++)
						((DWORD *)locked.pBits)[i] = level_texel(face, level);
					D3DCubeTexture_UnlockRect(faces, face, level);
				}
			D3DCubeTexture *small = (D3DCubeTexture *)D3DDevice_CreateTexture2(4, 4, 1, 1, 0, (D3DFORMAT)0x06,
				D3DRTYPE_CUBETEXTURE);
			for (DWORD face = 0; small && face < 6; face++)
			{
				D3DLOCKED_RECT locked;
				D3DCubeTexture_LockRect(small, face, 0, &locked, NULL, 0);
				for (DWORD y = 0; y < 4; y++)
					for (DWORD x = 0; x < 4; x++)
						((DWORD *)locked.pBits)[swizzled(x, y, 4, 4)] = cube_texel(face, x, y);
				D3DCubeTexture_UnlockRect(small, face, 0);
			}
			D3DDevice_SetTexture(0, (D3DBaseTexture *)faces);
			sampler_states(0, 1);
			plain_program(3, 8);
			{
				/* the direction 1, a, 0.3 (the +x face) with a from one edge
				   of the quad to the other at one w: half a texel a pixel
				   reads level 0, 2 texels level 1, 4 level 2, 16 level 4 */
				static float const rates[4] = { 0.5f, 2.0f, 4.0f, 16.0f };
				static long const widths[4] = { 32, 16, 16, 4 }, lefts[4] = { 330, 370, 394, 418 };
				static DWORD const found[4] = { 0, 1, 2, 4 };
				for (int i = 0; i < 4; i++)
				{
					float half = rates[i] * (float)widths[i] / 64.0f;
					float left[4][4] = { { 1.0f, -half, 0.3f, 1.0f } }, right[4][4] = { { 1.0f, half, 0.3f, 1.0f } };
					edge_quad((float)lefts[i], 70, (float)(lefts[i] + widths[i]), 80, 1000, 1000, left, right);
					expect_rectangle(lefts[i], 70, lefts[i] + widths[i], 80, 0xffffffffu, level_texel(0, found[i]));
				}
			}
			bool same = backend_holds_expected();
			if (!same)
				show_difference("cube map levels");
			TEST_CHECK("pixel", "a cube map's mip levels under mode 3: the direction's change across a pixel gives the "
				"texels a pixel on the face; half a texel reads level 0, 2 level 1, 4 level 2, 16 level 4", same);
			{
				/* the direction's largest part changing too: from 1, -0.7,
				   0.3 to 4, 2.8, 1.2 across 20 pixels. The place on the face
				   is the quotient, (2.1 t - 0.7) / (1 + 3 t) at a fraction t
				   across, and changes by 4.2 / (1 + 3 t)^2 a quad, which is
				   6.72 / (1 + 3 t)^2 texels a pixel: level 3 in the first two
				   pixels, 2 in the next three, 1 in the next five, then 0 */
				static struct level_run const runs[4] = { { 2, level_texel(0, 3) }, { 3, level_texel(0, 2) },
					{ 5, level_texel(0, 1) }, { 10, level_texel(0, 0) } };
				float left[4][4] = { { 1.0f, -0.7f, 0.3f, 1.0f } }, right[4][4] = { { 4.0f, 2.8f, 1.2f, 1.0f } };
				edge_quad(430, 70, 450, 80, 1000, 1000, left, right);
				expect_runs(430, 70, 80, runs, 4);
				/* and through 1/w: 1, -0.6, 0.3 at w 1000 to 1, 0.6, 0.3 at
				   w 6000 across 48 pixels: a fraction t across is
				   t / (6 - 5 t) along, so the place changes by
				   38.4 * 6 / (6 - 5 t)^2 / 48 texels a pixel: level 0 for 40
				   pixels, level 1 for five, level 2 for three */
				static struct level_run const deep[3] = { { 40, level_texel(0, 0) }, { 5, level_texel(0, 1) },
					{ 3, level_texel(0, 2) } };
				float near_edge[4][4] = { { 1.0f, -0.6f, 0.3f, 1.0f } }, far_edge[4][4] = { { 1.0f, 0.6f, 0.3f, 1.0f } };
				edge_quad(460, 70, 508, 80, 1000, 6000, near_edge, far_edge);
				expect_runs(460, 70, 80, deep, 3);
			}
			same = backend_holds_expected();
			if (!same)
				show_difference("cube map levels at each pixel");
			TEST_CHECK("pixel", "a cube map's level is worked out at each pixel: where the direction's largest part "
				"changes across the quad, and where the quad goes into the depth, the levels change along it where the "
				"texels a pixel pass each bound", same);
			{
				/* the linear mip filter: two to the power 1.5 texels a pixel
				   weighs levels 1 and 2 by a half each */
				float half = 2.82842712f * 16.0f / 64.0f;
				float left[4][4] = { { 1.0f, -half, 0.3f, 1.0f } }, right[4][4] = { { 1.0f, half, 0.3f, 1.0f } };
				sampler_states(0, 2);
				edge_quad(520, 70, 536, 80, 1000, 1000, left, right);
				expect_rectangle(520, 70, 536, 80, 0xffffffffu, 0xff149050);
				/* the two filters on a face. The 4 x 4 cube map with the
				   magnifying filter 1 (point) and the minifying one 2
				   (linear): the direction 1, a, 0.25 with a from -1 to 1
				   across two pixels is 2 texels a pixel, read at the middle
				   of column 1 and between rows 2 and 3, then rows 0 and 1:
				   the two rows weighed by a half each. One direction over a
				   whole quad is magnified: the one texel */
				D3DDevice_SetTexture(0, (D3DBaseTexture *)small);
				sampler_states(0, 1);
				D3DDevice_SetTextureStageState(0, D3DTSS_MINFILTER, 2);
				float top[4][4] = { { 1.0f, -1.0f, 0.25f, 1.0f } }, bottom[4][4] = { { 1.0f, 1.0f, 0.25f, 1.0f } };
				edge_quad(546, 70, 548, 80, 1000, 1000, top, bottom);
				expect_rectangle(546, 70, 547, 80, 0xffffffffu, 0xff1446a0);
				expect_rectangle(547, 70, 548, 80, 0xffffffffu, 0xff144628);
				float const still[4][4] = { { 1.0f, 0.6f, 0.3f, 1.0f }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } };
				coordinate_quad(556, 70, 566, 80, still);
				expect_rectangle(556, 70, 566, 80, 0xffffffffu, cube_texel(0, 1, 0));
				sampler_states(0, 1);
			}
			same = backend_holds_expected();
			if (!same)
				show_difference("cube map filters");
			TEST_CHECK("pixel", "on a cube map the linear mip filter weighs two levels, and a face is read through the "
				"minifying filter where it is drawn small and through the magnifying filter where not", same);
			{
				/* a cube map on a stage whose mode reads a flat texture (the
				   game draws so, and its program takes the stage's texel):
				   the first face is read as a flat texture, with its levels */
				float const places[2][4][4] = { { { 0.375f, 0.625f, 0, 1 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } },
					{ { 0.875f, 0.125f, 0, 1 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } } };
				plain_program(1, 8);
				D3DDevice_SetTexture(0, (D3DBaseTexture *)small);
				coordinate_quad(330, 130, 340, 140, places[0]);
				expect_rectangle(330, 130, 340, 140, 0xffffffffu, cube_texel(0, 1, 2));
				coordinate_quad(344, 130, 354, 140, places[1]);
				expect_rectangle(344, 130, 354, 140, 0xffffffffu, cube_texel(0, 3, 0));
				D3DDevice_SetTexture(0, (D3DBaseTexture *)faces);
				slanted_quad(360, 130, 392, 140, 1000, 1000, 0xffffffff, 0xffffffff, 0.0f, 0.25f);
				expect_rectangle(360, 130, 392, 140, 0xffffffffu, level_texel(0, 0));
				slanted_quad(400, 130, 432, 140, 1000, 1000, 0xffffffff, 0xffffffff, 0.0f, 1.0f);
				expect_rectangle(400, 130, 432, 140, 0xffffffffu, level_texel(0, 1));
				slanted_quad(440, 130, 472, 140, 1000, 1000, 0xffffffff, 0xffffffff, 0.0f, 2.0f);
				expect_rectangle(440, 130, 472, 140, 0xffffffffu, level_texel(0, 2));
			}
			same = backend_holds_expected();
			if (!same)
				show_difference("cube map on a flat stage");
			TEST_CHECK("pixel", "a cube map on a stage whose mode reads a flat texture is read as its first face: the "
				"texel at the two coordinates, and the face's levels where it is drawn small", same);
			{
				/* round 343: a flat texture on a stage whose mode reads a
				   cube map is every face of it. A 4 x 4 flat texture (the
				   cube map test's texels, face 0's) and two directions with
				   the point filter, one direction over each quad: 1, 0.25,
				   -0.25 is the +x face at 0.625, 0.375 (texel 2, 1), and
				   0.5, 0.25, -1 the -z face at 0.25, 0.375 (texel 1, 1) */
				D3DTexture *flat = D3DDevice_CreateTexture2(4, 4, 1, 1, 0, (D3DFORMAT)0x06, D3DRTYPE_TEXTURE);
				D3DLOCKED_RECT locked;
				D3DTexture_LockRect(flat, 0, &locked, NULL, 0);
				for (DWORD y = 0; y < 4; y++)
					for (DWORD x = 0; x < 4; x++)
						((DWORD *)locked.pBits)[swizzled(x, y, 4, 4)] = cube_texel(0, x, y);
				D3DTexture_UnlockRect(flat, 0);
				plain_program(3, 8);
				D3DDevice_SetTexture(0, (D3DBaseTexture *)flat);
				sampler_states(0, 1);
				float const plus_x[4][4] = { { 1.0f, 0.25f, -0.25f, 1.0f } }, minus_z[4][4] = { { 0.5f, 0.25f, -1.0f, 1.0f } };
				unsigned long kinds[7], kinds_after[7];
				port_pixel_kind_counts(kinds);
				coordinate_quad(20, 110, 28, 118, plus_x);
				expect_rectangle(20, 110, 28, 118, 0xffffffffu, cube_texel(0, 2, 1));
				coordinate_quad(30, 110, 38, 118, minus_z);
				expect_rectangle(30, 110, 38, 118, 0xffffffffu, cube_texel(0, 1, 1));
				same = backend_holds_expected();
				if (!same)
					show_difference("flat texture on a cube stage");
				port_pixel_kind_counts(kinds_after);
				TEST_CHECK("pixel", "a flat texture on a stage whose mode reads a cube map is read as every face of it: "
					"the +x face's and the -z face's places read its texels (each draw counted)",
					same && kinds_after[0] == kinds[0] + 2);
				D3DDevice_SetTexture(0, NULL);
				D3DResource_Release(flat);
			}
			{
				/* round 343: volumes, mode 2 (the stage's three coordinates
				   over q). A 4 x 4 x 4 volume as placeholder_textures_create makes its
				   own (texture_build_volume's creation, one level), swizzled,
				   the test's texels in the public order; an 8 x 8 x 8 one
				   with four levels, each level in one colour */
				D3DVolumeTexture *volume = (D3DVolumeTexture *)D3DDevice_CreateTexture2(4, 4, 4, 1, 0, (D3DFORMAT)0x06,
					D3DRTYPE_VOLUMETEXTURE);
				D3DVolumeTexture *levels = (D3DVolumeTexture *)D3DDevice_CreateTexture2(8, 8, 8, 4, 0, (D3DFORMAT)0x06,
					D3DRTYPE_VOLUMETEXTURE);
				D3DLOCKED_BOX box;
				TEST_CHECK("pixel", "volumes of 4 x 4 x 4 (one level) and 8 x 8 x 8 (four levels) are made",
					volume != NULL && levels != NULL);
				D3DVolumeTexture_LockBox(volume, 0, &box, NULL, 0);
				for (DWORD z = 0; z < 4; z++)
					for (DWORD y = 0; y < 4; y++)
						for (DWORD x = 0; x < 4; x++)
							((DWORD *)box.pBits)[swizzled3(x, y, z, 4, 4, 4)] = volume_texel(x, y, z);
				D3DVolumeTexture_UnlockBox(volume, 0);
				for (UINT level = 0; level < 4; level++)
				{
					DWORD size = 8u >> level;
					D3DVolumeTexture_LockBox(levels, level, &box, NULL, 0);
					for (DWORD i = 0; i < size * size * size; i++)
						((DWORD *)box.pBits)[i] = level_texel(0, level);
					D3DVolumeTexture_UnlockBox(levels, level);
				}
				plain_program(2, 8);
				D3DDevice_SetTexture(0, (D3DBaseTexture *)volume);
				sampler_states(0, 1);
				D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSW, 3);
				unsigned long kinds[7], kinds_after[7];
				port_pixel_kind_counts(kinds);
				/* the point filter at texel centres, over q = 2 too */
				static DWORD const at[5][3] = { { 0, 0, 0 }, { 3, 1, 2 }, { 1, 2, 3 }, { 2, 3, 1 }, { 3, 3, 3 } };
				for (int i = 0; i < 5; i++)
				{
					float q = i == 4 ? 2.0f : 1.0f;
					float const place[4][4] = { { ((float)at[i][0] + 0.5f) / 4.0f * q, ((float)at[i][1] + 0.5f) / 4.0f * q,
						((float)at[i][2] + 0.5f) / 4.0f * q, q } };
					coordinate_quad(40.0f + 10.0f * (float)i, 110, 48.0f + 10.0f * (float)i, 118, place);
					expect_rectangle(40 + 10 * i, 110, 48 + 10 * i, 118, 0xffffffffu,
						volume_texel(at[i][0], at[i][1], at[i][2]));
				}
				same = backend_holds_expected();
				if (!same)
					show_difference("volume texels");
				port_pixel_kind_counts(kinds_after);
				TEST_CHECK("pixel", "a volume under mode 2 through the point filter: the texel at the three coordinates "
					"over q, in the swizzled volume's order (read in memory unless the backend draws alone)",
					same && (drawing && !checking ? kinds_after[3] == kinds[3] : kinds_after[3] >= kinds[3] + 5 * 64));
				/* the linear filter between two slices: at texel centres
				   across and down and half-way between slices 1 and 2 the
				   eight texels weighed give the two slices' mean; and the
				   third address mode: 1.5 clamped is slice 3, wrapped (1)
				   1.375 is slice 1, mirrored (2) 1.125 is slice 3, on the
				   border (4) the stage's border colour */
				sampler_states(0, 2);
				float const middle[4][4] = { { 0.375f, 0.625f, 0.5f, 1.0f } };
				coordinate_quad(90, 110, 98, 118, middle);
				expect_rectangle(90, 110, 98, 118, 0xffffffffu, 0xff000000u | (70u << 16) | (130u << 8) | 100u);
				sampler_states(0, 1);
				static DWORD const modes[4] = { 3, 1, 2, 4 };
				static float const ws[4] = { 1.5f, 1.375f, 1.125f, 1.5f };
				static DWORD const slices[4] = { 3, 1, 3, 0 };
				D3DDevice_SetTextureStageState(0, D3DTSS_BORDERCOLOR, 0xff336699u);
				for (int i = 0; i < 4; i++)
				{
					D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSW, modes[i]);
					float const place[4][4] = { { 0.125f, 0.875f, ws[i], 1.0f } };
					coordinate_quad(100.0f + 10.0f * (float)i, 110, 108.0f + 10.0f * (float)i, 118, place);
					expect_rectangle(100 + 10 * i, 110, 108 + 10 * i, 118, 0xffffffffu,
						modes[i] == 4 ? 0xff336699u : volume_texel(0, 3, slices[i]));
				}
				D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSW, 3);
				D3DDevice_SetTextureStageState(0, D3DTSS_BORDERCOLOR, 0);
				same = backend_holds_expected();
				if (!same)
					show_difference("volume filter and address modes");
				TEST_CHECK("pixel", "a volume through the linear filter weighs two slices, and the third address mode "
					"clamps, wraps, mirrors and gives the border colour", same);
				/* a volume on a stage whose mode reads a flat texture: its
				   first slice; a flat texture on a stage whose mode reads a
				   volume: one slice (clamped, any third coordinate) */
				port_pixel_kind_counts(kinds);
				plain_program(1, 8);
				float const first[4][4] = { { 0.625f, 0.375f, 0.9f, 1.0f } };
				coordinate_quad(140, 110, 148, 118, first);
				expect_rectangle(140, 110, 148, 118, 0xffffffffu, volume_texel(2, 1, 0));
				D3DTexture *flat = D3DDevice_CreateTexture2(4, 4, 1, 1, 0, (D3DFORMAT)0x06, D3DRTYPE_TEXTURE);
				D3DLOCKED_RECT locked;
				D3DTexture_LockRect(flat, 0, &locked, NULL, 0);
				for (DWORD y = 0; y < 4; y++)
					for (DWORD x = 0; x < 4; x++)
						((DWORD *)locked.pBits)[swizzled(x, y, 4, 4)] = cube_texel(1, x, y);
				D3DTexture_UnlockRect(flat, 0);
				plain_program(2, 8);
				D3DDevice_SetTexture(0, (D3DBaseTexture *)flat);
				coordinate_quad(150, 110, 158, 118, first);
				expect_rectangle(150, 110, 158, 118, 0xffffffffu, cube_texel(1, 2, 1));
				same = backend_holds_expected();
				if (!same)
					show_difference("volume and flat stages");
				TEST_CHECK("pixel", "a volume on a stage whose mode reads a flat texture is read as its first slice, and a "
					"flat texture on a stage whose mode reads a volume as one slice (each draw counted)",
					same && (port_pixel_kind_counts(kinds_after), kinds_after[1] == kinds[1] + 1) &&
					kinds_after[2] == kinds[2] + 1);
				/* round 344: a volume on a stage whose mode reads a cube
				   map is its first slice on every face: the flat texture
				   test's two directions (the +x face at 0.625, 0.375, texel
				   2, 1; the -z face at 0.25, 0.375, texel 1, 1) read slice
				   0's texels of the swizzled 4 x 4 x 4 volume */
				port_pixel_kind_counts(kinds);
				plain_program(3, 8);
				D3DDevice_SetTexture(0, (D3DBaseTexture *)volume);
				{
					float const plus_x[4][4] = { { 1.0f, 0.25f, -0.25f, 1.0f } },
						minus_z[4][4] = { { 0.5f, 0.25f, -1.0f, 1.0f } };
					coordinate_quad(240, 110, 248, 118, plus_x);
					expect_rectangle(240, 110, 248, 118, 0xffffffffu, volume_texel(2, 1, 0));
					coordinate_quad(250, 110, 258, 118, minus_z);
					expect_rectangle(250, 110, 258, 118, 0xffffffffu, volume_texel(1, 1, 0));
				}
				same = backend_holds_expected();
				if (!same)
					show_difference("volume on a cube stage");
				port_pixel_kind_counts(kinds_after);
				TEST_CHECK("pixel", "a volume on a stage whose mode reads a cube map is read as its first slice on every "
					"face: the +x face's and the -z face's places read slice 0's texels (each draw counted)",
					same && kinds_after[4] == kinds[4] + 2 && kinds_after[0] == kinds[0]);
				plain_program(2, 8);
				/* a volume's levels: the first two coordinates changing r
				   texels a pixel read level log2 r (the point mip filter),
				   each level its own depth deep */
				D3DDevice_SetTexture(0, (D3DBaseTexture *)levels);
				sampler_states(0, 1);
				static float const rates[3] = { 0.5f, 2.0f, 4.0f };
				static DWORD const found[3] = { 0, 1, 2 };
				for (int i = 0; i < 3; i++)
				{
					float span = rates[i] * 16.0f / 8.0f;
					float const left[4][4] = { { 0.0f, 0.5f, 0.3f, 1.0f } }, right[4][4] = { { span, 0.5f, 0.3f, 1.0f } };
					edge_quad(170.0f + 20.0f * (float)i, 110, 186.0f + 20.0f * (float)i, 118, 1000, 1000, left, right);
					expect_rectangle(170 + 20 * i, 110, 186 + 20 * i, 118, 0xffffffffu, level_texel(0, found[i]));
				}
				same = backend_holds_expected();
				if (!same)
					show_difference("volume levels");
				TEST_CHECK("pixel", "a volume's mip levels: half a texel a pixel reads level 0, 2 level 1, 4 level 2",
					same);
				D3DDevice_SetTexture(0, NULL);
				D3DResource_Release(flat);
				D3DResource_Release(volume);
				D3DResource_Release(levels);
				plain_program(3, 8);
			}
			{
				/* round 344: a shadow map, as the level's light passes make
				   and read one. Over the memory of a 64 x 32 linear texture,
				   the headers render_target_create builds over entry 9 (format
				   0x12e29: texture_pack_format's alternate kind, 0x2e, linear,
				   with the packed size word) and the colour target
				   surface_select_with_viewport puts over the same memory (g_render_shadow_map_color_surface:
				   format 0x11229, entry 9's size word). Render mode 10: the
				   depth cleared to 1.0, colour writes off, a quad drawn at w
				   4000 over the map's left half (the depth test on w, less
				   or equal, written). Render mode 11: the map on stage 0
				   under D3DRS_SHADOWFUNC 0x204 (shadow_compare_states_begin) and mode 2
				   (the game's light programs: PSTextureModes 0x22), read at
				   the coordinates in texels and the third coordinate (over
				   q) in depth units; the last read under mode 1 */
				D3DTexture *memory = D3DDevice_CreateTexture2(64, 32, 1, 1, 0, (D3DFORMAT)0x12, D3DRTYPE_TEXTURE);
				static D3DSurface depth_surface, colour_surface;
				static D3DTexture map;
				DWORD const size_word = (3u << 24) | (31u << 12) | 63u;
				memset(&depth_surface, 0, sizeof(depth_surface));
				memset(&colour_surface, 0, sizeof(colour_surface));
				memset(&map, 0, sizeof(map));
				depth_surface.Common = 0x50001;
				depth_surface.Data = memory ? memory->Data : 0;
				depth_surface.Format = 0x12e29;
				depth_surface.Size = size_word;
				colour_surface.Common = 0x50001;
				colour_surface.Data = depth_surface.Data;
				colour_surface.Format = 0x11229;
				colour_surface.Size = size_word;
				map.Common = 0x40001;
				map.Data = depth_surface.Data;
				map.Format = 0x12e29;
				map.Size = size_word;
				unsigned long kinds[7], kinds_after[7];
				port_pixel_kind_counts(kinds);
				D3DDevice_SetRenderTarget(&colour_surface, &depth_surface);
				set_viewport(0, 0, 64, 32);
				D3DDevice_Clear(0, NULL, 1 | 2, 0, 1.0f, 0);
				D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0);
				D3DDevice_SetRenderState(D3DRS_ZENABLE, 2);
				D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
				D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
				D3DDevice_SetTexture(0, NULL);
				plain_program(0, 4);
				quad(0, 0, 32, 32, 4000, 4000, 0xffffffff);
				D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
				D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
				D3DDevice_SetRenderTarget(g_back, g_depth);
				set_viewport(0, 0, g_width, g_height);
				/* the depth words in the memory: 4000 where the quad was
				   drawn, the clear's 0xffffff elsewhere, the stencil 0 */
				bool words = false;
				if (memory)
				{
					D3DLOCKED_RECT locked;
					D3DTexture_LockRect(memory, 0, &locked, NULL, 0);
					DWORD const *row10 = (DWORD const *)((BYTE const *)locked.pBits + 10 * locked.Pitch);
					DWORD const *row20 = (DWORD const *)((BYTE const *)locked.pBits + 20 * locked.Pitch);
					words = row10[10] == (4000u << 8) && row10[31] == (4000u << 8) && row10[32] == 0xffffff00u &&
						row20[50] == 0xffffff00u;
					D3DTexture_UnlockRect(memory, 0);
				}
				TEST_CHECK("pixel", "a shadow map: the depth surface of the game's own format (0x2e) is drawn into with "
					"colour writes off, through a colour target over the same memory: its words hold the quad's depth "
					"and the clear's", memory != NULL && words);
				{
					/* the game's own entry 9 lies in its physical memory,
					   below the device's window, as its colour targets do (a
					   scratch print in the game: 128 x 128 at 0x02b1b000 in
					   the menus); only the headers are read here */
					static D3DSurface game_depth, game_colour;
					memset(&game_depth, 0, sizeof(game_depth));
					game_depth.Common = 0x50001;
					game_depth.Data = 0x02b1b000;
					game_depth.Format = 0x12e29;
					game_depth.Size = 0x0707f07f;
					game_colour = game_depth;
					game_colour.Format = 0x11229;
					TEST_CHECK("pixel", "a shadow map's depth surface in the game's own physical memory (entry 9's "
						"place in the game, below the device's window) is taken as a depth target, as a colour target "
						"there is", port_surface_taken(&game_depth) == 1 && port_surface_taken(&game_colour) == 2);
				}
				plain_program(2, 8);
				sampler_states(0, 1);
				D3DDevice_SetTexture(0, (D3DBaseTexture *)&map);
				D3DDevice_SetRenderState(D3DRS_SHADOWFUNC, 0x204);
				static float const reads[8][4] = {
					{ 10.5f, 10.5f, 3000.0f, 1.0f },        /* in front of the quad's 4000: lit */
					{ 10.5f, 10.5f, 5000.0f, 1.0f },        /* behind it: 0 */
					{ 50.5f, 20.5f, 16777000.0f, 1.0f },    /* nothing drawn there, before the clear's depth: lit */
					{ 50.5f, 20.5f, 16777215.0f, 1.0f },    /* at the clear's depth: not greater, 0 */
					{ 21.0f, 21.0f, 6000.0f, 2.0f },        /* over q = 2: 10.5, 10.5 at 3000, lit */
					{ 31.75f, 10.5f, 5000.0f, 1.0f },       /* linear: a quarter of texel 32 (lit), 0.25 */
					{ 10.5f, 10.5f, 3000.0f, 1.0f },        /* the function never (0x200): 0 */
					{ 10.5f, 10.5f, 3000.0f, 1.0f } };      /* greater again, under mode 1: lit */
				static DWORD const colours[8] = { 0xffffffffu, 0, 0xffffffffu, 0, 0xffffffffu, 0x40404040u, 0,
					0xffffffffu };
				for (int i = 0; i < 8; i++)
				{
					if (i == 7)
					{
						D3DDevice_SetRenderState(D3DRS_SHADOWFUNC, 0x204);
						plain_program(1, 8);
					}
					if (i == 5)
						sampler_states(0, 2);
					if (i == 6)
					{
						sampler_states(0, 1);
						D3DDevice_SetRenderState(D3DRS_SHADOWFUNC, 0x200);
					}
					float const place[4][4] = { { reads[i][0], reads[i][1], reads[i][2], reads[i][3] } };
					coordinate_quad(262.0f + 8.0f * (float)i, 110, 268.0f + 8.0f * (float)i, 118, place);
					expect_rectangle(262 + 8 * i, 110, 268 + 8 * i, 118, 0xffffffffu, colours[i]);
				}
				D3DDevice_SetRenderState(D3DRS_SHADOWFUNC, 0x200);
				same = backend_holds_expected();
				if (!same)
					show_difference("shadow map");
				port_pixel_kind_counts(kinds_after);
				/* each draw counted; each pixel the software path reads
				   counted (none with the backend alone: its shaders
				   compare, round 344) */
				TEST_CHECK("pixel", "a shadow map read under D3DRS_SHADOWFUNC: the texel's depth greater than the third "
					"coordinate over q gives 1, else 0, compared at each texel before the linear filter weighs them, and "
					"the function never gives 0, under mode 2 as the game reads it and under mode 1 (each draw counted, "
					"and each pixel the software path reads)",
					same && kinds_after[5] == kinds[5] + 8 &&
						(drawing && !checking ? kinds_after[6] == kinds[6] : kinds_after[6] >= kinds[6] + 8 * 36));
				{
					/* round 353: the map drawn again (the quad at w 6000 now)
					   and read with no lock between, as the game's light
					   passes do: in front of 6000 lit, behind it 0, and two
					   draws reading it. With the backend on, its raw depths
					   are made from the depth image on the host device once
					   (the second draw reads what the first made: the map is
					   unchanged), and no image comes to the memory for the
					   reads */
					unsigned long raw_before[4], raw_after[4], targets_before[8], targets_after[8];
					port_vulkan_shadow_raw_counts(raw_before);
					port_backend_counts(targets_before);
					D3DDevice_SetTexture(0, NULL);
					D3DDevice_SetRenderTarget(&colour_surface, &depth_surface);
					set_viewport(0, 0, 64, 32);
					D3DDevice_Clear(0, NULL, 1 | 2, 0, 1.0f, 0);
					D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0);
					D3DDevice_SetRenderState(D3DRS_ZENABLE, 2);
					D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
					D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
					plain_program(0, 4);
					quad(0, 0, 32, 32, 6000, 6000, 0xffffffff);
					D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
					D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
					D3DDevice_SetRenderTarget(g_back, g_depth);
					set_viewport(0, 0, g_width, g_height);
					plain_program(2, 8);
					sampler_states(0, 1);
					D3DDevice_SetTexture(0, (D3DBaseTexture *)&map);
					D3DDevice_SetRenderState(D3DRS_SHADOWFUNC, 0x204);
					static float const again[2][4] = {
						{ 10.5f, 10.5f, 5000.0f, 1.0f },     /* in front of the quad's 6000 now: lit */
						{ 10.5f, 10.5f, 7000.0f, 1.0f } };   /* behind it: 0 */
					static DWORD const again_colours[2] = { 0xffffffffu, 0 };
					for (int i = 0; i < 2; i++)
					{
						float const place[4][4] = { { again[i][0], again[i][1], again[i][2], again[i][3] } };
						coordinate_quad(326.0f + 8.0f * (float)i, 110, 332.0f + 8.0f * (float)i, 118, place);
						expect_rectangle(326 + 8 * i, 110, 332 + 8 * i, 118, 0xffffffffu, again_colours[i]);
					}
					D3DDevice_SetRenderState(D3DRS_SHADOWFUNC, 0x200);
					port_vulkan_shadow_raw_counts(raw_after);
					port_backend_counts(targets_after);
					bool again_same = backend_holds_expected();
					if (!again_same)
						show_difference("shadow map drawn again");
					TEST_CHECK("pixel", computing ? "a shadow map drawn again and read with no lock between: in front of its "
						"new depth lit, behind it 0; its raw depths made on the host device once for the two draws, with "
						"no image copied to the memory for the reads" : "a shadow map drawn again and read with no lock "
						"between: in front of its new depth lit, behind it 0",
						again_same && (computing ? raw_after[0] == raw_before[0] + 1 && raw_after[2] == raw_before[2] + 1 &&
							raw_after[1] == raw_before[1] && targets_after[4] == targets_before[4] :
							raw_after[0] == raw_before[0]));
					printf("note the shadow map read again: raw depths made on the host device %lu, read again unchanged "
						"%lu, left to the memory %lu, images copied to the memory %lu\n", raw_after[0] - raw_before[0],
						raw_after[2] - raw_before[2], raw_after[1] - raw_before[1], targets_after[4] - targets_before[4]);
				}
				D3DDevice_SetTexture(0, NULL);
				if (memory)
					D3DResource_Release(memory);
				plain_program(3, 8);
			}
			{
				/* round 345: the light passes' depth state, as render mode
				   10 draws the casters into the shadow map: the depth test
				   on z (D3DRS_ZENABLE 1), less or equal, written, colour
				   writes off, through a colour target over the depth
				   surface's memory (64 x 32 here, entry 9's headers as
				   above). shadow_map_states_begin sets D3DRS_DEPTHCLIPCONTROL to 1
				   (0x10 when g_render_view_storage.flags's bit 4 is set) and the depth offset:
				   D3DRS_SOLIDOFFSETENABLE 1, the offset 550.0 and the slope
				   2.0 */
				D3DTexture *memory = D3DDevice_CreateTexture2(64, 32, 1, 1, 0, (D3DFORMAT)0x12, D3DRTYPE_TEXTURE);
				static D3DSurface depth_surface, colour_surface;
				DWORD const size_word = (3u << 24) | (31u << 12) | 63u;
				memset(&depth_surface, 0, sizeof(depth_surface));
				memset(&colour_surface, 0, sizeof(colour_surface));
				depth_surface.Common = 0x50001;
				depth_surface.Data = memory ? memory->Data : 0;
				depth_surface.Format = 0x12e29;
				depth_surface.Size = size_word;
				colour_surface = depth_surface;
				colour_surface.Format = 0x11229;
				/* the depth word at a pixel (0 when there is no memory) */
				struct words
				{
					static DWORD at(D3DTexture *texture, int x, int y)
					{
						if (!texture)
							return 0;
						D3DLOCKED_RECT locked;
						D3DTexture_LockRect(texture, 0, &locked, NULL, 0);
						DWORD word = ((DWORD const *)((BYTE const *)locked.pBits + y * locked.Pitch))[x];
						D3DTexture_UnlockRect(texture, 0);
						return word;
					}
					static bool near_depth(DWORD word, double depth, double within)
					{
						double got = (double)(word >> 8);
						return (word & 0xffu) == 0 && got >= depth - within && got <= depth + within;
					}
					/* round 346: the checksum of every depth word, printed for
					   test.py, which wants the same in every way (the
					   backend's depth on z is the software path's word for
					   word) */
					static void print_sum(D3DTexture *texture, char const *name)
					{
						if (!texture)
							return;
						D3DLOCKED_RECT locked;
						D3DTexture_LockRect(texture, 0, &locked, NULL, 0);
						DWORD sum = 2166136261u;
						for (int y = 0; y < 32; y++)
							sum = (sum ^ checksum((BYTE const *)locked.pBits + y * locked.Pitch, 64 * 4)) * 16777619u;
						D3DTexture_UnlockRect(texture, 0);
						printf("depth words %s %08lx\n", name, (unsigned long)sum);
					}
					/* a corner at a window place, window z and w (the test's
					   window registers: z times 16777215 over w) */
					static void corner(float x, float y, float z, float w)
					{
						D3DDevice_SetVertexDataColor(9, 0xffffffffu);
						D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (x - 320.5f) * w / 320.0f, (y - 240.5f) * w / -240.0f,
							z * w / 16777215.0f, w);
					}
					/* a quad at w 1 whose window z goes from z_left to z_right */
					static void quad(float x0, float y0, float x1, float y1, float z_left, float z_right)
					{
						D3DDevice_Begin(D3DPT_QUADLIST);
						corner(x0, y0, z_left, 1.0f);
						corner(x1, y0, z_right, 1.0f);
						corner(x1, y1, z_right, 1.0f);
						corner(x0, y1, z_left, 1.0f);
						D3DDevice_End();
					}
				};
				D3DDevice_SetRenderTarget(&colour_surface, &depth_surface);
				set_viewport(0, 0, 64, 32);
				D3DDevice_Clear(0, NULL, 1 | 2, 0, 1.0f, 0);
				D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0);
				D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
				D3DDevice_SetRenderState(D3DRS_ZENABLE, 1);
				D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
				D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
				D3DDevice_SetTexture(0, NULL);
				plain_program(0, 4);
				/* the depth range: rows 0 to 7, the window z from -4,000,000
				   at the left edge to 12,000,000 at x 32 (500,000 a pixel, 0
				   at x 8), under 1: the pixels before 0 are left out; rows 8
				   to 15 the same under 0x10: held at 0 */
				D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 1);
				words::quad(0, 0, 32, 8, -4000000.0f, 12000000.0f);
				D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 0x10);
				words::quad(0, 8, 32, 16, -4000000.0f, 12000000.0f);
				bool range = words::at(memory, 2, 4) == 0xffffff00u && words::near_depth(words::at(memory, 20, 4),
					-4000000.0 + 20.5 * 500000.0, 64.0) && words::near_depth(words::at(memory, 31, 4),
					-4000000.0 + 31.5 * 500000.0, 64.0) && words::at(memory, 2, 12) == 0 &&
					words::near_depth(words::at(memory, 20, 12), -4000000.0 + 20.5 * 500000.0, 64.0);
				TEST_CHECK("pixel", "the light passes' depth range: with the depth test on z, D3DRS_DEPTHCLIPCONTROL 1 "
					"(shadow_map_states_begin) leaves out the pixels whose depth lies before 0, and 0x10 holds them at 0",
					memory != NULL && range);
				words::print_sum(memory, "range");
				/* a triangle across the eye's plane, as a light's casters reach
				   behind the light: A and B at w 2 (window 36, 18 and 60, 18),
				   C at w -2 (behind the eye), each corner's z before the
				   division w - 1, so the window z is 16777215 (1 - 1/w): 0 at
				   w 1, where the cut lies (window y 26, from x 30 to 66). C's
				   own window place is 48, 2: drawn as it is, the triangle
				   would cover the rows above A and B; cut, it covers the rows
				   from 18 to 26 below them, its depth 16777215 (1 - 1/w) with
				   1/w even on the screen (0.5 at row 18, 1 at row 26) */
				D3DDevice_Clear(0, NULL, 1 | 2, 0, 1.0f, 0);
				D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 1);
				{
					float const ax = (36.0f - 320.5f) * 2.0f / 320.0f, bx = (60.0f - 320.5f) * 2.0f / 320.0f;
					float const top = (18.0f - 240.5f) * 2.0f / -240.0f;
					float const cx = (48.0f - 320.5f) * -2.0f / 320.0f, cy = (2.0f - 240.5f) * -2.0f / -240.0f;
					D3DDevice_Begin(D3DPT_TRIANGLELIST);
					D3DDevice_SetVertexDataColor(9, 0xffffffffu);
					D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, ax, top, 1.0f, 2.0f);
					D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, bx, top, 1.0f, 2.0f);
					D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, cx, cy, -3.0f, -2.0f);
					D3DDevice_End();
				}
				bool behind = words::at(memory, 48, 10) == 0xffffff00u && words::at(memory, 48, 28) == 0xffffff00u &&
					words::near_depth(words::at(memory, 48, 22), 16777215.0 * (1.0 - (0.5 + 0.5 * 4.5 / 8.0)), 256.0) &&
					words::near_depth(words::at(memory, 48, 18), 16777215.0 * (1.0 - (0.5 + 0.5 * 0.5 / 8.0)), 256.0);
				TEST_CHECK("pixel", "a caster across the light's own plane (a corner behind the eye) is cut where its "
					"depth reaches 0, before the division: the rows its corner behind the eye would reach are left "
					"alone, and the part in front holds its depth", memory != NULL && behind);
				words::print_sum(memory, "behind");
				/* the depth offset: a flat quad at 1,000,000 (rows 0 to 7) is
				   written 550 further; a quad at 2,000,000 rising 1,000 a
				   pixel across x (rows 8 to 15) 550 plus twice 1,000 further;
				   with the offset off again (shadow_map_states_end), a flat quad at
				   3,000,000 (rows 16 to 23) as it is */
				D3DDevice_Clear(0, NULL, 1 | 2, 0, 1.0f, 0);
				D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 1);
				{
					float const offset = 550.0f, slope = 2.0f;
					DWORD offset_word, slope_word;
					memcpy(&offset_word, &offset, sizeof(offset_word));
					memcpy(&slope_word, &slope, sizeof(slope_word));
					D3DDevice_SetRenderState(D3DRS_POLYGONOFFSETZOFFSET, offset_word);
					D3DDevice_SetRenderState(D3DRS_POLYGONOFFSETZSLOPESCALE, slope_word);
				}
				words::quad(0, 0, 64, 8, 1000000.0f, 1000000.0f);
				words::quad(0, 8, 64, 16, 2000000.0f, 2064000.0f);
				D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 0);
				words::quad(0, 16, 64, 24, 3000000.0f, 3000000.0f);
				bool offset = words::near_depth(words::at(memory, 10, 4), 1000550.0, 1.0) &&
					words::near_depth(words::at(memory, 10, 12), 2000000.0 + 10.5 * 1000.0 + 2550.0, 2.0) &&
					words::near_depth(words::at(memory, 50, 12), 2000000.0 + 50.5 * 1000.0 + 2550.0, 2.0) &&
					words::near_depth(words::at(memory, 10, 20), 3000000.0, 1.0) && words::at(memory, 10, 28) == 0xffffff00u;
				TEST_CHECK("pixel", "the light passes' depth offset (shadow_map_states_begin: D3DRS_SOLIDOFFSETENABLE 1, the "
					"offset 550.0, the slope 2.0): a caster's depth is written 550 plus twice its change across a "
					"pixel further, and not once the offset is off (shadow_map_states_end)", memory != NULL && offset);
				words::print_sum(memory, "offset");
				/* round 346: slanted casters whose depths fall between the
				   24-bit steps, as the light's own are: two triangles with
				   corners at three w (weighed through 1/w), the offset on,
				   the second over the first under less or equal; the words
				   (printed for test.py) are the same in every way, and some
				   pixels of the second kept the first's depth */
				D3DDevice_Clear(0, NULL, 1 | 2, 0, 1.0f, 0);
				D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 1);
				D3DDevice_Begin(D3DPT_TRIANGLELIST);
				words::corner(1.3f, 0.7f, 1234567.3f, 1.3f);
				words::corner(63.1f, 5.9f, 2345678.9f, 2.7f);
				words::corner(9.6f, 31.2f, 3456789.1f, 0.9f);
				words::corner(0.4f, 30.8f, 2800000.7f, 1.1f);
				words::corner(62.7f, 1.5f, 1500000.3f, 2.1f);
				words::corner(58.2f, 31.6f, 1999999.9f, 1.7f);
				D3DDevice_End();
				D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 0);
				{
					int drawn = 0, cleared = 0;
					for (int y = 0; y < 32; y++)
						for (int x = 0; x < 64; x++)
						{
							DWORD word = words::at(memory, x, y);
							if (word == 0xffffff00u)
								cleared++;
							else if ((word & 0xffu) == 0 && (word >> 8) > 1000000u && (word >> 8) < 4000000u)
								drawn++;
						}
					TEST_CHECK("pixel", "slanted casters through 1/w with the depth offset: their depths written between "
						"the corners' (the rest of the map at the clear)", memory != NULL && drawn > 600 &&
						drawn + cleared == 64 * 32);
				}
				words::print_sum(memory, "slanted");
				/* round 346: the eye's plane with no depth test, the same
				   memory as a colour target alone, the colour written: the
				   triangle across the eye above (A and B at w 2, window
				   36, 18 and 60, 18; C at w -2, its window place 48, 2) is
				   cut where w nears 0, so it covers the rows from 18 down
				   (widening to the target's bottom), not those above A and
				   B up to C's place; one wholly behind the eye (w -1 at
				   window 4, 4, 28, 4 and 16, 14) and one with a corner of
				   no number (w NaN at window 8, 30, the others at w 1 at 2,
				   22 and 14, 22) are left out. Drawn as they were, the
				   first covered 48, 10 and the second 16, 8 */
				D3DDevice_SetRenderTarget(&colour_surface, NULL);
				D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
				D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 0);
				D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
				D3DDevice_Clear(0, NULL, 0xf0, 0, 1.0f, 0);
				{
					volatile float zero = 0.0f;
					float const no_number = zero / zero;
					unsigned long eye_before[2], eye_after[2];
					port_eye_counts(eye_before);
					D3DDevice_Begin(D3DPT_TRIANGLELIST);
					words::corner(36.0f, 18.0f, 8000000.0f, 2.0f);
					words::corner(60.0f, 18.0f, 8000000.0f, 2.0f);
					words::corner(48.0f, 2.0f, 8000000.0f, -2.0f);
					words::corner(4.0f, 4.0f, 8000000.0f, -1.0f);
					words::corner(28.0f, 4.0f, 8000000.0f, -1.0f);
					words::corner(16.0f, 14.0f, 8000000.0f, -1.0f);
					words::corner(2.0f, 22.0f, 8000000.0f, 1.0f);
					words::corner(14.0f, 22.0f, 8000000.0f, 1.0f);
					words::corner(8.0f, 30.0f, 8000000.0f, no_number);
					D3DDevice_End();
					port_eye_counts(eye_after);
					int above = 0;
					for (int y = 0; y < 18; y++)
						for (int x = 0; x < 64; x++)
							if (words::at(memory, x, y) != 0)
								above++;
					bool eye = above == 0 && words::at(memory, 48, 22) == 0xffffffffu &&
						words::at(memory, 48, 30) == 0xffffffffu && words::at(memory, 30, 31) == 0xffffffffu &&
						words::at(memory, 8, 26) == 0 && words::at(memory, 20, 30) == 0 &&
						eye_after[0] == eye_before[0] + 2 && eye_after[1] == eye_before[1] + 1;
					TEST_CHECK("pixel", "with no depth test, a triangle across the eye's plane is cut where w nears 0 "
						"(drawn from its corners in front, not through infinity), and those wholly behind the eye or "
						"with a corner of no number are left out (two cut, one of no place)", memory != NULL && eye);
				}
				words::print_sum(memory, "eye");
				D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 0);
				D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
				D3DDevice_SetRenderState(D3DRS_CULLMODE, 0x901);
				D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
				D3DDevice_SetRenderTarget(g_back, g_depth);
				set_viewport(0, 0, g_width, g_height);
				if (memory)
					D3DResource_Release(memory);
				plain_program(3, 8);
			}
			{
				/* round 346: a swizzled render texture's level as the colour
				   target (small_render_targets_create's two 64 x 64 textures, bitmap format
				   11, surface_select_with_viewport's targets 16, 29 and 17; round 344's
				   scratch print found the title drawing four-corner fans into
				   one, the format word 0x06610629). Cleared, then a fan of four
				   corners in the vertex colour over columns 8 to 39, rows 8 to
				   23, then one added over it and the clear (the blend reads the
				   target's pixels back) over columns 32 to 55, rows 16 to 39:
				   each word at its pixel's swizzled offset (bitmap_get_swizzled_offsets's
				   order) holds what the pixel's place gives, a step apart in a
				   byte at most */
				D3DTexture *texture = D3DDevice_CreateTexture2(64, 64, 1, 1, 0, (D3DFORMAT)0x06, D3DRTYPE_TEXTURE);
				D3DSurface *level = texture ? D3DTexture_GetSurfaceLevel2(texture, 0) : NULL;
				struct fans
				{
					static void fan(float x0, float y0, float x1, float y1, DWORD color)
					{
						float const xs[4] = { x0, x1, x1, x0 }, ys[4] = { y0, y0, y1, y1 };
						D3DDevice_Begin(D3DPT_TRIANGLEFAN);
						for (int i = 0; i < 4; i++)
						{
							D3DDevice_SetVertexDataColor(9, color);
							D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (xs[i] - 320.5f) / 320.0f, (ys[i] - 240.5f) / -240.0f,
								0.5f, 1.0f);
						}
						D3DDevice_End();
					}
					static bool near(DWORD got, DWORD wanted)
					{
						for (int shift = 0; shift < 32; shift += 8)
						{
							int a = (int)((got >> shift) & 0xff), b = (int)((wanted >> shift) & 0xff);
							if (a - b > 1 || b - a > 1)
								return false;
						}
						return true;
					}
				};
				bool drawn = level != NULL;
				unsigned long square_before[2], square_after[2];
				port_swizzled_shape_counts(64, 64, square_before);
				if (level)
				{
					D3DDevice_SetRenderTarget(level, NULL);
					set_viewport(0, 0, 64, 64);
					D3DDevice_Clear(0, NULL, 0xf0, 0xff102030, 1.0f, 0);
					D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
					D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
					D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
					D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
					D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
					D3DDevice_SetTexture(0, NULL);
					plain_program(0, 4);
					fans::fan(8.0f, 8.0f, 40.0f, 24.0f, 0xff80c040);
					D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
					D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
					D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
					D3DDevice_SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
					fans::fan(32.0f, 16.0f, 56.0f, 40.0f, 0x00101010);
					D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
					D3DLOCKED_RECT locked;
					D3DTexture_LockRect(texture, 0, &locked, NULL, 0);
					for (DWORD y = 0; y < 64 && drawn; y++)
						for (DWORD x = 0; x < 64 && drawn; x++)
						{
							DWORD at = 0;
							for (DWORD bit = 0; bit < 6; bit++)
								at |= (((x >> bit) & 1u) << (2 * bit)) | (((y >> bit) & 1u) << (2 * bit + 1));
							bool first = x >= 8 && x < 40 && y >= 8 && y < 24, second = x >= 32 && x < 56 && y >= 16 && y < 40;
							DWORD wanted = first ? 0xff80c040u : 0xff102030u;
							if (second)
								wanted += 0x00101010u;
							drawn = fans::near(((DWORD const *)locked.pBits)[at], wanted);
						}
					D3DTexture_UnlockRect(texture, 0);
				}
				TEST_CHECK("pixel", "four-corner fans drawn into a swizzled render texture's level (small_render_targets_create's, the "
					"title's): each pixel's word at its swizzled offset, the blend reading the target's words back",
					level != NULL && drawn);
				port_swizzled_shape_counts(64, 64, square_after);
				/* round 347: the notes count a swizzled target's draws and
				   clears under its shape. The 64 x 64 level above: two draws
				   and one clear more. Then a 32 x 16 level cleared once, every
				   word the clear's: one clear under 32 x 16, nothing under
				   16 x 32 and nothing more under 64 x 64 */
				D3DTexture *wide = D3DDevice_CreateTexture2(32, 16, 1, 1, 0, (D3DFORMAT)0x06, D3DRTYPE_TEXTURE);
				D3DSurface *wide_level = wide ? D3DTexture_GetSurfaceLevel2(wide, 0) : NULL;
				unsigned long wide_before[2], wide_after[2], tall[2], square_last[2];
				bool cleared = wide_level != NULL;
				port_swizzled_shape_counts(32, 16, wide_before);
				if (wide_level)
				{
					D3DDevice_SetRenderTarget(wide_level, NULL);
					set_viewport(0, 0, 32, 16);
					D3DDevice_Clear(0, NULL, 0xf0, 0xff405060, 1.0f, 0);
					D3DLOCKED_RECT locked;
					D3DTexture_LockRect(wide, 0, &locked, NULL, 0);
					for (DWORD at = 0; at < 32 * 16 && cleared; at++)
						cleared = ((DWORD const *)locked.pBits)[at] == 0xff405060u;
					D3DTexture_UnlockRect(wide, 0);
				}
				port_swizzled_shape_counts(32, 16, wide_after);
				port_swizzled_shape_counts(16, 32, tall);
				port_swizzled_shape_counts(64, 64, square_last);
				TEST_CHECK("pixel", "a swizzled target's draws and clears are counted under its shape: two draws and a clear "
					"under 64 x 64, a 32 x 16 level's clear under 32 x 16 alone",
					level != NULL && cleared &&
					square_after[0] == square_before[0] + 2 && square_after[1] == square_before[1] + 1 &&
					wide_after[0] == wide_before[0] && wide_after[1] == wide_before[1] + 1 &&
					tall[0] == 0 && tall[1] == 0 &&
					square_last[0] == square_after[0] && square_last[1] == square_after[1]);
				{
					/* round 348: the drawing backend clears and draws a
					   swizzled target on an image of its own (in rows; the
					   pixels go to the memory in bitmap_get_swizzled_offsets's order when
					   the game or the software path reads them, and come back
					   unswizzled when the game has written there), and a later
					   draw reads the level as a texture from that image (the
					   game draws into small_render_targets_create's textures and then reads
					   them). A 64 x 64 level cleared, three flat fans over it
					   (a wide band, a tall one, so a level read across would
					   show, and a small one with alpha 0x80), then read
					   through the point filter onto the back buffer at columns
					   170 to 233, rows 252 to 315 (frame 7's free columns 160
					   to 330 of those rows), one texel a pixel (the
					   coordinates in fractions of the size, at the texels'
					   centres). Then the game writes two texels through a lock
					   and a fourth fan is drawn, and the level is read again
					   at columns 250 to 313. Each word at its swizzled offset,
					   the back buffer the level's texels in rows. With the
					   backend on, the clear and the four draws are its own
					   (with the check the software path does the same in
					   memory beside it), and the first read comes from its
					   image with no copy of the image to the memory first */
					struct levels
					{
						/* the level's word at a texel after the first three
						   fans (and, later, the game's two texels and the
						   fourth fan) */
						static DWORD wanted(DWORD x, DWORD y, bool later)
						{
							if (later && x == 50 && y == 9)
								return 0xff123456u;
							if (later && x == 1 && y == 60)
								return 0xff654321u;
							if (later && x >= 40 && x < 48 && y >= 44 && y < 52)
								return 0xffffff00u;
							return (x >= 30 && x < 45 && y >= 30 && y < 37) ? 0x80ff0000u :
								(x >= 6 && x < 14 && y >= 12 && y < 62) ? 0xff00ff00u :
								(x >= 4 && x < 60 && y >= 2 && y < 10) ? 0xff0000ffu : 0xff204060u;
						}
						/* the level read onto the back buffer at x0, 252 */
						static void read(float x0)
						{
							float const xs[4] = { x0, x0 + 64.0f, x0 + 64.0f, x0 }, ys[4] = { 252.0f, 252.0f, 316.0f, 316.0f };
							float const us[4] = { 0.0f, 1.0f, 1.0f, 0.0f }, vs[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
							D3DDevice_Begin(D3DPT_QUADLIST);
							for (int i = 0; i < 4; i++)
							{
								D3DDevice_SetVertexData4f(8, us[i], vs[i], 0.0f, 1.0f);
								corner(xs[i], ys[i], 1000.0f, 0xffffffff);
							}
							D3DDevice_End();
						}
					};
					D3DTexture *read = D3DDevice_CreateTexture2(64, 64, 1, 1, 0, (D3DFORMAT)0x06, D3DRTYPE_TEXTURE);
					D3DSurface *read_level = read ? D3DTexture_GetSurfaceLevel2(read, 0) : NULL;
					unsigned long kinds_before[7], kinds_after[7], targets_before[8], targets_after[8];
					unsigned long stage_before[PORT_VULKAN_PIXEL_COUNTS], stage_after[PORT_VULKAN_PIXEL_COUNTS];
					bool words_right = read_level != NULL, first_read = false, second_read = false;
					port_swizzled_counts(kinds_before);
					if (read_level)
					{
						D3DDevice_SetRenderTarget(read_level, NULL);
						set_viewport(0, 0, 64, 64);
						D3DDevice_Clear(0, NULL, 0xf0, 0xff204060, 1.0f, 0);
						D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
						D3DDevice_SetTexture(0, NULL);
						plain_program(0, 4);
						fans::fan(4.0f, 2.0f, 60.0f, 10.0f, 0xff0000ffu);
						fans::fan(6.0f, 12.0f, 14.0f, 62.0f, 0xff00ff00u);
						fans::fan(30.0f, 30.0f, 45.0f, 37.0f, 0x80ff0000u);
						port_backend_counts(targets_before);
						port_vulkan_pixel_counts(stage_before);
						D3DDevice_SetRenderTarget(g_back, g_depth);
						set_viewport(0, 0, g_width, g_height);
						D3DDevice_SetTexture(0, (D3DBaseTexture *)read);
						sampler_states(0, 1);
						plain_program(1, 8);
						levels::read(170.0f);
						port_backend_counts(targets_after);
						port_vulkan_pixel_counts(stage_after);
						for (DWORD y = 0; y < 64; y++)
							for (DWORD x = 0; x < 64; x++)
								expect_pixel(170 + x, 252 + y, 0xffffffffu, levels::wanted(x, y, false));
						first_read = backend_holds_expected();
						if (!first_read)
							show_difference("a swizzled target read as a texture");
						D3DDevice_SetTexture(0, NULL);
						/* the game's own two texels, through a lock */
						D3DLOCKED_RECT locked;
						D3DTexture_LockRect(read, 0, &locked, NULL, 0);
						for (DWORD y = 0; y < 64; y++)
							for (DWORD x = 0; x < 64; x++)
								if (!fans::near(((DWORD const *)locked.pBits)[swizzled(x, y, 64, 64)], levels::wanted(x, y, false)))
									words_right = false;
						((DWORD *)locked.pBits)[swizzled(50, 9, 64, 64)] = 0xff123456u;
						((DWORD *)locked.pBits)[swizzled(1, 60, 64, 64)] = 0xff654321u;
						D3DTexture_UnlockRect(read, 0);
						/* a fourth fan over them, and the level read again */
						D3DDevice_SetRenderTarget(read_level, NULL);
						set_viewport(0, 0, 64, 64);
						plain_program(0, 4);
						fans::fan(40.0f, 44.0f, 48.0f, 52.0f, 0xffffff00u);
						D3DDevice_SetRenderTarget(g_back, g_depth);
						set_viewport(0, 0, g_width, g_height);
						D3DDevice_SetTexture(0, (D3DBaseTexture *)read);
						plain_program(1, 8);
						levels::read(250.0f);
						D3DDevice_SetTexture(0, NULL);
						for (DWORD y = 0; y < 64; y++)
							for (DWORD x = 0; x < 64; x++)
								expect_pixel(250 + x, 252 + y, 0xffffffffu, levels::wanted(x, y, true));
						second_read = backend_holds_expected();
						if (!second_read)
							show_difference("a swizzled target written by the game, drawn again and read");
						D3DTexture_LockRect(read, 0, &locked, NULL, 0);
						for (DWORD y = 0; y < 64; y++)
							for (DWORD x = 0; x < 64; x++)
								if (!fans::near(((DWORD const *)locked.pBits)[swizzled(x, y, 64, 64)], levels::wanted(x, y, true)))
									words_right = false;
						D3DTexture_UnlockRect(read, 0);
						/* what the back buffer holds there from here on, so a
						   fault here fails these checks alone */
						if (port_backend_read_back_buffer(g_read, g_width * g_height * 4) == g_width * g_height * 4)
							for (DWORD y = 252; y < 316; y++)
								for (DWORD x = 170; x < 314; x++)
									g_expected[y * g_width + x] = read_pixel(x, y);
					}
					port_swizzled_counts(kinds_after);
					TEST_CHECK("pixel", "a swizzled target cleared and drawn, then read as a texture by a draw on the back "
						"buffer (small_render_targets_create's level): the back buffer the level's texels in rows; written by the game "
						"through a lock, drawn again and read again: its words, the drawn ones' and the fan's",
						read_level != NULL && first_read && second_read);
					TEST_CHECK("pixel", "and the level's words, read through a lock after each read, at their swizzled "
						"offsets", read_level != NULL && words_right);
					TEST_CHECK("pixel", "with the drawing backend on, a swizzled target's clear and draws are the backend's "
						"own, on its image, and a draw reads the level from that image with no copy to the memory first "
						"(headless: the software path's, in rows)",
						read_level != NULL && (drawing ?
							kinds_after[0] == kinds_before[0] + 4 && kinds_after[1] == kinds_before[1] + 1 &&
							kinds_after[2] == kinds_before[2] && kinds_after[3] == kinds_before[3] &&
							stage_after[16] == stage_before[16] + 1 && targets_after[4] == targets_before[4] :
							kinds_after[0] == kinds_before[0] && kinds_after[1] == kinds_before[1] &&
							kinds_after[2] == kinds_before[2] + 4 && kinds_after[3] == kinds_before[3] + 1));
					printf("note swizzled read: backend draws %lu, clears %lu, software draws %lu, clears %lu; the first "
						"read: target reads %lu, copies back %lu\n", kinds_after[0] - kinds_before[0],
						kinds_after[1] - kinds_before[1], kinds_after[2] - kinds_before[2], kinds_after[3] - kinds_before[3],
						stage_after[16] - stage_before[16], targets_after[4] - targets_before[4]);
					if (read_level)
						D3DResource_Release(read_level);
					g_swizzled_read = read;
				}
				D3DDevice_SetRenderState(D3DRS_CULLMODE, 0x901);
				D3DDevice_SetRenderTarget(g_back, g_depth);
				set_viewport(0, 0, g_width, g_height);
				if (wide_level)
					D3DResource_Release(wide_level);
				if (wide)
					D3DResource_Release(wide);
				if (level)
					D3DResource_Release(level);
				if (texture)
					D3DResource_Release(texture);
				plain_program(3, 8);
			}
			{
				/* round 351: targets that share memory, as the second level's
				   frames use them: over one block (a 160 x 120 linear texture's
				   76,800 bytes) a 160 x 120 colour target and a 128 x 128 one
				   from the same address (the game's render surfaces lie over
				   memory the texture cache lends, render_target_create_temporary; a scratch
				   print in the game found these two shapes at one address,
				   each drawn on in every frame). The first is cleared and gets
				   a quad; the second, with no clear, gets a quad of its own,
				   so its other pixels are the first target's bytes as its own
				   rows hold them (160 pixels a row against 128); then the
				   first again, with a third quad over what the second left.
				   The memory, read through a lock at the end, holds every
				   word where the three draws and the clear put it. With the
				   drawing backend on, the pixels go from one target's image
				   to the next on the host device: no image is copied back to
				   the memory before the lock, each image is parked and taken
				   up again, and the first target, cleared whole at its first
				   use, is not filled from the memory */
				D3DTexture *block = D3DDevice_CreateTexture2(160, 120, 1, 1, 0, (D3DFORMAT)0x12, D3DRTYPE_TEXTURE);
				static D3DSurface wide_target, square_target;
				struct shared
				{
					/* the block's word at index i after the three draws */
					static DWORD wanted(DWORD i)
					{
						DWORD x = i % 160, y = i / 160, sx = i % 128, sy = i / 128;
						if (x < 16 && y >= 60 && y < 64)
							return 0xff7722aau;
						if (i < 128 * 128 && sx >= 100 && sx < 120 && sy >= 100 && sy < 110)
							return 0xff11ee55u;
						return (x >= 10 && x < 150 && y >= 5 && y < 20) ? 0xffc08040u : 0xff203040u;
					}
					static bool near(DWORD got, DWORD wanted)
					{
						for (int shift = 0; shift < 32; shift += 8)
						{
							int a = (int)((got >> shift) & 0xff), b = (int)((wanted >> shift) & 0xff);
							if (a - b > 1 || b - a > 1)
								return false;
						}
						return true;
					}
				};
				unsigned long targets_before[8], targets_drawn[8], targets_after[8];
				unsigned long carry_before[7], carry_drawn[7], carry_after[7];
				bool words = block != NULL;
				DWORD first_wrong = 0, wrong = 0;
				memset(&wide_target, 0, sizeof(wide_target));
				memset(&square_target, 0, sizeof(square_target));
				wide_target.Common = 0x50001;
				wide_target.Data = block ? block->Data : 0;
				wide_target.Format = 0x11229;
				wide_target.Size = ((640u / 64 - 1) << 24) | (119u << 12) | 159u;
				square_target.Common = 0x50001;
				square_target.Data = wide_target.Data;
				square_target.Format = 0x11229;
				square_target.Size = ((512u / 64 - 1) << 24) | (127u << 12) | 127u;
				port_backend_counts(targets_before);
				port_vulkan_carry_counts(carry_before);
				memcpy(targets_drawn, targets_before, sizeof(targets_drawn));
				memcpy(targets_after, targets_before, sizeof(targets_after));
				memcpy(carry_drawn, carry_before, sizeof(carry_drawn));
				memcpy(carry_after, carry_before, sizeof(carry_after));
				if (block)
				{
					D3DDevice_SetRenderTarget(&wide_target, NULL);
					set_viewport(0, 0, 160, 120);
					D3DDevice_Clear(0, NULL, 0xf0, 0xff203040, 1.0f, 0);
					D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
					D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
					D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
					D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
					D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
					D3DDevice_SetTexture(0, NULL);
					plain_program(0, 4);
					quad(10, 5, 150, 20, 1000, 1000, 0xffc08040);
					D3DDevice_SetRenderTarget(&square_target, NULL);
					set_viewport(0, 0, 128, 128);
					quad(100, 100, 120, 110, 1000, 1000, 0xff11ee55);
					D3DDevice_SetRenderTarget(&wide_target, NULL);
					set_viewport(0, 0, 160, 120);
					quad(0, 60, 16, 64, 1000, 1000, 0xff7722aa);
					port_backend_counts(targets_drawn);
					port_vulkan_carry_counts(carry_drawn);
					D3DDevice_SetRenderTarget(g_back, g_depth);
					set_viewport(0, 0, g_width, g_height);
					D3DLOCKED_RECT locked;
					D3DTexture_LockRect(block, 0, &locked, NULL, 0);
					for (DWORD i = 0; i < 160 * 120; i++)
						if (!shared::near(((DWORD const *)locked.pBits)[i], shared::wanted(i)))
						{
							if (!wrong++)
								first_wrong = i;
							words = false;
						}
					D3DTexture_UnlockRect(block, 0);
					port_backend_counts(targets_after);
					port_vulkan_carry_counts(carry_after);
				}
				if (!words)
					printf("note shared memory: %lu words wrong, the first at word %lu\n", (unsigned long)wrong,
						(unsigned long)first_wrong);
				TEST_CHECK("pixel", "two targets of different shapes over one block of memory (160 x 120 and 128 x 128, the "
					"second level's), drawn on one after the other: the memory holds every word where the clear and the "
					"three draws put it, the second target's rows over the first's bytes", words);
				TEST_CHECK("pixel", "with the drawing backend on, the pixels go from one target's image to the next on the "
					"host device: two images parked with their pixels carried and two filled over carried bytes, the "
					"first target's image taken up again, its first use (a clear of all of it) not filled, and no image "
					"copied back to the memory before the lock (one at the lock); with the check or headless nothing "
					"is carried",
					block != NULL && (drawing && !checking ?
						carry_drawn[0] == carry_before[0] + 2 && carry_drawn[1] == carry_before[1] + 2 &&
						carry_drawn[3] == carry_before[3] + 1 && carry_drawn[4] == carry_before[4] + 1 &&
						targets_drawn[4] == targets_before[4] && targets_after[4] == targets_before[4] + 1 :
						carry_after[0] == carry_before[0] && carry_after[1] == carry_before[1] &&
						carry_after[2] == carry_before[2]));
				printf("note shared memory: parked with pixels carried %lu, filled over carried bytes %lu, carried bytes "
					"to the memory %lu, parked images taken up again %lu, first use a whole clear %lu; copies back "
					"before the lock %lu, at the lock %lu\n", carry_after[0] - carry_before[0],
					carry_after[1] - carry_before[1], carry_after[2] - carry_before[2], carry_after[3] - carry_before[3],
					carry_after[4] - carry_before[4], targets_drawn[4] - targets_before[4],
					targets_after[4] - targets_drawn[4]);
				D3DDevice_SetRenderState(D3DRS_CULLMODE, 0x901);
				if (block)
					D3DResource_Release(block);
				plain_program(3, 8);
			}

			/* the dot-product reads. light_transfer_set_section_offsets's modes (0x2621): stage
			   2's flat texture, 8 x 8 with four levels, at the products of
			   stage 1's and stage 2's coordinates with stage 0's texel as a
			   vector; the vector 0, 0, 1 makes the products the third
			   coordinates, so stage 1's third coordinate from 0 to 4 r
			   across 32 pixels is r texels a pixel */
			static DWORD const level_colors[4] = { 0xffc02020, 0xff20c020, 0xff2020c0, 0xffc0c020 };
			static DWORD const vector_texels[2] = { 0xff8080ff, 0xff8080c0 };
			D3DTexture *vectors[2];
			for (int n = 0; n < 2; n++)
			{
				D3DLOCKED_RECT locked;
				vectors[n] = D3DDevice_CreateTexture2(2, 2, 1, 1, 0, (D3DFORMAT)0x06, D3DRTYPE_TEXTURE);
				D3DTexture_LockRect(vectors[n], 0, &locked, NULL, 0);
				for (DWORD i = 0; i < 4; i++)
					((DWORD *)locked.pBits)[i] = vector_texels[n];
				D3DTexture_UnlockRect(vectors[n], 0);
			}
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
			for (DWORD stage = 0; stage < 4; stage++)
				sampler_states(stage, 1);
			D3DDevice_SetTexture(0, (D3DBaseTexture *)vectors[0]);
			D3DDevice_SetTexture(2, (D3DBaseTexture *)levels);
			memset(&g_program, 0, sizeof(g_program));
			g_program.PSTextureModes = 0x2621;
			g_program.PSDotMapping = 0x11;
			g_program.PSCombinerCount = 0x11100;
			g_program.PSFinalCombinerInputsABCD = 0xa;
			g_program.PSFinalCombinerInputsEFG = 0x1a00;
			D3DDevice_SetPixelShaderProgram(&g_program);
			{
				static float const rates[4] = { 0.5f, 2.0f, 4.0f, 16.0f };
				for (int i = 0; i < 4; i++)
				{
					long x = 330 + 40 * (long)i;
					float left[4][4] = { { 0.5f, 0.5f, 0, 1 }, { 9, 9, 0, 0 }, { 9, 9, 0.5f, 0 } };
					float right[4][4] = { { 0.5f, 0.5f, 0, 1 }, { 9, 9, rates[i] * 4.0f, 0 }, { 9, 9, 0.5f, 0 } };
					edge_quad((float)x, 90, (float)x + 32, 100, 1000, 1000, left, right);
					expect_rectangle(x, 90, x + 32, 100, 0xffffffffu, level_colors[i]);
				}
				/* a vector half as long (the texel 0xc0: 64 / 127) halves the
				   products' change: 4 texels a pixel of the coordinate read
				   as 2, level 1 */
				float left[4][4] = { { 0.5f, 0.5f, 0, 1 }, { 9, 9, 0, 0 }, { 9, 9, 0.5f, 0 } };
				float right[4][4] = { { 0.5f, 0.5f, 0, 1 }, { 9, 9, 16.0f, 0 }, { 9, 9, 0.5f, 0 } };
				D3DDevice_SetTexture(0, (D3DBaseTexture *)vectors[1]);
				edge_quad(490, 90, 522, 100, 1000, 1000, left, right);
				expect_rectangle(490, 90, 522, 100, 0xffffffffu, level_colors[1]);
				D3DDevice_SetTexture(0, (D3DBaseTexture *)vectors[0]);
				/* through 1/w: the third coordinate from 0 at w 1000 to 6 at
				   w 6000 across 40 pixels: 48 * 6 / (6 - 5 t)^2 / 40 texels a
				   pixel at a fraction t across: level 0 for 30 pixels, level
				   1 for five, level 2 for four, level 3 in the last */
				static struct level_run const deep[4] = { { 30, 0xffc02020 }, { 5, 0xff20c020 }, { 4, 0xff2020c0 },
					{ 1, 0xffc0c020 } };
				float far_edge[4][4] = { { 0.5f, 0.5f, 0, 1 }, { 9, 9, 6.0f, 0 }, { 9, 9, 0.5f, 0 } };
				edge_quad(530, 90, 570, 100, 1000, 6000, left, far_edge);
				expect_runs(530, 90, 100, deep, 4);
			}
			same = backend_holds_expected();
			if (!same)
				show_difference("dot-product read levels");
			TEST_CHECK("pixel", "a flat texture read at two dot products (mode 9) takes its level from the products' "
				"change across a pixel: the coordinates' change times the vector, at each pixel where the quad goes "
				"into the depth", same);
			/* the reflection modes with the cube map of seven levels on
			   stages 2 and 3: the vector 0, 0, 1 makes the three products
			   the stages' third coordinates (a direction), the eye their
			   fourth */
			D3DDevice_SetTexture(2, (D3DBaseTexture *)faces);
			D3DDevice_SetTexture(3, (D3DBaseTexture *)faces);
			{
				struct reflected { long x, width; int output; float from[3], to[3], eye_from[3], eye_to[3]; int count;
					struct level_run runs[4]; } const draws[4] = {
					/* mode 11 at 1, a, 0.3, a from -0.5 to 0.5 across 16
					   pixels: 2 texels a pixel, level 1 of the +x face */
					{ 330, 16, 0, { 1, -0.5f, 0.3f }, { 1, 0.5f, 0.3f }, { 0, 0, 1 }, { 0, 0, 1 }, 1,
						{ { 16, level_texel(0, 1) } } },
					/* mode 11 with the largest part changing, as the mode 3
					   quad above */
					{ 354, 20, 0, { 1, -0.7f, 0.3f }, { 4, 2.8f, 1.2f }, { 0, 0, 1 }, { 0, 0, 1 }, 4,
						{ { 2, level_texel(0, 3) }, { 3, level_texel(0, 2) }, { 5, level_texel(0, 1) },
							{ 10, level_texel(0, 0) } } },
					/* mode 12: the eye 0, 0, 1 reflected about 1, a, 0.3 with
					   a from -0.5 to 3 across 16 pixels is 0.6 n / (n . n)
					   less the eye, on the -z face, read at about 4 texels a
					   pixel at the left and half a texel at the right: level
					   2 for six pixels, level 1 for three, then level 0 */
					{ 382, 16, 1, { 1, -0.5f, 0.3f }, { 1, 3.0f, 0.3f }, { 0, 0, 1 }, { 0, 0, 1 }, 3,
						{ { 6, level_texel(5, 2) }, { 3, level_texel(5, 1) }, { 7, level_texel(5, 0) } } },
					/* mode 12 with the eye the vector itself: its reflection
					   is the vector, read as mode 11 reads it */
					{ 406, 16, 1, { 1, -0.5f, 0.3f }, { 1, 0.5f, 0.3f }, { 1, -0.5f, 0.3f }, { 1, 0.5f, 0.3f }, 1,
						{ { 16, level_texel(0, 1) } } } };
				for (unsigned i = 0; i < sizeof(draws) / sizeof(draws[0]); i++)
				{
					float left[4][4] = { { 0.5f, 0.5f, 0, 1 } }, right[4][4] = { { 0.5f, 0.5f, 0, 1 } };
					for (int row = 0; row < 3; row++)
					{
						left[1 + row][0] = left[1 + row][1] = right[1 + row][0] = right[1 + row][1] = 9;
						left[1 + row][2] = draws[i].from[row];
						left[1 + row][3] = draws[i].eye_from[row];
						right[1 + row][2] = draws[i].to[row];
						right[1 + row][3] = draws[i].eye_to[row];
					}
					memset(&g_program, 0, sizeof(g_program));
					g_program.PSTextureModes = 1 | (17 << 5) | (11 << 10) | (12 << 15);
					g_program.PSDotMapping = 0x111;
					g_program.PSCombinerCount = 0x11100;
					g_program.PSFinalCombinerInputsABCD = 0xa + (DWORD)draws[i].output;
					g_program.PSFinalCombinerInputsEFG = (0x1a + (DWORD)draws[i].output) << 8;
					D3DDevice_SetPixelShaderProgram(&g_program);
					edge_quad((float)draws[i].x, 110, (float)(draws[i].x + draws[i].width), 120, 1000, 1000, left, right);
					expect_runs(draws[i].x, 110, 120, draws[i].runs, draws[i].count);
				}
			}
			same = backend_holds_expected();
			if (!same)
				show_difference("reflection mode levels");
			TEST_CHECK("pixel", "a cube map read at three dot products (mode 11) and at the eye's reflection (mode 12) "
				"takes its level from the change of the place on the face across a pixel, as mode 3 does", same);
			for (DWORD stage = 0; stage < 4; stage++)
				D3DDevice_SetTexture(stage, NULL);
			D3DResource_Release(vectors[0]);
			D3DResource_Release(vectors[1]);
			D3DResource_Release(levels);
			if (small)
				D3DResource_Release(small);
			if (faces)
				D3DResource_Release(faces);
			sampler_states(0, 1, 1);
		}
		{
			/* triangles with corners far outside the window (since round
			   341 cut at the guard lines, 2,047 pixels out, for both paths
			   alike). The game's 3D draws have them: the ground under the
			   eye, cut at the near plane. Within a viewport of 290 x 35: a
			   triangle in one colour whose top edge lies on row 262, from
			   two million pixels left of the window to three million right
			   of it, and whose third corner is four million below: every
			   pixel from row 262 down, none above */
			set_viewport(330, 250, 290, 35);
			plain_program(0, 4);
			D3DDevice_Begin(D3DPT_TRIANGLELIST);
			corner(-2000000.0f, 262, 1000, 0xff3060c0);
			corner(3000000.0f, 262, 3000, 0xff3060c0);
			corner(320, 4000000.0f, 2000, 0xff3060c0);
			D3DDevice_End();
			expect_rectangle(330, 262, 620, 285, 0xffffffffu, 0xff3060c0);
			/* two triangles that share an edge across the viewport, every
			   corner thousands of pixels out and at its own w, added to the
			   target (the blend factors one and one): each pixel is drawn
			   once, by one triangle or the other, none on the shared edge
			   left out or drawn twice */
			set_viewport(330, 285, 290, 35);
			D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
			D3DDevice_SetRenderState(D3DRS_SRCBLEND, 1);
			D3DDevice_SetRenderState(D3DRS_DESTBLEND, 1);
			D3DDevice_SetRenderState(D3DRS_BLENDOP, 32774);
			D3DDevice_Begin(D3DPT_QUADLIST);
			corner(-5000, -2000, 1000, 0x00404040);
			corner(6000, -4000, 2000, 0x00404040);
			corner(5900, 2600, 3000, 0x00404040);
			corner(-5200, 4500, 1500, 0x00404040);
			D3DDevice_End();
			expect_rectangle(330, 285, 620, 320, 0xffffffffu, 0xff404040);
			D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
			set_viewport(0, 0, g_width, g_height);
			bool same = backend_holds_expected();
			if (!same)
				show_difference("triangles far outside the window");
			TEST_CHECK("pixel", "triangles with corners far outside the window (millions of pixels, and thousands with "
				"a shared edge across the viewport) cover their pixels once each, the same from both paths", same);
		}
		{
			/* fog. The game turns fog on at start-up (render_device.cpp),
			   sets the fog colour (render_queue.cpp) and nothing else of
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
			/* round 375: a factor that is no finite number, the same on both
			   paths: an infinite one is at its end of 0 to 1, one that is no
			   number is 0; the largest finite one is 1, as 2 is */
			static DWORD const ends[5] = { 0x7f800000, 0xff800000, 0x7fc00000, 0xffc00000, 0x7f7fffff };
			for (int i = 0; i < 5; i++)
			{
				long x = 280 + 40 * (long)i;
				D3DDevice_SetVertexData4f(13, *(float const *)&ends[i], 0.0f, 0.0f, 1.0f);
				quad((float)x, 420, (float)x + 32, 440, 1000, 1000, 0xffffffff);
				expect_rectangle(x, 420, x + 32, 440, 0xffffffffu, i == 0 || i == 4 ? 0xffffffff : 0xff2040c0);
			}
			same = backend_holds_expected();
			if (!same)
				show_difference("fog factors that are no finite number");
			TEST_CHECK("pixel", "fog: an infinite factor is the end of 0 to 1 it lies past, and one that is no number is 0",
				same);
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
		unsigned long swizzled_before[7], swizzled_after[7];
		port_swizzled_counts(swizzled_before);
		D3DDevice_Swap(0);
		g_frames++;
		printf("frame %d %lu %lu %08lx\n", g_frames, (unsigned long)g_width, (unsigned long)g_height,
			(unsigned long)checksum((unsigned char const *)g_expected, g_width * g_height * 4));
		/* round 348: with the check, the backend's image of the swizzled
		   target above (still held) is compared with the memory at the
		   frame's present, and agrees */
		port_swizzled_counts(swizzled_after);
		TEST_CHECK("pixel", "with the check, the backend's image of a swizzled target is compared with the memory at a "
			"presented frame and agrees (none compared without the check)",
			g_swizzled_read != NULL && (checking ?
				swizzled_after[4] == swizzled_before[4] + 1 && swizzled_after[5] == swizzled_before[5] :
				swizzled_after[4] == swizzled_before[4]));
		if (g_swizzled_read)
			D3DResource_Release(g_swizzled_read);
		g_swizzled_read = NULL;
	}

	/* ---- frame 8: large triangles. 300 triangles with corners anywhere
	   within 2,600 pixels of the window, on sixteenths of a pixel, each
	   corner at its own w, each added to the target as 6 in one colour
	   part. No copy: the frame the backend drew must be the software
	   path's, pixel for pixel; a pixel one path covers and the other does
	   not would be 6 apart ---- */
	{
		clear(0xff000000);
		D3DDevice_SetRenderState(D3DRS_FOGENABLE, 0);
		D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
		D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
		D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
		D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
		D3DDevice_SetRenderState(D3DRS_SRCBLEND, 1);
		D3DDevice_SetRenderState(D3DRS_DESTBLEND, 1);
		D3DDevice_SetRenderState(D3DRS_BLENDOP, 32774);
		stencil_mode(0);
		plain_program(0, 4);
		DWORD seed = 20261213u;
		for (int i = 0; i < 300; i++)
		{
			float place[3][3];
			for (int k = 0; k < 3; k++)
			{
				seed = seed * 1664525u + 1013904223u;
				place[k][0] = (float)((seed >> 8) % (5840u * 16u)) / 16.0f - 2600.0f;
				seed = seed * 1664525u + 1013904223u;
				place[k][1] = (float)((seed >> 8) % (5680u * 16u)) / 16.0f - 2600.0f;
				seed = seed * 1664525u + 1013904223u;
				place[k][2] = 500.0f + (float)((seed >> 8) % 3500u);
			}
			D3DDevice_Begin(D3DPT_TRIANGLELIST);
			for (int k = 0; k < 3; k++)
				corner(place[k][0], place[k][1], place[k][2], 0x06u << (8 * (i % 3)));
			D3DDevice_End();
		}
		D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
		unsigned bytes = g_width * g_height * 4;
		port_backend_read_back_buffer(g_read, bytes);
		printf("drawn %d %08lx\n", g_frames + 1, (unsigned long)checksum(g_read, bytes));
		{
			unsigned long apart = 0, covered = 0;
			int most = 0;
			D3DLOCKED_RECT locked;
			D3DSurface_LockRect(g_back, &locked, NULL, 0);
			for (DWORD y = 0; y < g_height; y++)
				for (DWORD x = 0; x < g_width; x++)
				{
					DWORD a = ((DWORD *)((BYTE *)locked.pBits + y * locked.Pitch))[x], b = ((DWORD *)g_read)[y * g_width + x];
					if (b & 0xffffff)
						covered++;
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
			TEST_CHECK("pixel", "300 large triangles (corners up to 2,600 pixels outside the window, each at its own w) "
				"cover most of the window, and the frame the backend drew is the software path's pixel for pixel",
				apart == 0 && covered > g_width * g_height / 2);
		}
		/* the frame as it was read back is the test's copy of it (the
		   frame file of a run with no frame number holds the last frame) */
		memcpy(g_expected, g_read, bytes);
		D3DDevice_Swap(0);
		g_frames++;
		printf("frame %d %lu %lu %08lx\n", g_frames, (unsigned long)g_width, (unsigned long)g_height,
			(unsigned long)checksum((unsigned char const *)g_expected, g_width * g_height * 4));
	}

	/* ---- frame 9: the texel filter. Texels of random bytes read through
	   the linear and the point filters at places between them, under the
	   four address modes, magnified and minified (two levels weighed),
	   with the alpha test at its reference in half the draws. The
	   coordinates step by 37/1024 or 37/256 of the size a pixel (37/64
	   or 2 5/16 texels), so both paths have exactly the same places and
	   the filter's weights are sixty-fourths: a weighed texel's byte
	   often lies half-way between two steps, where a filter that rounds
	   its own way lands on the other side. No copy: the frame the backend
	   drew must be the software path's, pixel for pixel ---- */
	{
		clear(0xff000000);
		D3DDevice_LoadVertexShaderProgram(game_program, 0);
		D3DDevice_SelectVertexShaderDirect(NULL, 0);
		D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
		D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
		D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
		D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
		D3DDevice_SetRenderState(D3DRS_FOGENABLE, 0);
		D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
		stencil_mode(0);
		/* a swizzled 16 x 16 texture with its five levels and a linear 16 x
		   16 one, every byte random */
		DWORD seed = 20261214u;
		D3DTexture *levels = D3DDevice_CreateTexture2(16, 16, 1, 5, 0, (D3DFORMAT)0x06, D3DRTYPE_TEXTURE);
		D3DTexture *linear = D3DDevice_CreateTexture2(16, 16, 1, 1, 0, (D3DFORMAT)0x12, D3DRTYPE_TEXTURE);
		for (UINT level = 0; level < 5; level++)
		{
			D3DLOCKED_RECT locked;
			DWORD size = 16u >> level;
			D3DTexture_LockRect(levels, level, &locked, NULL, 0);
			for (DWORD i = 0; i < size * size; i++)
			{
				seed = seed * 1664525u + 1013904223u;
				((DWORD *)locked.pBits)[i] = seed;
			}
			D3DTexture_UnlockRect(levels, level);
		}
		{
			D3DLOCKED_RECT locked;
			D3DTexture_LockRect(linear, 0, &locked, NULL, 0);
			for (DWORD y = 0; y < 16; y++)
				for (DWORD x = 0; x < 16; x++)
				{
					seed = seed * 1664525u + 1013904223u;
					((DWORD *)((BYTE *)locked.pBits + y * locked.Pitch))[x] = seed;
				}
			D3DTexture_UnlockRect(linear, 0);
		}
		plain_program(1, 8);
		static DWORD const addresses[4] = { 3, 1, 2, 4 };
		for (int row = 0; row < 6; row++)
		{
			/* rows 0 and 1 magnified (37/64 texel a pixel), 2 and 3
			   minified (2 5/16: levels 1 and 2 weighed), each with the
			   linear filters, then with the alpha test (greater than 0x80);
			   row 4 the point filters, magnified and minified; row 5 the
			   linear texture, its coordinates in texels */
			bool minified = row == 2 || row == 3;
			float rate = minified ? 37.0f / 256.0f : 37.0f / 1024.0f;
			D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, row == 1 || row == 3 || row == 5);
			D3DDevice_SetRenderState(D3DRS_ALPHAREF, 0x80);
			D3DDevice_SetRenderState(D3DRS_ALPHAFUNC, 0x204);
			for (int i = 0; i < 4; i++)
			{
				float x = 20.0f + 76.0f * (float)i;
				if (row == 5)
				{
					/* the linear texture: the coordinates in texels, 37/64 of a
					   texel a pixel */
					set_text_registers(37.0f / 64.0f, 37.0f / 64.0f);
					D3DDevice_SetTexture(0, (D3DBaseTexture *)linear);
					sampler_states(0, 2, addresses[i]);
				}
				else
				{
					set_text_registers(row == 4 && (i & 1) ? 37.0f / 256.0f : rate,
						row == 4 && (i & 1) ? 37.0f / 256.0f : rate);
					D3DDevice_SetTexture(0, (D3DBaseTexture *)levels);
					sampler_states(0, row == 4 ? 1 : 2, addresses[i]);
				}
				D3DDevice_SetTextureStageState(0, D3DTSS_BORDERCOLOR, 0x80c04010u);
				glyph(x, 16.0f + 76.0f * (float)row, 64, 64, -8, -5, 0xffffffff);
				if (row == 4)
				{
					/* and the other half of the row: the filter the read does
					   not take linear (so the read must take the right one) */
					D3DDevice_SetTextureStageState(0, D3DTSS_MAGFILTER, i & 1 ? 2 : 1);
					D3DDevice_SetTextureStageState(0, D3DTSS_MINFILTER, i & 1 ? 1 : 2);
					glyph(x + 320.0f, 16.0f + 76.0f * (float)row, 64, 64, -8, -5, 0xffffffff);
				}
			}
		}
		D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
		D3DDevice_SetTexture(0, NULL);
		sampler_states(0, 1);
		unsigned bytes = g_width * g_height * 4;
		port_backend_read_back_buffer(g_read, bytes);
		printf("drawn %d %08lx\n", g_frames + 1, (unsigned long)checksum(g_read, bytes));
		{
			unsigned long apart = 0, kept_out = 0, drawn = 0;
			int most = 0;
			D3DLOCKED_RECT locked;
			D3DSurface_LockRect(g_back, &locked, NULL, 0);
			for (DWORD y = 0; y < g_height; y++)
				for (DWORD x = 0; x < g_width; x++)
				{
					DWORD a = ((DWORD *)((BYTE *)locked.pBits + y * locked.Pitch))[x], b = ((DWORD *)g_read)[y * g_width + x];
					/* the glyphs drawn with the alpha test (rows 1 and 3) */
					if (x >= 20 && x < 312 && (x - 20) % 76 < 64 && ((y >= 92 && y < 156) || (y >= 244 && y < 308)))
					{
						if (b == 0xff000000u)
							kept_out++;
						else
							drawn++;
					}
					if (a == b)
						continue;
					/* the first few where the two paths differ */
					if (apart < 8)
						printf("differs at %lu %lu: the memory %08lx, the backend %08lx\n", (unsigned long)x,
							(unsigned long)y, (unsigned long)a, (unsigned long)b);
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
			TEST_CHECK("pixel", "random texels through the linear and point filters between texels, under the four "
				"address modes, magnified and minified (two levels weighed), with and without the alpha test: the "
				"alpha test keeps some pixels out and lets others through, and the frame the backend drew is the "
				"software path's pixel for pixel (at most a step apart where the host device weighs, "
				"HALO2_PORT_VULKAN_HOST_WEIGHING)",
				(checking && !port_vulkan_weighs() ? most <= 1 : apart == 0) && kept_out > 1000 && drawn > 1000);
		}
		memcpy(g_expected, g_read, bytes);
		D3DResource_Release(levels);
		D3DResource_Release(linear);
		D3DDevice_Swap(0);
		g_frames++;
		printf("frame %d %lu %lu %08lx\n", g_frames, (unsigned long)g_width, (unsigned long)g_height,
			(unsigned long)checksum((unsigned char const *)g_expected, g_width * g_height * 4));
	}

	/* ---- frame 10: the blend. A ground of random bytes (a random linear
	   texture through the point filter, every part written), then over it
	   the same texture through the linear filter off its texel grid (so
	   the source's parts lie between the byte steps), blended under each
	   source factor (the destination's one less the source alpha), each
	   destination factor (the source's the source alpha), each operation
	   with both factors one and with the two alpha factors, the blend
	   colour's factors among them, and the last with red, green and blue
	   written alone; each quad drawn twice, the second over half of the
	   first, so a pixel is blended with what the draw before left. No
	   copy: the frame the backend drew must be the software path's, pixel
	   for pixel ---- */
	{
		static DWORD const factors[15] = { 0, 1, 0x300, 0x301, 0x302, 0x303, 0x304, 0x305, 0x306, 0x307, 0x308,
			0x8001, 0x8002, 0x8003, 0x8004 };
		static DWORD const operations[5] = { 0x8006, 0x8007, 0x8008, 0x800a, 0x800b };
		clear(0xff000000);
		D3DDevice_LoadVertexShaderProgram(game_program, 0);
		D3DDevice_SelectVertexShaderDirect(NULL, 0);
		D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
		D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
		D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
		D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
		D3DDevice_SetRenderState(D3DRS_FOGENABLE, 0);
		D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
		D3DDevice_SetRenderState(D3DRS_BLENDCOLOR, 0x80c04010u);
		stencil_mode(0);
		DWORD seed = 20261215u;
		D3DTexture *random = D3DDevice_CreateTexture2(16, 16, 1, 1, 0, (D3DFORMAT)0x12, D3DRTYPE_TEXTURE);
		{
			D3DLOCKED_RECT locked;
			D3DTexture_LockRect(random, 0, &locked, NULL, 0);
			for (DWORD y = 0; y < 16; y++)
				for (DWORD x = 0; x < 16; x++)
				{
					seed = seed * 1664525u + 1013904223u;
					((DWORD *)((BYTE *)locked.pBits + y * locked.Pitch))[x] = seed;
				}
			D3DTexture_UnlockRect(random, 0);
		}
		plain_program(1, 8);
		D3DDevice_SetTexture(0, (D3DBaseTexture *)random);
		/* the ground: four pixels a texel each way, wrapped */
		sampler_states(0, 1, 1);
		set_text_registers(0.25f, 0.25f);
		glyph(0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 0.0f, 0xffffffff);
		/* the sources: 37/64 of a texel a pixel, the linear filter */
		sampler_states(0, 2, 1);
		set_text_registers(37.0f / 64.0f, 37.0f / 64.0f);
		D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
		for (int n = 0; n < 40; n++)
		{
			DWORD source = 0x302, destination = 0x303, operation = 0x8006;
			if (n < 15)
				source = factors[n];
			else if (n < 30)
				destination = factors[n - 15];
			else if (n < 35)
			{
				source = destination = 1;
				operation = operations[n - 30];
			}
			else
				operation = operations[n - 35];
			D3DDevice_SetRenderState(D3DRS_SRCBLEND, source);
			D3DDevice_SetRenderState(D3DRS_DESTBLEND, destination);
			D3DDevice_SetRenderState(D3DRS_BLENDOP, operation);
			D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, n == 39 ? 0x10101 : 0x1010101);
			float x = 8.0f + 78.0f * (float)(n % 8), y = 8.0f + 78.0f * (float)(n / 8);
			glyph(x, y, 64.0f, 64.0f, (float)(5 * n), (float)(3 * n), 0xffffffff);
			glyph(x + 16.0f, y + 16.0f, 48.0f, 48.0f, (float)(7 * n), (float)(2 * n), 0xffffffff);
		}
		D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
		D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
		D3DDevice_SetTexture(0, NULL);
		sampler_states(0, 1);
		unsigned bytes = g_width * g_height * 4;
		port_backend_read_back_buffer(g_read, bytes);
		printf("drawn %d %08lx\n", g_frames + 1, (unsigned long)checksum(g_read, bytes));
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
					/* the first few where the two paths differ */
					if (apart < 8)
						printf("differs at %lu %lu: the memory %08lx, the backend %08lx\n", (unsigned long)x,
							(unsigned long)y, (unsigned long)a, (unsigned long)b);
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
			/* the host device's blend unit rounds in its own steps: one step
			   apart at most there; none where the shaders blend themselves */
			TEST_CHECK("pixel", "random sources blended over random ground under every blend factor and operation, "
				"the blend colour and a colour write mask among them: the frame the backend drew is the software "
				"path's pixel for pixel where the shaders blend themselves (at most a few steps apart where the host "
				"device blends or weighs)",
				checking && !(port_vulkan_blending_shapes() && port_vulkan_weighs()) ? most <= 4 : apart == 0);
		}
		memcpy(g_expected, g_read, bytes);
		D3DResource_Release(random);
		D3DDevice_Swap(0);
		g_frames++;
		printf("frame %d %lu %lu %08lx\n", g_frames, (unsigned long)g_width, (unsigned long)g_height,
			(unsigned long)checksum((unsigned char const *)g_expected, g_width * g_height * 4));
	}

	/* ---- frame 11 (round 360): every texture format the game's bitmaps
	   are made in (g_texture_hardware_format_table's device formats, swizzled and linear: the
	   alpha alone, the greys, the grey that is the alpha too, alpha above
	   grey, 5-6-5, 1-5-5-5, 4-4-4-4, the words with and without alpha, the
	   three block formats and the palette), each a 16 x 16 texture of
	   random bytes (a random palette), drawn twice: through the point
	   filter four pixels a texel, and through the linear filter off its
	   texel grid, wrapped, so each channel is read alone and weighed. On
	   Vulkan with HALO2_PORT_VULKAN_TEXTURE_BYTES=1 these are the
	   backend's images of bytes, each channel divided by its own divisor
	   (255, 63, 31 or 15) in the shaders. No copy: the
	   frame the backend drew must be the software path's, pixel for
	   pixel ---- */
	{
		static DWORD const formats[22] = { 0x19, 0x00, 0x01, 0x1a, 0x05, 0x02, 0x04, 0x07, 0x06, 0x0c, 0x0e, 0x0f, 0x0b,
			0x1f, 0x13, 0x1b, 0x20, 0x11, 0x10, 0x1d, 0x1e, 0x12 };
		clear(0xff000000);
		D3DDevice_LoadVertexShaderProgram(game_program, 0);
		D3DDevice_SelectVertexShaderDirect(NULL, 0);
		D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
		D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
		D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
		D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
		D3DDevice_SetRenderState(D3DRS_FOGENABLE, 0);
		D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
		stencil_mode(0);
		DWORD seed = 20261216u;
		D3DPalette *palette = D3DDevice_CreatePalette2((D3DPALETTESIZE)3);
		{
			D3DCOLOR *colors = D3DPalette_Lock2(palette, 0);
			for (DWORD i = 0; i < 256; i++)
			{
				seed = seed * 1664525u + 1013904223u;
				colors[i] = seed;
			}
			D3DPalette_Unlock(palette);
		}
		plain_program(1, 8);
		for (int n = 0; n < 22; n++)
		{
			DWORD format = formats[n];
			bool linear = format >= 0x10, block = format == 0x0c || format == 0x0e || format == 0x0f;
			D3DTexture *texture = D3DDevice_CreateTexture2(16, 16, 1, 1, 0, (D3DFORMAT)format, D3DRTYPE_TEXTURE);
			D3DLOCKED_RECT locked;
			D3DTexture_LockRect(texture, 0, &locked, NULL, 0);
			for (DWORD at = 0; at < (DWORD)locked.Pitch * (block ? 4u : 16u); at++)
			{
				seed = seed * 1664525u + 1013904223u;
				((BYTE *)locked.pBits)[at] = (BYTE)(seed >> 24);
			}
			D3DTexture_UnlockRect(texture, 0);
			D3DDevice_SetTexture(0, (D3DBaseTexture *)texture);
			D3DDevice_SetPalette(0, format == 0x0b ? palette : NULL);
			/* a linear texture's coordinates in texels, a swizzled one's
			   in fractions of its size */
			float scale = linear ? 1.0f : 1.0f / 16.0f;
			float x = 8.0f + 78.0f * (float)((2 * n) % 8), y = 8.0f + 78.0f * (float)((2 * n) / 8);
			sampler_states(0, 1, 1);
			set_text_registers(0.25f * scale, 0.25f * scale);
			glyph(x, y, 64.0f, 64.0f, 0.0f, 0.0f, 0xffffffff);
			x = 8.0f + 78.0f * (float)((2 * n + 1) % 8);
			y = 8.0f + 78.0f * (float)((2 * n + 1) / 8);
			sampler_states(0, 2, 1);
			set_text_registers(37.0f / 64.0f * scale, 29.0f / 64.0f * scale);
			glyph(x, y, 64.0f, 64.0f, (float)(5 * n), (float)(3 * n), 0xffffffff);
			D3DDevice_SetTexture(0, NULL);
			D3DDevice_SetPalette(0, NULL);
			D3DResource_Release(texture);
		}
		sampler_states(0, 1);
		unsigned bytes = g_width * g_height * 4;
		port_backend_read_back_buffer(g_read, bytes);
		printf("drawn %d %08lx\n", g_frames + 1, (unsigned long)checksum(g_read, bytes));
		{
			unsigned long apart = 0, lit = 0;
			int most = 0;
			D3DLOCKED_RECT locked;
			D3DSurface_LockRect(g_back, &locked, NULL, 0);
			for (DWORD y = 0; y < g_height; y++)
				for (DWORD x = 0; x < g_width; x++)
				{
					DWORD a = ((DWORD *)((BYTE *)locked.pBits + y * locked.Pitch))[x], b = ((DWORD *)g_read)[y * g_width + x];
					if ((b & 0xffffffu) != 0)
						lit++;
					if (a == b)
						continue;
					/* the first few where the two paths differ */
					if (apart < 8)
						printf("differs at %lu %lu: the memory %08lx, the backend %08lx\n", (unsigned long)x,
							(unsigned long)y, (unsigned long)a, (unsigned long)b);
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
			TEST_CHECK("pixel", "random texels in each of the game's texture formats (swizzled and linear, the blocks and "
				"the palette among them) through the point and the linear filter: the quads are drawn, and the frame the "
				"backend drew is the software path's pixel for pixel (at most a step apart where the host device "
				"weighs, HALO2_PORT_VULKAN_HOST_WEIGHING)",
				(checking && !port_vulkan_weighs() ? most <= 1 : apart == 0) && lit > 44u * 64u * 60u);
		}
		memcpy(g_expected, g_read, bytes);
		D3DResource_Release(palette);
		D3DDevice_Swap(0);
		g_frames++;
		printf("frame %d %lu %lu %08lx\n", g_frames, (unsigned long)g_width, (unsigned long)g_height,
			(unsigned long)checksum((unsigned char const *)g_expected, g_width * g_height * 4));
	}

	/* ---- the totals ---- */
	{
		unsigned long counts[8];
		port_backend_counts(counts);
		/* where the host device blends, frame 10's blends are a few steps
		   apart (its blend unit rounds in its own steps) */
		TEST_CHECK("pixel", "with the check, every presented frame's image was compared with the memory: none differed "
			"by more than one step in a byte (but frame 10 where the host device blends)",
			counts[6] == (checking ? (unsigned long)g_frames : 0) &&
			counts[7] <= (checking && !port_vulkan_blending_shapes() ? 1u : 0u));
		{
			/* the backend's pixel stage: with the backend on every draw
			   through the pixel stage is the backend's, none left to the
			   software path: since round 346 the shadow map's quad (round
			   344, and since round 353 its second drawing) and the light
			   passes' casters (rounds 345 and 346), whose
			   colour target lies over their depth buffer with the colour
			   writes off, are drawn in the depth buffer's pass alone (as are
			   the visibility tests' three draws, which write no colour
			   either), and the eight reads of the depth texture are the
			   backend's, its
			   shaders comparing each texel; only
			   frame 5's off-grid glyphs one step apart,
			   and those only where the host device blends (none where the
			   shaders blend themselves) */
			unsigned long c[PORT_VULKAN_PIXEL_COUNTS];
			unsigned long blending = port_vulkan_blending_shapes();
			port_vulkan_pixel_counts(c);
			TEST_CHECK("pixel", drawing ? "the backend drew every draw through the pixel stage (textures, programs, "
				"blends, the alpha, depth and stencil tests, 1/w, the shadow compare), leaving none to the software path; "
				"the twelve draws that write no colour in the depth buffer's pass alone: the shadow map's two quads and the "
				"light passes' seven caster draws (their colour target over their depth buffer) and the visibility "
				"tests' three (two of these are the software path's where the card does not count exactly)" :
				"without the backend no draw goes through its pixel stage",
				drawing ? c[0] > 50 && c[1] + c[2] + c[3] + c[4] + c[5] == (counting ? 0u : 2u) &&
					c[30] == (counting ? 12u : 10u) : c[0] == 0 && c[30] == 0);
			TEST_CHECK("pixel", "with the check, the frames one step apart in more than a few pixels: frame 5's alone "
				"where the host device blends, none where the shaders blend themselves (and weigh: some where the "
				"host device weighs); no depth buffer a depth step apart (the test's depths come out exact)",
				(checking && !port_vulkan_weighs() ? c[14] <= 4 : c[14] == (checking && !blending ? 1u : 0u)) &&
					c[15] == 0);
			printf("backend pixel stage: %lu draws (%lu in the depth buffer's pass alone), %lu left to the software "
				"path, %lu texture images, %lu uploads, %lu samplers, %lu pipelines; checked pixels one step apart %lu, "
				"two to four %lu, more %lu\n", c[0], c[30], c[1] + c[2] + c[3] + c[4] + c[5], c[6], c[7], c[8], c[9],
				c[11], c[12], c[13]);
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
	test_window_line();
	/* round 355: the shapes with the early depth test (frame 6's draws
	   on w, less or equal and equal, among them), for test.py */
	printf("early depth shapes %lu\n", port_vulkan_depth_reading_shapes());
	/* round 357: the textures' compares the memory's epoch left out; with
	   its check, those it would leave out and of them with a change (a
	   texture the rule would draw from old bytes), for test.py */
	{
		unsigned long long epochs[4] = {0, 0, 0, 0};
		port_vulkan_texture_epoch_counts(epochs);
		printf("texture epochs %llu %llu %llu %llu\n", epochs[0], epochs[1], epochs[2], epochs[3]);
	}
	/* round 359: the triangles' levels of detail on the flat stages alone,
	   the stages worked out at each pixel among them, of those with the
	   logarithm for the count; with the check, compared and different, for
	   test.py */
	{
		unsigned long long flat[5] = {0, 0, 0, 0, 0};
		port_vulkan_flat_lod_counts(flat);
		printf("flat lods %llu %llu %llu %llu %llu\n", flat[0], flat[1], flat[2], flat[3], flat[4]);
	}
	/* round 367: the record's planes for the stages read alone: made,
	   stages made, stages left out, handed to lane 2's call; with the
	   check, compared and different, for test.py */
	{
		unsigned long long counts[6] = {0, 0, 0, 0, 0, 0};
		port_vulkan_record_plane_counts(counts);
		printf("record planes %llu %llu %llu %llu %llu %llu\n", counts[0], counts[1], counts[2], counts[3],
			counts[4], counts[5]);
	}
	/* round 369: the swizzled targets' copies into rows made in the
	   software path's queue, and the frame file's frames copied there, for
	   test.py */
	{
		unsigned long counts[4] = {0, 0, 0, 0};
		port_queued_copy_counts(counts);
		printf("queued copies %lu %lu %lu %lu\n", counts[0], counts[1], counts[2], counts[3]);
	}
	/* round 370: the locks and busy tests that waited for their memory's
	   queued draws alone, with the check compared and different, for
	   test.py */
	{
		unsigned long counts[3] = {0, 0, 0};
		port_resource_wait_counts(counts);
		printf("resource waits %lu %lu %lu\n", counts[0], counts[1], counts[2]);
	}
	/* round 368: the triangles' corners and records written in one pass,
	   one number at a time, with the check compared and different, for
	   test.py */
	{
		unsigned long long counts[4] = {0, 0, 0, 0};
		port_vulkan_record_wide_counts(counts);
		printf("record wide %llu %llu %llu %llu\n", counts[0], counts[1], counts[2], counts[3]);
		{
			unsigned long places[5];
			port_target_places_counts(places);
			printf("places %lu %lu %lu %lu %lu\n", places[0], places[1], places[2], places[3], places[4]);
			/* round 373: the shapes kept from run to run, for test.py's
			   run_shapes_test */
			port_vulkan_shapes_counts(places);
			printf("shapes %lu %lu %lu %lu %lu\n", places[0], places[1], places[2], places[3], places[4]);
		}
	}
	/* round 360: the textures' images of bytes: made of bytes, of four
	   floats, fillings of bytes, made again of floats, for test.py */
	{
		unsigned long long counts[4] = {0, 0, 0, 0};
		port_vulkan_texture_byte_counts(counts);
		printf("texture bytes %llu %llu %llu %llu\n", counts[0], counts[1], counts[2], counts[3]);
		/* round 372: images of fours made, their fillings */
		port_vulkan_texture_four_counts(counts);
		printf("texture fours %llu %llu\n", counts[0], counts[1]);
	}
	/* round 364: the texture table's entries found through its hint, the
	   table's searches, and with the hint's check the hints compared with
	   the search and those different, for test.py */
	{
		unsigned long long counts[4] = {0, 0, 0, 0};
		port_vulkan_texture_hint_counts(counts);
		printf("texture hints %llu %llu %llu %llu\n", counts[0], counts[1], counts[2], counts[3]);
	}
	/* round 365: the pixel stage's descriptor sets made, kept sets taken
	   again and pools reset, for test.py */
	{
		unsigned long long counts[3] = {0, 0, 0};
		port_vulkan_set_counts(counts);
		printf("descriptor sets %llu %llu %llu\n", counts[0], counts[1], counts[2]);
		port_vulkan_state_counts(counts);
		printf("state commands %llu %llu\n", counts[0], counts[1]);
	}
	/* round 360: the shaders read the triangle's flat numbers from their
	   subgroup's first lane (1) or each lane's own (0), for test.py; round
	   361: and the subgroup's lanes then (0 where they do not) */
	printf("first lane %d %lu\n", port_vulkan_first_lane(), port_vulkan_subgroup_lanes());
	printf("done %d failures\n", test_failures);
	return test_end();
}
