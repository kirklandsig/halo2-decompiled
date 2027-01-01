/* port/graphics/pixel_test_text.h tests flat drawing and text placement for pixel_test.cpp.
   Start with draw_flat_frame near the end. It lists the tests for text on the pixel grid, small textures,
   a point sprite, blending, alpha testing, culling, pixel program mappings and constants, and color rounding.
   The test knows the expected color of every pixel in this frame.
   Then read draw_text_off_the_grid for text drawn at fractional pixel positions. */
#ifndef PORT_GRAPHICS_PIXEL_TEST_TEXT_H
#define PORT_GRAPHICS_PIXEL_TEST_TEXT_H

#include "pixel_test.h"
#include "test_scenes.h"

static DWORD const FLAT_BACKGROUND = 0x80102030u;

/* Draw the framed glyph at (left, 100) with vertex color color. Its opaque texels should give the RGB of expected
   after the material color is applied. Transparent texels and all destination alpha bytes stay unchanged. */
static void draw_glyph_on_the_grid(long left, DWORD color, DWORD expected)
{
	glyph((float)left, 100, 10, 12, 1, 1, color);
	for (long y = 0; y < 12; y++)
		for (long x = 0; x < 10; x++)
			if (glyph_opaque(x, y))
				expect_pixel(left + x, 100 + y, 0x00ffffffu, expected);
}

/* Checks text drawn on the pixel grid: through the linear and point filters, with a black material color, after a change
   to the caller's program words, and with partial alphas. Each pixel center lands on a texel center, so both filters
   read the same texel. Transparent texels leave the frame unchanged, and the draw preserves the destination alpha. */
static void test_text_on_the_grid(void)
{
	sampler_states(0, D3DTEXF_LINEAR);
	text_program(0xffffffffu);
	draw_glyph_on_the_grid(100, 0xff3080c0, 0xff3080c0);
	TEST_CHECK("pixel", "interface_quad_set_material's text: the font's opaque texels in the glyph's color, the "
		"transparent border and inside leave the frame, the alpha byte not written (write mask 0x10101)",
		drawn_as_expected("text, linear"));
	/* the point filter (material +0x96) */
	sampler_states(0, D3DTEXF_POINT);
	draw_glyph_on_the_grid(120, 0xffc08030, 0xffc08030);
	TEST_CHECK("pixel", "the same glyph through the point filter: the same texels", drawn_as_expected("text, point"));
	/* the material's color (C0, pack_color4f's word) multiplies */
	sampler_states(0, D3DTEXF_LINEAR);
	text_program(0xff000000u);
	draw_glyph_on_the_grid(140, 0xffffffff, 0xff000000);
	TEST_CHECK("pixel", "the material's color (the program's first constant) multiplies the texel: black gives black",
		drawn_as_expected("text, the material black"));
	/* the copy: the caller's words change after the call */
	text_program(0xffffffffu);
	g_program.PSConstant0[0] = 0;
	draw_glyph_on_the_grid(160, 0xff00ff00, 0xff00ff00);
	TEST_CHECK("pixel", "the program is copied at the call: the caller's later change to "
		"g_render_pixel_shader_definition's words does not reach the draw",
		drawn_as_expected("text, the program's copy"));
	/* The four white columns have alpha 1, 10/15, 5/15 and 0. Check the two blended columns within one step,
	   then keep their actual bytes in g_expected for the whole-frame comparison. */
	glyph(180, 100, 4, 12, 13, 1, 0xffffffff);
	for (long y = 0; y < 12; y++)
		expect_pixel(180, 100 + y, 0x00ffffffu, 0xffffffff);
	port_backend_read_back_buffer(g_read, g_width * g_height * 4);
	bool blended = true;
	for (long x = 1; x < 3; x++)
	{
		float const alpha = (float)(15 - 5 * x) / 15.0f;
		DWORD wanted = FLAT_BACKGROUND & 0xff000000u;
		for (int shift = 0; shift < 24; shift += 8)
		{
			DWORD const background = (FLAT_BACKGROUND >> shift) & 0xff;
			DWORD const channel = (DWORD)(255.0f * alpha + (float)background * (1.0f - alpha) + 0.5f);
			wanted |= channel << shift;
		}
		for (long y = 0; y < 12; y++)
		{
			DWORD const got = read_pixel(180 + x, 100 + y);
			if ((got >> 24) != (FLAT_BACKGROUND >> 24) || !words_near(got, wanted))
				blended = false;
			g_expected[(100 + y) * g_width + 180 + x] = got;
		}
	}
	TEST_CHECK("pixel", "a glyph's partial alphas blend: source alpha, one minus source alpha, added "
		"(render_state_set_blend_mode mode 0), within one step", drawn_as_expected("shades") && blended);
}

