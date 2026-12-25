/* port/graphics/pixel_test_text.h: pixel_test.cpp's flat draws on the window: text as the game draws it, textures of a
   few texels, blend modes, the alpha test, the cull mode and the pixel program's mappings, every pixel known; then text
   off the pixel grid. */
#ifndef PORT_GRAPHICS_PIXEL_TEST_TEXT_H
#define PORT_GRAPHICS_PIXEL_TEST_TEXT_H

#include "pixel_test.h"

/* The text through the linear filter: corners on pixel corners, texture coordinates on texel centres, so every pixel
   is its texel; opaque white times the colour, transparent leaves the frame (and the alpha byte, not written) */
static void test_text_filters(void)
{
	sampler_states(0, 2);
	text_program(0xffffffffu);
	glyph(100, 100, 10, 12, 1, 1, 0xff3080c0);
	for (long y = 0; y < 12; y++)
		for (long x = 0; x < 10; x++)
			if (glyph_opaque(x, y))
				expect_pixel(100 + x, 100 + y, 0x00ffffffu, 0xff3080c0);
	TEST_CHECK("pixel", "interface_quad_set_material's text: the font's opaque texels in the glyph's colour, the transparent "
		"border and inside leave the frame, the alpha byte not written (write mask 0x10101)",
		drawn_as_expected("text, linear"));
	/* the point filter (material +0x96) gives the same */
	sampler_states(0, 1);
	glyph(120, 100, 10, 12, 1, 1, 0xffc08030);
	for (long y = 0; y < 12; y++)
		for (long x = 0; x < 10; x++)
			if (glyph_opaque(x, y))
				expect_pixel(120 + x, 100 + y, 0x00ffffffu, 0xffc08030);
	TEST_CHECK("pixel", "the same glyph through the point filter: the same texels", drawn_as_expected("text, point"));
	/* the material's colour (C0, pack_color4f's word) multiplies: half of each channel's 0xfe */
	sampler_states(0, 2);
	text_program(0xff000000u);
	glyph(140, 100, 10, 12, 1, 1, 0xffffffff);
	for (long y = 0; y < 12; y++)
		for (long x = 0; x < 10; x++)
			if (glyph_opaque(x, y))
				expect_pixel(140 + x, 100 + y, 0x00ffffffu, 0xff000000);
	bool same = backend_holds_expected();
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
	/* the middle columns: alpha 10/15 and 5/15 of white over the clear (the last, alpha 0, leaves it) */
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
	TEST_CHECK("pixel", "a glyph's partial alphas blend: source alpha, one minus source alpha, added (render_state_set_blend_mode "
		"mode 0), within one step", drawn_as_expected("shades") && blended);
}

/* A swizzled 32-bit texture, 8 x 4, in bitmap_get_swizzled_offsets's order, its coordinates in fractions of its size
   (register 85: 1/8, 1/4), through the point filter; the program gives T0 */
static void test_swizzled_texture(void)
{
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
	/* the coordinates are given in texels times the scale: the quad's u runs 0 to 16 times 1/8 = 2 sizes: wrap shows
	   it twice */
	bool same;
	for (DWORD y = 0; y < 8; y++)
		for (DWORD x = 0; x < 16; x++)
		{
			/* clamp (3): u from 0 to 2 sizes, so the right half is the last column */
			DWORD tx = x < 8 ? x : 7, ty = y < 4 ? y : 3;
			expect_pixel(200 + x, 100 + y, 0xffffffffu, 0xff000000u | (tx * 32 << 16) | (ty * 64 << 8) | (tx * 8 + ty));
		}
	TEST_CHECK("pixel", "a swizzled texture is read in bitmap_get_swizzled_offsets's order, its coordinates in fractions of its "
		"size; past the edge the clamp (3) repeats the last texel", drawn_as_expected("swizzled, clamp"));
	sampler_states(0, 1, 1);
	glyph(220, 100, 16, 8, 0, 0, 0xffffffff);
	for (DWORD y = 0; y < 8; y++)
		for (DWORD x = 0; x < 16; x++)
		{
			DWORD tx = x % 8, ty = y % 4;
			expect_pixel(220 + x, 100 + y, 0xffffffffu, 0xff000000u | (tx * 32 << 16) | (ty * 64 << 8) | (tx * 8 + ty));
		}
	TEST_CHECK("pixel", "the wrap (1) starts the texture again", drawn_as_expected("swizzled, wrap"));
	D3DDevice_SetTexture(0, NULL);
	D3DResource_Release(texture);
}

/* A point sprite as the weather draws its points (view_projection_and_weather.cpp: point sprites on, a point's size
   through the vertex program; weather_particles_set_shader's pixel program for points: stage 3 reads a flat texture,
   and the colour is the vertex colour times that texel): the sprite's texture coordinates run across the square on
   stage 3, 0, 0 at its top left, so a 4 x 4 texture point-filtered over a point 8 pixels square gives each texel 2 x 2
   pixels. The program is the test's own: v3's first part to the point size output (6), then the game's ending
   (own_program_tail) */
