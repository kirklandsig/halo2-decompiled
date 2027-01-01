/* port/graphics/pixel_test.h supplies the frame checks and drawing helpers shared by the pixel tests.
   Start with drawn_as_expected to see how the test compares a frame with its own copy.
   Start with set_text_registers to see how it draws text and flat quads as the game does.
   The rest includes stencil modes, texture coordinates and expected texels for cube maps and volumes. */
#ifndef PORT_GRAPHICS_PIXEL_TEST_H
#define PORT_GRAPHICS_PIXEL_TEST_H

#include "test_drawing.h"
#include "graphics_pixel.h"
#include "game_program.h"   /* g_vertex_shader_builtin_code's words as game_program (test.py) */

/* the numbers the device's calls take and the place of a backend count */
enum
{
	/* Device formats shared by the font, palette, block and random texture tests. */
	LINEAR_A4R4G4B4 = 0x1d, FORMAT_P8 = 0x0b, FORMAT_DXT1 = 0x0c,
	/* D3DRS_COLORWRITEENABLE has one bit per byte. Blue shares the stencil byte when depth is read as color. */
	WRITE_COLORS = 0x10101, WRITE_BLUE = 1,
	/* port_backend_counts's place for the images copied back to the memory */
	COPIES_BACK = 4
};
/* the depth word where the depth was cleared to 1.0 and the stencil to 0 */
#define CLEARED_DEPTH 0xffffff00u

static void *g_device;
static D3DSurface *g_back;
static D3DSurface *g_depth;
/* the swizzled target the stages' frame reads as a texture; kept until after that frame's present, at which the check
   compares the backend's image of it with the memory */
static D3DTexture *g_swizzled_read;
static DWORD const g_width = 640, g_height = 480;
static DWORD *g_expected;             /* the test's own copy: what each pixel of the frame must be */
static unsigned char *g_read;         /* the frame as it was last read back from the backend */
static int g_frames;                  /* presented so far */
static int g_last_frame_a_step_apart; /* last frame one step from memory in more than a few pixels, or 0 */
static bool g_drawing;                /* the backend draws */
static bool g_checking;               /* and each presented frame is compared with the software path's */
/* what a card may lack, where the software path or the memory stands in: the exact count of a visibility test's
   pixels, and compute shaders */
static bool g_counting, g_computing;
/* the pixel program the test prepares as the game fills g_render_pixel_shader_definition.
   The device copies it when set. Several draws can use that copy. */
static D3DPIXELSHADERDEF g_program;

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

/* The lighter way of shading (HALO2_PORT_VULKAN_LIGHT=1) weighs, filters and blends by the card's own units: a
   channel may be LIGHT_STEPS beside the exact one, and at most LIGHT_PIXELS pixels further */
#define LIGHT_STEPS 8
#define LIGHT_PIXELS 64

static bool light_asked_for(void)
{
	char const *light = getenv("HALO2_PORT_VULKAN_LIGHT");
	return g_drawing && light && *light == '1';
}

/* Return true if each channel is within the allowed steps, normally one for blending or filtering. */
static inline __attribute__((always_inline)) bool words_near(DWORD read, DWORD expected, int steps = 1)
{
	for (int shift = 0; shift < 32; shift += 8)
	{
		int apart = (int)(read >> shift & 0xff) - (int)(expected >> shift & 0xff);
		if (apart > steps || apart < -steps)
			return false;
	}
	return true;
}

/* Compare g_read with the test's copy for the lighter way of shading.
   Return true if at most LIGHT_PIXELS pixels differ by more than LIGHT_STEPS in any channel.
   Replace the copy with what was drawn even if the check fails, so a fault fails only its own check. */