/* Build a color texture in swizzled order, with the bits of x and y interleaved in each texel's address. */
static inline __attribute__((always_inline)) D3DTexture *make_swizzled_texture(DWORD width, DWORD height,
	DWORD (*texel)(DWORD, DWORD))
{
	D3DTexture *texture = D3DDevice_CreateTexture2(width, height, 1, 1, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
	D3DLOCKED_RECT locked;
	D3DTexture_LockRect(texture, 0, &locked, NULL, 0);
	for (DWORD y = 0; y < height; y++)
		for (DWORD x = 0; x < width; x++)
			((DWORD *)locked.pBits)[swizzled(x, y, width, height)] = texel(x, y);
	D3DTexture_UnlockRect(texture, 0);
	return texture;
}

/* the texel of the 8 x 4 texture below: the column in the red, the row in the green, both in the blue */
static inline __attribute__((always_inline)) DWORD eight_by_four_texel(DWORD x, DWORD y)
{
	return 0xff000000u | (x * 32 << 16) | (y * 64 << 8) | (x * 8 + y);
}

/* Checks that a swizzled texture is read in bitmap_get_swizzled_offsets's order, and what the clamp and the wrap address
   modes give past its edge. The texture is 8 x 4 with 32 bits a texel, read through the point filter. The program gives
   T0.
   With the scale in register 85 (1/8, 1/4) a quad gives its coordinates in texels. Each quad of 16 x 8 pixels is twice
   the texture's size both ways, a texel a pixel, so the address mode shows in its right and lower halves. */
static void test_swizzled_texture(void)
{
	D3DTexture *texture = make_swizzled_texture(8, 4, eight_by_four_texel);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_ALL);
	set_text_registers(1.0f / 8.0f, 1.0f / 4.0f);
	D3DDevice_SetTexture(0, (D3DBaseTexture *)texture);
	sampler_states(0, D3DTEXF_POINT, D3DTADDRESS_CLAMP);
	plain_program(MODE_FLAT, FIRST_TEXTURE_REGISTER);
	glyph(200, 100, 16, 8, 0, 0, 0xffffffff);
	for (DWORD y = 0; y < 8; y++)
		for (DWORD x = 0; x < 16; x++)
			expect_pixel(200 + x, 100 + y, 0xffffffffu, eight_by_four_texel(x < 8 ? x : 7, y < 4 ? y : 3));
	TEST_CHECK("pixel", "a swizzled texture is read in bitmap_get_swizzled_offsets's order, its coordinates in "
		"fractions of its size; past the edge the clamp (3) repeats the last texel",
		drawn_as_expected("swizzled, clamp"));
	sampler_states(0, D3DTEXF_POINT, D3DTADDRESS_WRAP);
	glyph(220, 100, 16, 8, 0, 0, 0xffffffff);
	for (DWORD y = 0; y < 8; y++)
		for (DWORD x = 0; x < 16; x++)
			expect_pixel(220 + x, 100 + y, 0xffffffffu, eight_by_four_texel(x % 8, y % 4));
	TEST_CHECK("pixel", "the wrap (1) starts the texture again", drawn_as_expected("swizzled, wrap"));
	D3DDevice_SetTexture(0, NULL);
	D3DResource_Release(texture);
}