static void test_point_sprite(void)
{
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
	TEST_CHECK("pixel", "a point sprite 8 pixels square (the program's point size): stage 3's coordinates run "
		"across it from its top left, each texel of a 4 x 4 texture over 2 x 2 pixels (weather_particles_set_shader's program "
		"for points)", drawn_as_expected("point sprite"));
	D3DDevice_SetTexture(3, NULL);
	D3DResource_Release(sprite);
	/* the program and pixel program the blocks after it draw with */
	D3DDevice_LoadVertexShaderProgram(game_program, 0);
	D3DDevice_SelectVertexShaderDirect(NULL, 0);
	plain_program(1, 8);
}

/* A palette texture (0x0b, swizzled 4 x 4) through the stage's palette (palette_create_from_colors's 256 colours, size
   3), and a compressed 4 x 4 block (0x0c): red and blue ends, the thirds between */
static void test_palette_and_block(void)
{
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
	TEST_CHECK("pixel", "a palette texture's index reads the colour from the stage's palette",
		drawn_as_expected("palette"));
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
	TEST_CHECK("pixel", "a compressed block: its two ends and the two colours a third and two thirds between",
		drawn_as_expected("block"));
	D3DDevice_SetTexture(0, NULL);
	D3DDevice_SetPalette(0, NULL);
	D3DResource_Release(indexed);
	D3DResource_Release(block);
	D3DResource_Release(palette);
}

/* Render_state_set_blend_mode's blend modes over a known ground, with colours whose results are whole bytes: 1 (the
   destination's colour, zero), 3 (one, one: added), 4 (reverse subtract), 5 (min), 6 (max) */
static void test_blend_modes(void)
{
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
			/* the destination's colour times the source: only the blue (0xff) is a whole byte; the others are read
			   back */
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

/* The cull mode: 0x901 (the text's) keeps the corners clockwise on the screen and drops the others; 0x900 the reverse;
   0 keeps both */
static void test_cull_mode(void)
{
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
	TEST_CHECK("pixel", "the cull mode 0x901 keeps text_draw_glyph_quad's clockwise corners and drops the anticlockwise; "
		"0x900 the reverse; 0 keeps both", drawn_as_expected("cull"));
}

/* The pixel program's mappings: R0 = (1 - V0) times C0 (input mapping 1, unsigned inverted), then scaled by 2 (output
   mapping 2) in a second stage, R0 times one; and the final combiner's mix: A (V0's alpha, 0 or 1) between its two
   constants (render states PSFINALCOMBINERCONSTANT0 and 1) */
static void test_program_mappings(void)
{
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
	TEST_CHECK("pixel", "the pixel program: an inverted input, an output scaled by 2 and kept within 1, the final "
		"combiner's mix between its two constants by an alpha of 0 or 1", drawn_as_expected("program"));
}

/* The general stages' constants set as states between draws of one program, as shader_submit_changed_pixel_constants
   sends those that changed: 10 and the stage for the first constant, 18 and the stage for the second. R0 = C0 + C1 on
   stage 0, times stage 0's alpha plus C0 on stage 1, each with a byte of its own; then the last stage's second
   constant, which no stage here reads, and the state past the sixteen, which must not reach the word after them (stage
   0's alpha would be 0). The program set again brings its own constants back */
static void test_stage_constants(void)
{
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
	TEST_CHECK("pixel", "a general stage's constants set as states after the program (shader_submit_changed_pixel_constants) are the next "
		"draw's, and the program set again brings its own back", drawn_as_expected("constants as states"));
}

/* The frame whose every pixel is known: test.py holds the frame file against it */
static void draw_flat_frame(void)
{
	clear(0x80102030);
	set_text_registers(1.0f, 1.0f);
	text_states();
	D3DDevice_SetTexture(0, (D3DBaseTexture *)g_font);
	test_text_filters();
	test_swizzled_texture();
	test_point_sprite();
	test_palette_and_block();
	test_blend_modes();
	test_alpha_test();
	test_cull_mode();
	test_program_mappings();
	test_stage_constants();
	D3DDevice_SetTexture(0, (D3DBaseTexture *)g_font);
	present();
}

/* Text with partial alphas at places off the pixel grid, and one glyph on it: no copy of the frame, but what the
   text's callers rely on, and a checksum that must be the same in every run */
static void draw_text_off_the_grid(void)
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
	read_frame();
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
	/* what the backend holds against the memory, through a lock: the same frame; with the check the memory is the
	   software path's, and the two weigh the glyphs' coordinates across a triangle and the four texels the filter
	   reads each in its own single-precision way, so a pixel can land either side of a rounding point */
	int most;
	unsigned long apart = frame_apart(&most);
	/* the backend's shaders blend themselves where the host device reads its colour attachment in the order the
	   pixels are drawn: then not one pixel apart */
	TEST_CHECK("pixel", "the back buffer's memory holds the frame the backend drew, through a lock (with the "
		"check: the software path's frame, its blended glyph pixels at most one step apart where the host "
		"device blends, none where the shaders blend themselves)",
		g_checking && !port_vulkan_blending_shapes() ? most <= 1 : apart == 0);
	D3DDevice_Swap(0);
	g_frames++;
}

#endif