static bool nearly_expected(void)
{
	DWORD const *read = (DWORD const *)g_read;
	DWORD far = 0, first = 0;
	for (DWORD i = 0; i < g_width * g_height; i++)
		if (!words_near(read[i], g_expected[i], LIGHT_STEPS))
		{
			if (far == 0)
				first = i;
			far++;
		}
	if (far)
		printf("note the lighter way: %lu pixels more than %d steps off, the first at %lu, %lu: %08lx, expected %08lx\n",
			(unsigned long)far, LIGHT_STEPS, (unsigned long)(first % g_width), (unsigned long)(first / g_width),
			(unsigned long)read[first], (unsigned long)g_expected[first]);
	memcpy(g_expected, g_read, g_width * g_height * 4);
	return far <= LIGHT_PIXELS;
}

/* Report the first mismatched pixel in the frame already read into g_read. */
static void show_difference(char const *what)
{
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

/* Return true if the frame matches the test's copy. For an exact comparison, report the first mismatch if named.
   The lighter path reports its own differences and replaces the copy with the frame it read. */
static bool drawn_as_expected(char const *what = NULL)
{
	unsigned const bytes = g_width * g_height * 4;
	if (port_backend_read_back_buffer(g_read, bytes) != bytes)
		return false;
	if (light_asked_for())
		return nearly_expected();
	if (memcmp(g_read, g_expected, bytes) == 0)
		return true;
	if (what)
		show_difference(what);
	return false;
}

/* Read the 24-bit depth and low stencil byte together from a full frame of depth words. */
static inline __attribute__((always_inline)) DWORD depth_buffer_word(unsigned char const *words, long x, long y)
{
	return ((DWORD const *)words)[(size_t)y * g_width + x];
}

/* Pass the bit patterns of the constant and slope-dependent depth offsets as render states. */
static void set_depth_offset(float offset, float slope)
{
	DWORD offset_word, slope_word;
	memcpy(&offset_word, &offset, sizeof(offset_word));
	memcpy(&slope_word, &slope, sizeof(slope_word));
	D3DDevice_SetRenderState(D3DRS_POLYGONOFFSETZOFFSET, offset_word);
	D3DDevice_SetRenderState(D3DRS_POLYGONOFFSETZSLOPESCALE, slope_word);
}

/* Read from the last copy in g_read without asking the device for a new one. */
static DWORD read_pixel(long x, long y)
{
	return ((DWORD const *)g_read)[y * g_width + x];
}

/* Read back what the backend drew, for a frame the test has no copy of, and print its checksum for frame_tests.py. */
static void read_frame(void)
{
	unsigned bytes = g_width * g_height * 4;
	port_backend_read_back_buffer(g_read, bytes);
	printf("drawn %d %08lx\n", g_frames + 1, (unsigned long)checksum(g_read, bytes));
}

/* A row's words in a locked surface or texture. Padding may follow the last pixel. */
static inline __attribute__((always_inline)) DWORD const *locked_row(D3DLOCKED_RECT const &locked, long y)
{
	return (DWORD const *)((BYTE const *)locked.pBits + y * locked.Pitch);
}

/* how many pixels of the frame read back (read_frame) differ from the memory, as a lock gives it, and by how much at
   most in a byte; the first eight are told */
static unsigned long frame_apart(int *most)
{
	unsigned long apart = 0;
	D3DLOCKED_RECT locked;
	*most = 0;
	D3DSurface_LockRect(g_back, &locked, NULL, 0);
	for (DWORD y = 0; y < g_height; y++)
		for (DWORD x = 0; x < g_width; x++)
		{
			DWORD const kept = locked_row(locked, y)[x], drawn = read_pixel(x, y);
			if (kept == drawn)
				continue;
			if (apart < 8)
				printf("differs at %lu %lu: the memory %08lx, the backend %08lx\n", (unsigned long)x, (unsigned long)y,
					(unsigned long)kept, (unsigned long)drawn);
			apart++;
			for (int shift = 0; shift < 32; shift += 8)
			{
				int difference = (int)((kept >> shift) & 0xff) - (int)((drawn >> shift) & 0xff);
				if (difference < 0)
					difference = -difference;
				if (difference > *most)
					*most = difference;
			}
		}
	D3DSurface_UnlockRect(g_back);
	printf("apart %d %lu pixels, by at most %d\n", g_frames + 1, apart, *most);
	return apart;
}

/* The 64-bit corner test compares every byte, including frames without
   a reference picture and pixels the lighter path may round differently. */
#ifdef PORT_TEST_CORNERS
extern "C" unsigned long fwrite(const void *, unsigned long, unsigned long, void *);
static void save_picture(void)
{
	unsigned const bytes = g_width * g_height * 4;
	char const *path = getenv("PIXEL_TEST_PICTURES");
	if (!path || !*path)
	{
		if (!g_frames)
			TEST_CHECK("pixel", "PIXEL_TEST_PICTURES must name the file for the pictures", false);
		return;
	}
	void *file = fopen(path, g_frames ? "ab" : "wb");
	TEST_CHECK("pixel", "save the complete back buffer", file &&
		port_backend_read_back_buffer(g_read, bytes) == bytes && fwrite(g_read, 1, bytes, file) == bytes);
	if (file)
		fclose(file);
}
#endif

/* Present the frame and count it. If the check found it one step from the memory in more than a few pixels, keep its
   number in g_last_frame_a_step_apart. */
static void end_frame(void)
{
	static unsigned long before;
	unsigned long counts[PORT_VULKAN_PIXEL_COUNTS];
#ifdef PORT_TEST_CORNERS
	save_picture();
#endif
	D3DDevice_Swap(0);
	g_frames++;
	port_vulkan_pixel_counts(counts);
	if (counts[PORT_VKP_FRAMES_ONE_STEP] != before)
		g_last_frame_a_step_apart = g_frames;
	before = counts[PORT_VKP_FRAMES_ONE_STEP];
}

/* Present the frame and print the checksum of the test's copy, which frame_tests.py compares with the frame file. */
static void present(void)
{
	end_frame();
	printf("frame %d %lu %lu %08lx\n", g_frames, (unsigned long)g_width, (unsigned long)g_height,
		(unsigned long)checksum((unsigned char const *)g_expected, g_width * g_height * 4));
}

/* ---- what the game does ---- */

static void clear(DWORD color)
{
	set_viewport(0, 0, g_width, g_height);
	D3DDevice_Clear(0, NULL, CLEAR_COLOR, color, 1.0f, 0);
	expect_rectangle(0, 0, g_width, g_height, 0xffffffffu, color);
}

/* Set the vertex constants that the game has for its loading text, for a 640 x 480 window. scale_u and scale_v scale
   the texture coordinates. In the game two functions set them. render_view_set_constants sets the window's scale
   and its center (-86 and -85). interface_quad_set_material sets five from 81: four rows that take pixels to -1 .. 1,
   less the half pixel that the window's center adds again, and the scale of the texture coordinates (1 for a linear
   texture, one over the size for a swizzled one); and six from 86: a pair of weights for each of three stages, and the
   shader's own scale, with every offset 0 */
static void set_text_registers(float scale_u, float scale_v)
{
	set_window_constants(g_width, g_height, DEPTH_STEPS);
	float inverse_x = 1.0f / (float)g_width, inverse_y = 1.0f / (float)g_height;
	float transform[20] = {};
	transform[0] = inverse_x * 2.0f;
	transform[3] = 0.0f - (inverse_x + 1.0f);
	transform[5] = inverse_y * -2.0f;
	transform[7] = inverse_y + 0.0f + 1.0f;
	transform[11] = 0.5f;
	transform[15] = 1.0f;
	transform[16] = scale_u;
	transform[17] = scale_v;
	transform[19] = 1.0f;
	float constants[24] = {};
	constants[5] = 1.0f;
	constants[7] = 1.0f;
	constants[9] = 1.0f;
	constants[16] = 1.0f;
	constants[17] = 1.0f;
	D3DDevice_SetVertexShaderConstant(81, transform, 5);
	D3DDevice_SetVertexShaderConstant(86, constants, 6);
}

/* Draws a glyph at (x, y) from texture coordinates (u, v). The four-corner fan
   follows text_draw_glyph_quad's clockwise order unless the caller reverses it. */
static void glyph(float x, float y, float width, float height, float u, float v, DWORD color, bool clockwise = true)
{
	enum { GLYPH_UV_INPUT = 3 };
	float xs[4] = { x, x + width, x + width, x };
	float ys[4] = { y, y, y + height, y + height };
	float us[4] = { u, u + width, u + width, u };
	float vs[4] = { v, v, v + height, v + height };
	D3DDevice::Begin(D3DPT_TRIANGLEFAN);
	for (int k = 0; k < 4; k++)
	{
		int i = clockwise ? k : 3 - k;
		D3DDevice_SetVertexDataColor(TEST_COLOR_INPUT, color);
		D3DDevice_SetVertexData2f(GLYPH_UV_INPUT, us[i], vs[i]);
		D3DDevice_SetVertexData2f(D3DVSDE_POSITION, xs[i], ys[i]);
	}
	D3DDevice::End();
}

/* a solid quad in one color (the texture coordinates unused) */
static void solid(float x0, float y0, float x1, float y1, DWORD color, bool clockwise = true)
{
	glyph(x0, y0, x1 - x0, y1 - y0, 0.0f, 0.0f, color, clockwise);
}

/* interface_quad_set_material's states for the text, with those of render_state_set_blend_mode's mode 0 */
static void text_states(void)
{
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_COLORS);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ZBIAS, 0);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, D3DCULL_CCW);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
	D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
	D3DDevice_SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
}