/* a texel of the 4 x 4 texture for the 8 x 8 sprite below */
static inline __attribute__((always_inline)) DWORD sprite_texel(DWORD x, DWORD y)
{
	return 0xff000000u | ((x * 80 + 10) << 16) | ((y * 70 + 5) << 8) | (x * 16 + y * 4);
}

/* Checks the size and texture coordinates of a point sprite.
   The test's vertex program takes the size from v3.x. view_projection_and_weather.cpp supplies the scaled size
   in v0.w. The pixel program from weather_particles_set_shader multiplies
   the vertex color by the stage 3 texel, with texture coordinates starting at the top left of the sprite. */
static void test_point_sprite(void)
{
	static own_move const size_program[1] = { { 3, 6 } };
	D3DTexture *sprite = make_swizzled_texture(4, 4, sprite_texel);
	load_own_program(size_program, 1);
	set_text_registers(1.0f, 1.0f);
	/* weather_particles_set_shader (points) */
	memset(&g_program, 0, sizeof(g_program));
	g_program.PSCombinerCount = COMBINER_FLAGS | 1;
	enum
	{
		UNUSED_CONSTANTS = 0xffffffffu,
		CLAMP_V1_R0_SUM = 0x80, SPRITE_COLOR = SIGNED_INPUT | V0, SPRITE_TEXEL = SIGNED_INPUT | T3
	};
	g_program.PSTextureModes = pack_texture_modes(0, 0, 0, MODE_FLAT);
	g_program.PSAlphaOutputs[0] = AB_TO_R0;
	g_program.PSRGBOutputs[0] = AB_TO_R0;
	g_program.PSRGBInputs[0] = combiner_inputs(SPRITE_COLOR, SPRITE_TEXEL);
	g_program.PSAlphaInputs[0] = combiner_inputs(SPRITE_COLOR | ALPHA_INPUT, SPRITE_TEXEL | ALPHA_INPUT,
		ALPHA_INPUT, ALPHA_INPUT);
	g_program.PSC0Mapping = UNUSED_CONSTANTS;
	g_program.PSC1Mapping = UNUSED_CONSTANTS;
	g_program.PSFinalCombinerInputsABCD = combiner_inputs(R0, INPUT_ONE);
	g_program.PSFinalCombinerInputsEFG = FINAL_ALPHA_FROM_R0 | CLAMP_V1_R0_SUM;
	g_program.PSFinalCombinerConstants = GAME_FINAL_CONSTANTS;
	D3DDevice_SetPixelShaderProgram(&g_program);
	D3DDevice_SetTexture(3, (D3DBaseTexture *)sprite);
	sampler_states(3, D3DTEXF_POINT);
	D3DDevice_SetRenderState(D3DRS_POINTSPRITEENABLE, TRUE);
	D3DDevice_Begin(D3DPT_POINTLIST);
	D3DDevice_SetVertexData4f(3, 8.0f, 0.0f, 0.0f, 1.0f);
	corner(404.0f, 124.0f, 1.0f, 0xffffffff);
	D3DDevice_End();
	D3DDevice_SetRenderState(D3DRS_POINTSPRITEENABLE, FALSE);
	for (DWORD y = 0; y < 8; y++)
		for (DWORD x = 0; x < 8; x++)
			expect_pixel(400 + x, 120 + y, 0xffffffffu, sprite_texel(x / 2, y / 2));
	TEST_CHECK("pixel", "a point sprite 8 pixels square (the program's point size): stage 3's coordinates run "
		"across it from its top left, each texel of a 4 x 4 texture over 2 x 2 pixels (weather_particles_set_shader's "
		"program for points)", drawn_as_expected("point sprite"));
	D3DDevice_SetTexture(3, NULL);
	D3DResource_Release(sprite);
	/* the vertex program and the pixel program the next test draws with */
	load_and_select_program(game_program);
	plain_program(MODE_FLAT, FIRST_TEXTURE_REGISTER);
}

