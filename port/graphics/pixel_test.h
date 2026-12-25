/* port/graphics/pixel_test.h: what pixel_test.cpp's parts share: the test's own copy of the frame, and drawing the way
   the game draws its text, its flat quads and its stencil marks. */
#ifndef PORT_GRAPHICS_PIXEL_TEST_H
#define PORT_GRAPHICS_PIXEL_TEST_H

#include "test_drawing.h"
#include "game_program.h"   /* g_vertex_shader_builtin_code's words as game_program (test.py) */

static void *g_device;
static D3DSurface *g_back;
static D3DSurface *g_depth;
/* the stages' frame's swizzled target read as a texture, kept past the frame's present so that the check compares the
   backend's image of it with the memory there */
static D3DTexture *g_swizzled_read;
static DWORD const g_width = 640, g_height = 480;
static DWORD *g_expected;
static unsigned char *g_read;
static int g_frames;
/* the backend draws, and is held against the software path; what a card may lack: the exact count of a visibility
   test's pixels, and compute shaders (the software path and the memory stand in) */
static bool g_drawing, g_checking, g_counting, g_computing;
static D3DPIXELSHADERDEF g_program;   /* filled again for each draw, as the game fills g_render_pixel_shader_definition */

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

/* The lighter way of shading (HALO2_PORT_VULKAN_LIGHT=1) weighs, filters and blends by the card's own units: a channel may
   lie so many steps beside the exact one, and a few pixels at an edge further */
#define LIGHT_STEPS 8
#define LIGHT_PIXELS 64

static bool light_way(void)
{
	char const *light = getenv("HALO2_PORT_VULKAN_LIGHT");
	return light && *light == '1';
}

/* whether a channel of this pixel lies more than LIGHT_STEPS beside the expected one */
static bool far_from_expected(DWORD read, DWORD expected)
{
	for (int shift = 0; shift < 32; shift += 8)
	{
		int apart = (int)(read >> shift & 0xff) - (int)(expected >> shift & 0xff);
		if (apart > LIGHT_STEPS || apart < -LIGHT_STEPS)
			return true;
	}
	return false;
}

/* What was drawn is then what the next check expects there, so that a fault fails the check it belongs to and no other */
static bool nearly_expected(void)
{
	DWORD const *read = (DWORD const *)g_read;
	DWORD far = 0, first = 0;
	for (DWORD i = 0; i < g_width * g_height; i++)
		if (far_from_expected(read[i], g_expected[i]) && !far++)
			first = i;
	if (far)
		printf("note the lighter way: %lu pixels more than %d steps off, the first at %lu, %lu: %08lx, expected %08lx\n",
			(unsigned long)far, LIGHT_STEPS, (unsigned long)(first % g_width), (unsigned long)(first / g_width),
			(unsigned long)read[first], (unsigned long)g_expected[first]);
	memcpy(g_expected, g_read, g_width * g_height * 4);
	return far <= LIGHT_PIXELS;
}