/* Set the sampler states for one stage as interface_quad_set_material does.
   Use the same filter (D3DTEXF_) for magnification, minification and mip levels.
   Use the same address mode (D3DTADDRESS_) for U and V. Leave W unchanged. */
static void sampler_states(DWORD stage, DWORD filter, DWORD address = D3DTADDRESS_CLAMP)
{
	set_sampler_states(stage, filter, 0, filter, address, address);
}

/* Select R0 for both the final color (D) and alpha (G). */
static inline __attribute__((always_inline)) void set_final_r0(void)
{
	g_program.PSFinalCombinerInputsABCD = R0;
	g_program.PSFinalCombinerInputsEFG = FINAL_ALPHA_FROM_R0;
}

/* interface_quad_set_material's pixel program for a bitmap on stage 0 alone, in the color COLOR0 (pack_color4f's
   word). The first general stage multiplies texel 0 by COLOR0, the second that by the vertex color; the final
   combiner gives the product. The other two bitmaps' colors stay white, as the game leaves them */
static void text_program(DWORD color0)
{
	memset(&g_program, 0, sizeof(g_program));
	g_program.PSTextureModes = MODE_FLAT;
	g_program.PSConstant0[0] = color0;
	g_program.PSConstant1[0] = 0xffffffffu;
	g_program.PSConstant0[1] = 0xffffffffu;
	enum { FIRST_OUTPUTS = (T0 << 4) | T1, SECOND_OUTPUTS = (T2 << 4) | R0 };
	g_program.PSRGBOutputs[0] = FIRST_OUTPUTS;
	g_program.PSAlphaOutputs[0] = FIRST_OUTPUTS;
	g_program.PSRGBInputs[0] = combiner_inputs(T0, C0, T1, C1);
	g_program.PSAlphaInputs[0] = combiner_inputs(T0 | ALPHA_INPUT, C0 | ALPHA_INPUT, T1 | ALPHA_INPUT, C1 | ALPHA_INPUT);
	g_program.PSRGBInputs[1] = combiner_inputs(T2, C0, T0, V0);
	g_program.PSRGBOutputs[1] = SECOND_OUTPUTS;
	g_program.PSAlphaInputs[1] = combiner_inputs(T2 | ALPHA_INPUT, C0 | ALPHA_INPUT, T0 | ALPHA_INPUT, V0 | ALPHA_INPUT);
	g_program.PSAlphaOutputs[1] = SECOND_OUTPUTS;
	g_program.PSCombinerCount = COMBINER_FLAGS | 2;
	set_final_r0();
	D3DDevice_SetPixelShaderProgram(&g_program);
}