/* Give each texel of the 4 x 4 texture a distinct palette entry. */
static inline __attribute__((always_inline)) BYTE palette_index(DWORD x, DWORD y)
{
	return (BYTE)(y * 60 + x * 13);
}

/* the palette's color of an index below */
static DWORD palette_color(DWORD index)
{
	return 0xff000000u | (index << 16) | ((255 - index) << 8) | (index ^ 0x5a);
}

/* Checks a texture of palette indices, then a compressed texture.
   The first (format 0x0b, swizzled 4 x 4) reads its colors from the stage's palette. The palette has 256 colors, as
   palette_create_from_colors fills it for index 3 of g_palette_color_count_table. The second (format 0x0c) is one block
   of 4 x 4 texels: its two ends are red and blue, and its other two colors lie at the thirds between them. */
static void test_palette_and_block(void)
{
	D3DPalette *palette = D3DDevice_CreatePalette2(D3DPALETTE_256);
	D3DCOLOR *colors = D3DPalette_Lock2(palette, 0);
	for (DWORD i = 0; i < PORT_PALETTE_ENTRIES; i++)
		colors[i] = palette_color(i);
	D3DPalette_Unlock(palette);
	D3DTexture *indexed = D3DDevice_CreateTexture2(4, 4, 1, 1, 0, (D3DFORMAT)FORMAT_P8, D3DRTYPE_TEXTURE);
	D3DLOCKED_RECT locked;
	D3DTexture_LockRect(indexed, 0, &locked, NULL, 0);
	for (DWORD y = 0; y < 4; y++)
		for (DWORD x = 0; x < 4; x++)
			((BYTE *)locked.pBits)[swizzled(x, y, 4, 4)] = palette_index(x, y);
	D3DTexture_UnlockRect(indexed, 0);
	set_text_registers(1.0f / 4.0f, 1.0f / 4.0f);
	D3DDevice_SetTexture(0, (D3DBaseTexture *)indexed);
	D3DDevice_SetPalette(0, palette);
	sampler_states(0, D3DTEXF_POINT);
	glyph(250, 100, 4, 4, 0, 0, 0xffffffff);
	for (DWORD y = 0; y < 4; y++)
		for (DWORD x = 0; x < 4; x++)
			expect_pixel(250 + x, 100 + y, 0xffffffffu, palette_color(palette_index(x, y)));
	TEST_CHECK("pixel", "a palette texture's index reads the color from the stage's palette",
		drawn_as_expected("palette"));
	D3DTexture *block = D3DDevice_CreateTexture2(4, 4, 1, 1, 0, (D3DFORMAT)FORMAT_DXT1, D3DRTYPE_TEXTURE);
	D3DTexture_LockRect(block, 0, &locked, NULL, 0);
	BYTE *bytes = (BYTE *)locked.pBits;
	/* the first end, red, and the second, blue, 16 bits each; then a byte a row, its four texels 0, 1, 2 and 3 */
	bytes[0] = 0x00;
	bytes[1] = 0xf8;
	bytes[2] = 0x1f;
	bytes[3] = 0x00;
	for (int row = 0; row < 4; row++)
		bytes[4 + row] = (BYTE)(0 | (1 << 2) | (2 << 4) | (3 << 6));
	D3DTexture_UnlockRect(block, 0);
	D3DDevice_SetTexture(0, (D3DBaseTexture *)block);
	glyph(260, 100, 4, 4, 0, 0, 0xffffffff);
	DWORD wanted[4] = { 0xffff0000u, 0xff0000ffu, 0xffaa0055u, 0xff5500aau };
	for (DWORD y = 0; y < 4; y++)
		for (DWORD x = 0; x < 4; x++)
			expect_pixel(260 + x, 100 + y, 0xffffffffu, wanted[x]);
	TEST_CHECK("pixel", "a compressed block: its two ends and the two colors a third and two thirds between",
		drawn_as_expected("block"));
	D3DDevice_SetTexture(0, NULL);
	D3DDevice_SetPalette(0, NULL);
	D3DResource_Release(indexed);
	D3DResource_Release(block);
	D3DResource_Release(palette);
}