static bool backend_holds_expected(void)
{
	unsigned bytes = g_width * g_height * 4;
	if (port_backend_read_back_buffer(g_read, bytes) != bytes)
		return false;
	return light_way() ? nearly_expected() : memcmp(g_read, g_expected, bytes) == 0;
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

/* whether the backend holds the test's copy; where it does not, the first pixel is told under this name */
static bool drawn_as_expected(char const *what)
{
	bool same = backend_holds_expected();
	if (!same)
		show_difference(what);
	return same;
}

static DWORD read_pixel(long x, long y)
{
	return ((DWORD const *)g_read)[y * g_width + x];
}

/* what the backend drew, read back, and its checksum before the present */
static void read_frame(void)
{
	unsigned bytes = g_width * g_height * 4;
	port_backend_read_back_buffer(g_read, bytes);
	printf("drawn %d %08lx\n", g_frames + 1, (unsigned long)checksum(g_read, bytes));
}

/* the frame read back against the memory, through a lock: how many pixels are apart, the first few of them told, and
   by how much at most in a byte */
static unsigned long frame_apart(int *most)
{
	unsigned long apart = 0;
	D3DLOCKED_RECT locked;
	*most = 0;
	D3DSurface_LockRect(g_back, &locked, NULL, 0);
	for (DWORD y = 0; y < g_height; y++)
		for (DWORD x = 0; x < g_width; x++)
		{
			DWORD a = ((DWORD *)((BYTE *)locked.pBits + y * locked.Pitch))[x], b = read_pixel(x, y);
			if (a == b)
				continue;
			if (apart < 8)
				printf("differs at %lu %lu: the memory %08lx, the backend %08lx\n", (unsigned long)x, (unsigned long)y,
					(unsigned long)a, (unsigned long)b);
			apart++;
			for (int shift = 0; shift < 32; shift += 8)
			{
				int d = (int)((a >> shift) & 0xff) - (int)((b >> shift) & 0xff);
				if (d < 0)
					d = -d;
				if (d > *most)
					*most = d;
			}
		}
	D3DSurface_UnlockRect(g_back);
	printf("apart %d %lu pixels, by at most %d\n", g_frames + 1, apart, *most);
	return apart;
}

/* the frame shown, and the test's copy of it told (test.py holds the frame file against that) */
static void present(void)
{
	D3DDevice_Swap(0);
	g_frames++;
	printf("frame %d %lu %lu %08lx\n", g_frames, (unsigned long)g_width, (unsigned long)g_height,
		(unsigned long)checksum((unsigned char const *)g_expected, g_width * g_height * 4));
}

/* ---- what the game does ---- */

static void clear(DWORD color)
{
	set_viewport(0, 0, g_width, g_height);
	D3DDevice_Clear(0, NULL, 0xf0, color, 1.0f, 0);
	expect_rectangle(0, 0, g_width, g_height, 0xffffffffu, color);
}

/* render_view_set_constants's window registers (-86 and -85) and interface_quad_set_material's for a 640 x 480 window
   with no offset: the transform rows at 81 (place to -1 .. 1 with the half-pixel taken back), register 85 the texture
   coordinates' scale (1 for a linear texture, one over the size for a swizzled one), and the six at 86 (material +0x48
   to +0x54, the three choices of +8, +9, +10, the coordinate offsets, +0x28 to +0x3c) as the loading text has them */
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

/* interface_quad_draw_corners: one glyph's quad, a fan of four corners going round clockwise on the screen
   (text_draw_glyph_quad's order) */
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

/* interface_quad_set_material's states for the text (not preserved), with render_state_set_blend_mode's blend mode 0 */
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

/* interface_quad_set_material's sampler states on a stage: the address modes 3 (not wrapped), the filters 2 (linear)
   or 1 (point, material +0x96) */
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

/* interface_quad_set_material's pixel program for a material with a texture on stage 0 only and the colours given
   (pack_color4f's words): stage 0 multiplies T0 by C0 and T1 by C1, stage 1 T2 by its C0 and T0 by the vertex colour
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

/* a program whose result is one register's colour and alpha (the final combiner's D and G, no general stage): T0 (8)
   or V0 (4) */
static void plain_program(DWORD texture_modes, DWORD reg)
{
	memset(&g_program, 0, sizeof(g_program));
	g_program.PSTextureModes = texture_modes;
	g_program.PSCombinerCount = 0x11100;
	g_program.PSFinalCombinerInputsABCD = reg;
	g_program.PSFinalCombinerInputsEFG = (0x10 | reg) << 8;
	D3DDevice_SetPixelShaderProgram(&g_program);
}

/* the font: 256 x 256 (font_render_cache_initialize: bitmap format 9, flags 0x810, so linear:
   g_texture_hardware_format_table[1][9] = 0x1d), filled by font_render_cache_add_character's rule: the glyph's
   rectangle and one texel around it set to 0x0fff, then the glyph's own words */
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

/* a 10 x 12 glyph: a frame with a bar (opaque white) inside transparent white */
static WORD g_glyph[12 * 10];
static bool glyph_opaque(long x, long y)
{
	return x == 0 || x == 9 || y == 0 || y == 11 || y == 6;
}

static DWORD clamp_byte(long value)
{
	return value < 0 ? 0 : value > 255 ? 255 : (DWORD)value;
}

/* a corner before the division: the place that lands on x, y in the window at that w */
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

/* the quads of the stages' frame (pixel_test_stages.h): a colour and stage 0's first texture coordinate at the left
   and at the right edge, each edge at its own w */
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

/* a flat quad whose four texture coordinate sets are the same at every corner (registers 8, 10, 11 and 12, which that
   frame's program sends to the four texture outputs) */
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

/* a cube map's texel as the test fills it: the face in the red, the column in the green, the row in the blue */
static DWORD cube_texel(DWORD face, DWORD x, DWORD y)
{
	return 0xff000000u | ((face * 40 + 20) << 16) | ((x * 60 + 10) << 8) | (y * 60 + 10);
}

/* a volume's texel as the test fills it: the column in the red, the row in the green, the slice in the blue, steps of
   60 so two neighbours weighed by a half are a whole byte */
static DWORD volume_texel(DWORD x, DWORD y, DWORD z)
{
	return 0xff000000u | ((x * 60 + 10) << 16) | ((y * 60 + 10) << 8) | (z * 60 + 10);
}

/* the texel that address mode 1 (wrap) or 2 (mirror) makes of one below 0 on an axis of so many texels: as many whole
   turns of the pattern further on */
static DWORD place_below_nought(DWORD mode, int texel, int texels)
{
	int const turn = (int)mode * texels;
	while (texel < 0)
		texel += turn;
	return (DWORD)(texel < texels ? texel : turn - 1 - texel);
}

/* a cube map with levels as the test fills it, each level of each face in one colour: the face in the red, the level
   in the green (falling) and in the blue (rising), so two levels weighed give a colour between */
static DWORD level_texel(DWORD face, DWORD level)
{
	return 0xff000000u | ((face * 40 + 20) << 16) | ((0xc0 - level * 0x20) << 8) | (0x20 + level * 0x20);
}

/* a quad whose four texture coordinate sets are one at its left edge and another at its right, each edge at its own w
   (registers 8, 10, 11 and 12, as coordinate_quad) */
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

/* runs of levels along a row of pixels from x: each run's length and the colour expected in it */
struct level_run { long length; DWORD color; };
static void expect_runs(long x, long y0, long y1, struct level_run const *runs, int count)
{
	for (int i = 0; i < count; i++)
	{
		expect_rectangle(x, y0, x + runs[i].length, y1, 0xffffffffu, runs[i].color);
		x += runs[i].length;
	}
}

#endif