/* a program that shows one register as it is, color and alpha: T0 or V0. It has no general
   stage, only the final combiner's D and G */
static void plain_program(DWORD texture_modes, DWORD reg)
{
	show_register(&g_program, texture_modes, reg);
}

/* the font's texture, as font_render_cache_initialize makes it: 256 x 256, linear, four bits a channel (0x1d) */
static D3DTexture *g_font;
static D3DLOCKED_RECT g_font_lock;

/* writes a glyph as font_render_cache_add_character does: its rectangle and one texel around it become white without
   alpha (0x0fff), but for the texture's last row and column; then come the glyph's own words */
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

/* Send one corner with its color. It is given before the division by w, and lands on x, y in the window after it. */
static void corner(float x, float y, float w, DWORD color)
{
	set_colored_window_vertex(x, y, 0.0f, w, color);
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

/* the quads of the stages' frame (pixel_test_stages.h): a color and stage 0's first texture coordinate at the left
   and at the right edge, each edge at its own w */
static void slanted_quad(float x0, float y0, float x1, float y1, float w_left, float w_right, DWORD color_left,
	DWORD color_right, float u_left, float u_right)
{
	D3DDevice_Begin(D3DPT_QUADLIST);
	D3DDevice_SetVertexData4f(textures_program[0].from, u_left, 0.5f, 0.0f, 1.0f);
	corner(x0, y0, w_left, color_left);
	D3DDevice_SetVertexData4f(textures_program[0].from, u_right, 0.5f, 0.0f, 1.0f);
	corner(x1, y0, w_right, color_right);
	corner(x1, y1, w_right, color_right);
	D3DDevice_SetVertexData4f(textures_program[0].from, u_left, 0.5f, 0.0f, 1.0f);
	corner(x0, y1, w_left, color_left);
	D3DDevice_End();
}

/* Send one coordinate set to each of the four inputs used by textures_program. */
static inline __attribute__((always_inline)) void set_texture_coordinates(float const sets[4][4])
{
	for (int i = 0; i < 4; i++)
		D3DDevice_SetVertexData4f(textures_program[i].from, sets[i][0], sets[i][1], sets[i][2], sets[i][3]);
}

/* a flat quad whose four texture coordinate sets are the same at every corner (registers 8, 10, 11 and 12, which the
   stages' frame's program sends to the four texture outputs) */
static void coordinate_quad(float x0, float y0, float x1, float y1, float const sets[4][4])
{
	set_texture_coordinates(sets);
	quad(x0, y0, x1, y1, 1000.0f, 1000.0f, 0xffffffff);
}

/* render_state_set_stencil_mode's modes (e_render_stencil_mode): 0 off; 1 and 2 write 0 and 255 wherever they draw;
   the others draw only where bit 0 is clear (3), where it is set (4), where it is clear, setting bit 1 (5), and where
   bits 0 and 1 are clear (6) */
static void stencil_mode(int mode)
{
	if (mode == 0)
	{
		D3DDevice_SetRenderState(D3DRS_STENCILENABLE, FALSE);
		return;
	}
	struct stencil_settings { DWORD pass, function, reference, mask, write_mask; };
	static stencil_settings const modes[] = {
		/* mode   pass                  function          ref  mask  write */
		/* 1 */ { D3DSTENCILOP_REPLACE, D3DCMP_ALWAYS,      0,  255,  255 },
		/* 2 */ { D3DSTENCILOP_REPLACE, D3DCMP_ALWAYS,    255,  255,  255 },
		/* 3 */ { D3DSTENCILOP_KEEP,    D3DCMP_EQUAL,       0,    1,    0 },
		/* 4 */ { D3DSTENCILOP_KEEP,    D3DCMP_NOTEQUAL,    0,    1,    0 },
		/* 5 */ { D3DSTENCILOP_REPLACE, D3DCMP_EQUAL,       2,    1,    2 },
		/* 6 */ { D3DSTENCILOP_KEEP,    D3DCMP_EQUAL,       0,    3,    0 }
	};
	/* Unknown modes also test for bit 0 clear and leave the stencil alone. */
	if (mode < 1 || mode > 6)
		mode = 3;
	stencil_settings const &state = modes[mode - 1];
	D3DDevice_SetRenderState(D3DRS_STENCILENABLE, TRUE);
	D3DDevice_SetRenderState(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
	D3DDevice_SetRenderState(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
	D3DDevice_SetRenderState(D3DRS_STENCILPASS, state.pass);
	D3DDevice_SetRenderState(D3DRS_STENCILFUNC, state.function);
	D3DDevice_SetRenderState(D3DRS_STENCILREF, state.reference);
	D3DDevice_SetRenderState(D3DRS_STENCILMASK, state.mask);
	D3DDevice_SetRenderState(D3DRS_STENCILWRITEMASK, state.write_mask);
}

/* a cube map's texel as the test fills it: the face in the red, the column in the green, the row in the blue */
static DWORD cube_texel(DWORD face, DWORD x, DWORD y)
{
	return 0xff000000u | ((face * 40 + 20) << 16) | ((x * 60 + 10) << 8) | (y * 60 + 10);
}

/* a volume's texel as the test fills it: the column in the red, the row in the green, the slice in the blue, steps of
   60 so two neighbors weighed by a half are a whole byte */
static DWORD volume_texel(DWORD x, DWORD y, DWORD z)
{
	return 0xff000000u | ((x * 60 + 10) << 16) | ((y * 60 + 10) << 8) | (z * 60 + 10);
}

/* the texel read for one below 0 on an axis of so many texels, under address mode 1 (wrap) or 2 (mirror). The pattern
   repeats every turn texels, so it is the one some whole turns further on */
static DWORD place_below_nought(DWORD mode, int texel, int texels)
{
	int const turn = (int)mode * texels;
	while (texel < 0)
		texel += turn;
	return (DWORD)(texel < texels ? texel : turn - 1 - texel);
}

/* the one color of a level of a cube map's face as the test fills it: the face in the red, the level in the green
   (falling) and in the blue (rising), so that two levels weighed give a color between */
static constexpr DWORD level_texel(DWORD face, DWORD level)
{
	return 0xff000000u | ((face * 40 + 20) << 16) | ((0xc0 - level * 0x20) << 8) | (0x20 + level * 0x20);
}

/* a quad whose four texture coordinate sets are one at its left edge and another at its right, each edge at its own w
   (registers 8, 10, 11 and 12, as coordinate_quad) */
static void edge_quad(float x0, float y0, float x1, float y1, float w_left, float w_right, float const left[4][4],
	float const right[4][4])
{
	D3DDevice_Begin(D3DPT_QUADLIST);
	set_texture_coordinates(left);
	corner(x0, y0, w_left, 0xffffffff);
	set_texture_coordinates(right);
	corner(x1, y0, w_right, 0xffffffff);
	corner(x1, y1, w_right, 0xffffffff);
	set_texture_coordinates(left);
	corner(x0, y1, w_left, 0xffffffff);
	D3DDevice_End();
}

/* runs of levels along a row of pixels from x: each run's length and the color expected in it */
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