/* render_state_set_blend_mode's modes 1, 3, 4, 5 and 6 over a known ground, one square each. Modes 3 to 6 give whole
   bytes; mode 1 multiplies the two colors, where a byte that is not whole may be rounded either way */
static void test_blend_modes(void)
{
	static struct { int mode; DWORD source, destination, operation; } const blends[5] = {
		{ 1, PORT_BLEND_DEST_COLOR, PORT_BLEND_ZERO, D3DBLENDOP_ADD },
		{ 3, D3DBLEND_ONE, D3DBLEND_ONE, D3DBLENDOP_ADD },
		{ 4, D3DBLEND_ONE, D3DBLEND_ONE, PORT_BLEND_OP_REVERSE_SUBTRACT },
		{ 5, D3DBLEND_ONE, D3DBLEND_ONE, PORT_BLEND_OP_MIN },
		{ 6, D3DBLEND_ONE, D3DBLEND_ONE, PORT_BLEND_OP_MAX } };
	DWORD const ground = 0xff6040a0, color = 0xff30c0ff;
	set_text_registers(1.0f, 1.0f);
	plain_program(0, VERTEX_COLOR_REGISTER);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_COLORS);
	for (int m = 0; m < 5; m++)
	{
		int const mode = blends[m].mode;
		float x = 300.0f + 12.0f * (float)m;
		DWORD result = 0;
		D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
		solid(x, 100, x + 10, 110, ground);
		D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
		D3DDevice_SetRenderState(D3DRS_SRCBLEND, blends[m].source);
		D3DDevice_SetRenderState(D3DRS_DESTBLEND, blends[m].destination);
		D3DDevice_SetRenderState(D3DRS_BLENDOP, blends[m].operation);
		solid(x, 100, x + 10, 110, color);
		if (mode == 1)
		{
			/* Check one pixel, allowing one step of rounding in red and green. Blue must match the ground
			   exactly because the source blue is 0xff. Use this pixel as the expected color of the square. */
			port_backend_read_back_buffer(g_read, g_width * g_height * 4);
			result = read_pixel((long)x + 2, 102);
			long r = (long)((result >> 16) & 0xff), g = (long)((result >> 8) & 0xff);
			long want_r = (long)(0x60 * 0x30 / 255.0f + 0.5f), want_g = (long)(0x40 * 0xc0 / 255.0f + 0.5f);
			TEST_CHECK("pixel", "blend mode 1 (the destination's color, zero): the two colors multiplied",
				r >= want_r - 1 && r <= want_r + 1 && g >= want_g - 1 && g <= want_g + 1 && (result & 0xff) == 0xa0);
		}
		else
			for (int shift = 0; shift < 24; shift += 8)
			{
				long s = (long)((color >> shift) & 0xff), d = (long)((ground >> shift) & 0xff);
				long v;
				switch (mode)
				{
				case 3: v = s + d; break;
				case 4: v = d - s; break;
				case 5: v = s < d ? s : d; break;
				default: v = s > d ? s : d; break;  /* mode 6 */
				}
				result |= clamp_byte(v) << shift;
			}
		expect_rectangle((long)x, 100, (long)x + 10, 110, 0x00ffffffu, result);
	}
	TEST_CHECK("pixel", "blend modes 3 (added, to the top), 4 (the destination less the source, from 0), 5 (the "
		"smaller), 6 (the larger) of render_state_set_blend_mode's tables", drawn_as_expected("blend modes"));
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
}

/* The alpha test: greater than 0x7f (D3DCMP_GREATER) keeps alpha 0x80 and drops 0x7f */
static void test_alpha_test(void)
{
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATER);
	D3DDevice_SetRenderState(D3DRS_ALPHAREF, 0x7f);
	solid(370, 100, 380, 110, 0x80ff0000);
	solid(380, 100, 390, 110, 0x7f00ff00);
	expect_rectangle(370, 100, 380, 110, 0x00ffffffu, 0x80ff0000);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
	TEST_CHECK("pixel", "the alpha test (greater than the reference) keeps 0x80 and drops 0x7f",
		drawn_as_expected("alpha test"));
}

/* Checks the three cull modes. D3DCULL_CCW (0x901, the text's) keeps the corners clockwise on the screen and drops the
   others. D3DCULL_CW (0x900) does the reverse, and 0 keeps both. Under each mode the test draws a clockwise square, then
   one the other way round. */
static void test_cull_mode(void)
{
	DWORD modes[3] = { D3DCULL_CCW, D3DCULL_CW, 0 };
	for (int m = 0; m < 3; m++)
	{
		float x = 400.0f + 24.0f * (float)m;
		D3DDevice_SetRenderState(D3DRS_CULLMODE, modes[m]);
		solid(x, 100, x + 10, 110, 0xff0000ff, true);
		solid(x + 12, 100, x + 22, 110, 0xffff00ff, false);
		if (modes[m] != D3DCULL_CW)
			expect_rectangle((long)x, 100, (long)x + 10, 110, 0x00ffffffu, 0xff0000ff);
		if (modes[m] != D3DCULL_CCW)
			expect_rectangle((long)x + 12, 100, (long)x + 22, 110, 0x00ffffffu, 0xffff00ff);
	}
	D3DDevice_SetRenderState(D3DRS_CULLMODE, D3DCULL_CCW);
	TEST_CHECK("pixel", "the cull mode 0x901 keeps text_draw_glyph_quad's clockwise corners and drops the "
		"counterclockwise; 0x900 the reverse; 0 keeps both", drawn_as_expected("cull"));
}

/* Pass R0's alpha through stage 1 and select the program with R0 as the final color and alpha. */
static inline __attribute__((always_inline)) void select_program_with_r0_alpha(void)
{
	g_program.PSAlphaInputs[1] = combiner_inputs(R0_ALPHA, ALPHA_INPUT | INPUT_ONE);
	g_program.PSAlphaOutputs[1] = AB_TO_R0;
	set_final_r0();
	D3DDevice_SetPixelShaderProgram(&g_program);
}

/* Tests the pixel program's input and output mappings, then the final combiner's choice of constants.
   The first program inverts the RGB input, multiplies it by C0, then doubles the result and clamps each RGB channel.
   The second uses the vertex alpha to select a final combiner constant. */
static void test_program_mappings(void)
{
	memset(&g_program, 0, sizeof(g_program));
	g_program.PSCombinerCount = COMBINER_FLAGS | 2;
	g_program.PSConstant0[0] = 0xffffffffu;
	g_program.PSRGBInputs[0] = combiner_inputs(INVERT_INPUT | V0, C0);
	g_program.PSRGBOutputs[0] = AB_TO_R0;
	g_program.PSAlphaInputs[0] = combiner_inputs(ALPHA_INPUT | V0, ALPHA_INPUT | C0);
	g_program.PSAlphaOutputs[0] = AB_TO_R0;
	g_program.PSRGBInputs[1] = combiner_inputs(R0, INPUT_ONE);
	g_program.PSRGBOutputs[1] = AB_TO_R0 | DOUBLE_OUTPUT;
	select_program_with_r0_alpha();
	/* V0 = 0x30c0e0: 1 - V0 = 0xcf, 0x3f, 0x1f; doubled 0xff (top), 0x7e, 0x3e */
	solid(470, 100, 480, 110, 0xff30c0e0);
	expect_rectangle(470, 100, 480, 110, 0x00ffffffu, 0xffff7e3e);

	/* In the second program, V0's alpha selects final combiner constant 0 at alpha 1 and constant 1 at alpha 0. */
	memset(&g_program, 0, sizeof(g_program));
	g_program.PSCombinerCount = COMBINER_FLAGS;
	g_program.PSFinalCombinerInputsABCD = combiner_inputs(ALPHA_INPUT | V0, C0, C1);
	g_program.PSFinalCombinerInputsEFG = (ALPHA_INPUT | V0) << 8;
	D3DDevice_SetPixelShaderProgram(&g_program);
	D3DDevice_SetRenderState(D3DRS_PSFINALCOMBINERCONSTANT0, 0xff11aa33);
	D3DDevice_SetRenderState(D3DRS_PSFINALCOMBINERCONSTANT1, 0xff2299cc);
	solid(490, 100, 500, 110, 0xff000000);
	solid(500, 100, 510, 110, 0x00000000);
	expect_rectangle(490, 100, 500, 110, 0x00ffffffu, 0xff11aa33);
	expect_rectangle(500, 100, 510, 110, 0x00ffffffu, 0xff2299cc);
	TEST_CHECK("pixel", "the pixel program: an inverted input, an output scaled by 2 and kept within 1, the final "
		"combiner's mix between its two constants by an alpha of 0 or 1", drawn_as_expected("program"));
}

/* Checks that stage constants set through render states take effect at the next draw and that reloading the
   pixel program restores its own constants.
   shader_submit_changed_pixel_constants sets C0 and C1 through states 10 + stage and 18 + stage.
   Stage 0 adds C0 (red) and C1 (green). Stage 1 multiplies the sum by stage 0's alpha and adds its own C0 (blue).
   States 10, 18 and 11 each change one channel. State 25 sets an unused constant. State 26 falls past both arrays
   and must leave PSAlphaOutputs[0] intact. If 0xc overwrites that word, stage 0 sends C*D (zero) to R0
   instead of A*B. The next stage then loses the red and green channels. */
static void test_stage_constants(void)
{
	static struct { DWORD state, value, color; } const steps[5] = {
		{ 10, 0xff400000, 0xff401010 }, { 18, 0xff005000, 0xff405010 }, { 11, 0xff000060, 0xff405060 },
		{ 25, 0xffffffff, 0xff405060 }, { 26, 0xc, 0xff405060 }
	};
	memset(&g_program, 0, sizeof(g_program));
	g_program.PSCombinerCount = COMBINER_FLAGS | 2;
	g_program.PSConstant0[0] = 0xff100000u;
	g_program.PSConstant1[0] = 0xff001000u;
	g_program.PSConstant0[1] = 0xff000010u;
	g_program.PSRGBInputs[0] = combiner_inputs(C0, INPUT_ONE, C1, INPUT_ONE);
	g_program.PSRGBOutputs[0] = SUM_TO_R0;
	g_program.PSRGBInputs[1] = combiner_inputs(R0, R0_ALPHA, C0, INPUT_ONE);
	g_program.PSRGBOutputs[1] = SUM_TO_R0;
	g_program.PSAlphaInputs[0] = combiner_inputs(ALPHA_INPUT | C0, ALPHA_INPUT | INPUT_ONE);
	g_program.PSAlphaOutputs[0] = AB_TO_R0;
	select_program_with_r0_alpha();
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
	TEST_CHECK("pixel", "a general stage's constants set as states after the program "
		"(shader_submit_changed_pixel_constants) are the next draw's, and the program set again brings its own back",
		drawn_as_expected("constants as states"));
}

/* Checks that all 255 colors halfway between adjacent byte values round down. Each fills a 2 x 4 pixel quad.
   The game's glow averages a picture several times. Rounding halves up can brighten it over repeated passes.
   The lighter Vulkan shading path normally allows small differences in the frame comparison. A second check
   here requires every pixel in these quads to match exactly.
   WATCH_HALF=1 simulates a chip that rounds selected half-precision results to 16-bit floats
   (host/vulkan_watch_half.c). The second check accepts either adjacent byte value when WATCH_HALF
   starts with 1.
   This test draws each color directly. test_picture_averaged_often checks the program that averages colors. */
static void test_halves_go_down(void)
{
	char const *half_chip = getenv("WATCH_HALF");
	DWORD const either = half_chip && *half_chip == '1' ? 1 : 0;
	DWORD wrong = 0;
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_ALL);
	plain_program(0, VERTEX_COLOR_REGISTER);
	D3DDevice::Begin(D3DPT_QUADLIST);
	for (DWORD byte = 0; byte < 255; byte++)
	{
		float const half = ((float)byte + 0.5f) / 255.0f, left = 64.0f + 2.0f * (float)byte;
		float const xs[4] = { left, left + 2.0f, left + 2.0f, left }, ys[4] = { 440.0f, 440.0f, 444.0f, 444.0f };
		for (int i = 0; i < 4; i++)
		{
			D3DDevice_SetVertexData4f(TEST_COLOR_INPUT, half, half, half, half);
			D3DDevice_SetVertexData2f(D3DVSDE_POSITION, xs[i], ys[i]);
		}
		expect_rectangle(64 + 2 * byte, 440, 66 + 2 * byte, 444, 0xffffffffu, byte * 0x01010101u);
	}
	D3DDevice::End();
	bool const same = drawn_as_expected("halves");
	for (DWORD byte = 0; byte < 255; byte++)
		for (long y = 440; y < 444; y++)
			for (long x = 0; x < 2; x++)
			{
				DWORD const got = read_pixel(64 + 2 * byte + x, y);
				wrong += got != byte * 0x01010101u && got != (byte + either) * 0x01010101u;
			}
	TEST_CHECK("pixel", either ? "a color halfway between two bytes becomes one of the two on a chip that works in half "
		"precision" : "a color halfway between two bytes becomes the lower one, for each of the 255 halves, also in "
		"the lighter way", same && !wrong);
}

/* The frame whose every pixel is known: frame_tests.py holds the frame file against it */
static void draw_flat_frame(void)
{
	clear(FLAT_BACKGROUND);
	set_text_registers(1.0f, 1.0f);
	text_states();
	D3DDevice_SetTexture(0, (D3DBaseTexture *)g_font);
	test_text_on_the_grid();
	test_swizzled_texture();
	test_point_sprite();
	test_palette_and_block();
	test_blend_modes();
	test_alpha_test();
	test_cull_mode();
	test_program_mappings();
	test_stage_constants();
	test_halves_go_down();
	D3DDevice_SetTexture(0, (D3DBaseTexture *)g_font);
	present();
}

/* Draws text at fractional positions and checks that an aligned glyph keeps its exact color and untouched rows
   stay clear. Compares the frame with the locked back buffer. read_frame prints a checksum for frame_tests.py
   to compare across runs. */
static void draw_text_off_the_grid(void)
{
	clear(0xff202020);
	set_text_registers(1.0f, 1.0f);
	text_states();
	sampler_states(0, D3DTEXF_LINEAR);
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
	read_frame();
	bool exact = true, untouched = true;
	for (long y = 0; y < 12; y++)
		for (long x = 0; x < 10; x++)
			if (glyph_opaque(x, y) && (read_pixel(400 + x, 300 + y) & 0xffffff) != 0xff8000)
				exact = false;
	for (long x = 0; x < (long)g_width; x++)
		if (read_pixel(x, 150) != 0xff202020 || read_pixel(x, 400) != 0xff202020)
			untouched = false;
	TEST_CHECK("pixel", "text among glyphs off the grid: a glyph on the grid keeps its exact color", exact);
	TEST_CHECK("pixel", "rows no glyph covers keep the clear", untouched);
	/* With checking on, the lock reads the software frame. Allow one step per byte when the card blends.
	   All other comparisons must match exactly. */
	int most;
	unsigned long apart = frame_apart(&most);
	TEST_CHECK("pixel", "the back buffer's memory holds the frame the backend drew, through a lock (with the "
		"check: the software path's frame, its blended glyph pixels at most one step apart where the host "
		"device blends, none where the shaders blend themselves)",
		g_checking && !port_vulkan_blending_shapes() ? most <= 1 : apart == 0);
	end_frame();
}

#endif
