/* port/graphics/pixel_test_random.h compares frames of repeatable random draws from the backend and the
   software path. Start with the four calls in pixel_test.cpp's main, in order: draw_large_triangles,
   draw_filtered_texels, draw_blends and draw_texture_formats.
   The test has no independently calculated frame for these draws. read_frame reads the backend's pixels.
   frame_apart compares them with the pixels in memory. With HALO2_PORT_GRAPHICS_CHECK=1 those are the
   software path's. In a Vulkan run without it, a lock brings the backend's own pixels to memory, and test.py
   compares the checksums that read_frame prints with those of the other runs.
   The pixels must match exactly except when the card does the blending itself, where draw_blends allows up to
   four steps per channel in the comparison run. */
#ifndef PORT_GRAPHICS_PIXEL_TEST_RANDOM_H
#define PORT_GRAPHICS_PIXEL_TEST_RANDOM_H

#include "pixel_test_stages.h"    /* sample_address_modes */
#include "test_scenes.h"    /* next_scene_seed */

/* Clear the frame to black and disable fog, culling and the depth, alpha and stencil tests. */
static void clear_random_frame(void)
{
	clear(0xff000000);
	D3DDevice_SetRenderState(D3DRS_FOGENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
	stencil_mode(0);
}

/* Use the game's built-in vertex program and write all four channels without blending. */
static void begin_plain_frame(void)
{
	clear_random_frame();
	load_and_select_program(game_program);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_ALL);
}

/* Save the pixels read back and present the frame. present prints the saved copy's checksum
   so frame_tests.py can check the frame file. */
static void keep_frame_and_present(void)
{
	memcpy(g_expected, g_read, g_width * g_height * 4);
	present();
}

/* Count pixels with any color in the frame just read back, ignoring alpha. */
static unsigned long count_lit_pixels(void)
{
	unsigned long lit = 0;
	for (DWORD y = 0; y < g_height; y++)
		for (DWORD x = 0; x < g_width; x++)
			lit += (read_pixel(x, y) & 0xffffffu) != 0;
	return lit;
}

/* Draws 300 large triangles, checks that the backend and the software path cover the same pixels, and presents the
   frame. The corners lie on sixteenths of a pixel, up to 2,600 pixels outside the window, each at its own w. Each
   triangle adds 6 to one color channel, so a pixel that one path covers and the other does not is 6 apart. */
static void draw_large_triangles(void)
{
	clear_random_frame();
	enable_additive_blend();
	plain_program(0, VERTEX_COLOR_REGISTER);
	enum { MARGIN = 2600 };
	DWORD seed = 20261213u;
	for (int i = 0; i < 300; i++)
	{
		float place[3][3];
		for (int k = 0; k < 3; k++)
		{
			place[k][0] = (float)(next_24_bits(seed) % ((g_width + 2 * MARGIN) * 16u)) / 16.0f - MARGIN;
			place[k][1] = (float)(next_24_bits(seed) % ((g_height + 2 * MARGIN) * 16u)) / 16.0f - MARGIN;
			place[k][2] = 500.0f + (float)(next_24_bits(seed) % 3500u);
		}
		D3DDevice_Begin(D3DPT_TRIANGLELIST);
		for (int k = 0; k < 3; k++)
			corner(place[k][0], place[k][1], place[k][2], 0x06u << (8 * (i % 3)));
		D3DDevice_End();
	}
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	read_frame();
	int most;
	unsigned long apart = frame_apart(&most), covered = count_lit_pixels();
	TEST_CHECK("pixel", "300 large triangles (corners up to 2,600 pixels outside the window, each at its own w) "
		"cover most of the window, and the frame the backend drew is the software path's pixel for pixel",
		apart == 0 && covered > g_width * g_height / 2);
	keep_frame_and_present();
}

/* fills a level of SIZE by SIZE texels, a row every PITCH bytes (0: as the lock says), each word the next random one */
static void fill_random(D3DTexture *texture, UINT level, DWORD size, DWORD pitch, DWORD *seed)
{
	D3DLOCKED_RECT locked;
	D3DTexture_LockRect(texture, level, &locked, NULL, 0);
	if (!pitch)
		pitch = (DWORD)locked.Pitch;
	for (DWORD y = 0; y < size; y++)
		for (DWORD x = 0; x < size; x++)
		{
			*seed = next_scene_seed(*seed);
			((DWORD *)((BYTE *)locked.pBits + y * pitch))[x] = *seed;
		}
	D3DTexture_UnlockRect(texture, level);
}

/* Fill the five swizzled levels and then the linear texture from one random sequence. */
static void fill_filter_textures(D3DTexture *levels, D3DTexture *linear)
{
	DWORD seed = 20261214u;
	for (UINT level = 0; level < 5; level++)
	{
		DWORD const side = 16u >> level;
		fill_random(levels, level, side, side * sizeof(DWORD), &seed);
	}
	fill_random(linear, 0, 16, 0, &seed);
}

enum { FILTER_LEFT = 20, FILTER_TOP = 16, FILTER_STEP = 76, FILTER_SIDE = 64 };

/* A row of draw_filtered_texels, a quad for each address mode. Rows 0 and 1 are magnified, 2 and 3 minified (levels 1 and
   2 weighed), all through the linear filters; row 4 is read through the point filters, magnified and minified in turns;
   row 5 reads the linear texture, whose texels lie in rows, through the linear filters. The alpha test is on in every
   second row */
static void draw_filtered_row(int row, D3DTexture *levels, D3DTexture *linear)
{
	float const y = (float)(FILTER_TOP + FILTER_STEP * row);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, row % 2);
	D3DDevice_SetRenderState(D3DRS_ALPHAREF, 0x80);
	D3DDevice_SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATER);
	for (int i = 0; i < 4; i++)
	{
		float const x = (float)(FILTER_LEFT + FILTER_STEP * i);
		bool const minified = row == 2 || row == 3 || (row == 4 && (i & 1));
		/* (the linear texture's coordinates are in texels) */
		float const rate = row == 5 ? 37.0f / 64.0f : minified ? 37.0f / 256.0f : 37.0f / 1024.0f;
		set_text_registers(rate, rate);
		D3DDevice_SetTexture(0, (D3DBaseTexture *)(row == 5 ? linear : levels));
		sampler_states(0, row == 4 ? D3DTEXF_POINT : D3DTEXF_LINEAR, sample_address_modes[i]);
		D3DDevice_SetTextureStageState(0, D3DTSS_BORDERCOLOR, 0x80c04010u);
		glyph(x, y, FILTER_SIDE, FILTER_SIDE, -8, -5, 0xffffffff);
		if (row == 4)
		{
			/* and again in the row's other half with one of the two filters linear, the one that a read of this
			   size does not use: a path that takes the wrong filter shows it here */
			D3DDevice_SetTextureStageState(0, D3DTSS_MAGFILTER, i & 1 ? D3DTEXF_LINEAR : D3DTEXF_POINT);
			D3DDevice_SetTextureStageState(0, D3DTSS_MINFILTER, i & 1 ? D3DTEXF_POINT : D3DTEXF_LINEAR);
			glyph(x + 320.0f, y, FILTER_SIDE, FILTER_SIDE, -8, -5, 0xffffffff);
		}
	}
}

/* Compare the whole frame and count both outcomes of the alpha test in all four quads of each of rows 1 and 3. */
static void check_filtered_frame(void)
{
	int most;
	unsigned long apart = frame_apart(&most), kept_out = 0, drawn = 0;
	for (int row = 1; row <= 3; row += 2)
		for (int column = 0; column < 4; column++)
		{
			long const left = FILTER_LEFT + column * FILTER_STEP, top = FILTER_TOP + row * FILTER_STEP;
			for (long y = top; y < top + FILTER_SIDE; y++)
				for (long x = left; x < left + FILTER_SIDE; x++)
					if (read_pixel(x, y) == 0xff000000u)
						kept_out++;
					else
						drawn++;
		}
	TEST_CHECK("pixel", "random texels through the linear and point filters between texels, under the four "
		"address modes, magnified and minified (two levels weighed), with and without the alpha test: the "
		"alpha test keeps some pixels out and lets others through, and the frame the backend drew is the "
		"software path's pixel for pixel",
		apart == 0 && kept_out > 1000 && drawn > 1000);
}

/* Random texels read between their centres, through the linear and the point filters, under the four address modes,
   magnified and minified, with the alpha test on in half the rows.

   A pixel steps 37/64 of a texel, or 2 5/16 texels where the texture is minified. Both paths get exactly these places.
   In the magnified rows the linear filter's weights along each axis are multiples of 1/128. A weighed byte can lie
   halfway between two steps, where a filter that rounds in its own way lands on the other side */
static void draw_filtered_texels(void)
{
	begin_plain_frame();
	/* a swizzled 16 x 16 texture with its five levels and a linear 16 x 16 one, every byte random */
	D3DTexture *levels = D3DDevice_CreateTexture2(16, 16, 1, 5, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
	D3DTexture *linear = D3DDevice_CreateTexture2(16, 16, 1, 1, 0, LINEAR_ARGB, D3DRTYPE_TEXTURE);
	fill_filter_textures(levels, linear);
	plain_program(MODE_FLAT, FIRST_TEXTURE_REGISTER);
	for (int row = 0; row < 6; row++)
		draw_filtered_row(row, levels, linear);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
	D3DDevice_SetTexture(0, NULL);
	sampler_states(0, D3DTEXF_POINT);
	read_frame();
	check_filtered_frame();
	D3DResource_Release(levels);
	D3DResource_Release(linear);
	keep_frame_and_present();
}

/* Return the left edge of a quad in the blend and format tests. Both grids have eight 64 x 64 quads per row. */
static inline __attribute__((always_inline)) float grid_quad_x(int quad)
{
	return 8.0f + 78.0f * (float)(quad % 8);
}

/* Return the top of the row containing this quad. */
static inline __attribute__((always_inline)) float grid_quad_y(int quad)
{
	return 8.0f + 78.0f * (float)(quad / 8);
}

/* Test every blend factor and operation by drawing 40 quads of random texels over a random background.
   The first 15 vary the source factor and keep the destination factor at one minus source alpha.
   The next 15 vary the destination factor and keep the source factor at source alpha.
   The next five try each operation with both factors set to one. The last five repeat the operations
   with source alpha and one minus source alpha. The last quad leaves the destination alpha unchanged.

   The linear filter samples between texel centers so source values can fall between byte values.
   A second draw covers part of each quad so it blends with the result of the first draw. */
static void draw_blends(void)
{
	static DWORD const factors[] = {
		PORT_BLEND_ZERO, D3DBLEND_ONE, PORT_BLEND_SRC_COLOR, PORT_BLEND_INV_SRC_COLOR,
		D3DBLEND_SRCALPHA, D3DBLEND_INVSRCALPHA, PORT_BLEND_DEST_ALPHA, PORT_BLEND_INV_DEST_ALPHA,
		PORT_BLEND_DEST_COLOR, PORT_BLEND_INV_DEST_COLOR, PORT_BLEND_SRC_ALPHA_SAT,
		D3DBLEND_CONSTANTCOLOR, PORT_BLEND_INV_CONSTANT_COLOR, D3DBLEND_CONSTANTALPHA, D3DBLEND_INVCONSTANTALPHA
	};
	static DWORD const operations[] = {
		D3DBLENDOP_ADD, PORT_BLEND_OP_MIN, PORT_BLEND_OP_MAX, PORT_BLEND_OP_SUBTRACT, PORT_BLEND_OP_REVERSE_SUBTRACT
	};
	enum
	{
		FACTORS = sizeof(factors) / sizeof(factors[0]),
		OPERATIONS = sizeof(operations) / sizeof(operations[0]),
		QUADS = 2 * FACTORS + 2 * OPERATIONS
	};
	begin_plain_frame();
	D3DDevice_SetRenderState(D3DRS_BLENDCOLOR, 0x80c04010u);
	DWORD seed = 20261215u;
	D3DTexture *random = D3DDevice_CreateTexture2(16, 16, 1, 1, 0, LINEAR_ARGB, D3DRTYPE_TEXTURE);
	fill_random(random, 0, 16, 0, &seed);
	plain_program(MODE_FLAT, FIRST_TEXTURE_REGISTER);
	D3DDevice_SetTexture(0, (D3DBaseTexture *)random);
	/* the ground: four pixels a texel each way */
	sampler_states(0, D3DTEXF_POINT, D3DTADDRESS_WRAP);
	set_text_registers(0.25f, 0.25f);
	glyph(0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 0.0f, 0xffffffff);
	/* the sources: 37/64 of a texel a pixel, the linear filter */
	sampler_states(0, D3DTEXF_LINEAR, D3DTADDRESS_WRAP);
	set_text_registers(37.0f / 64.0f, 37.0f / 64.0f);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
	for (int n = 0; n < QUADS; n++)
	{
		DWORD source = D3DBLEND_SRCALPHA, destination = D3DBLEND_INVSRCALPHA, operation = D3DBLENDOP_ADD;
		if (n < FACTORS)
			source = factors[n];
		else if (n < 2 * FACTORS)
			destination = factors[n - FACTORS];
		else
		{
			int const index = n - 2 * FACTORS;
			if (index < OPERATIONS)
				source = destination = D3DBLEND_ONE;
			operation = operations[index % OPERATIONS];
		}
		D3DDevice_SetRenderState(D3DRS_SRCBLEND, source);
		D3DDevice_SetRenderState(D3DRS_DESTBLEND, destination);
		D3DDevice_SetRenderState(D3DRS_BLENDOP, operation);
		D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, n == QUADS - 1 ? WRITE_COLORS : WRITE_ALL);
		float const x = grid_quad_x(n), y = grid_quad_y(n);
		glyph(x, y, 64.0f, 64.0f, (float)(5 * n), (float)(3 * n), 0xffffffff);
		glyph(x + 16.0f, y + 16.0f, 48.0f, 48.0f, (float)(7 * n), (float)(2 * n), 0xffffffff);
	}
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_ALL);
	D3DDevice_SetTexture(0, NULL);
	sampler_states(0, D3DTEXF_POINT);
	read_frame();
	int most;
	unsigned long apart = frame_apart(&most);
	/* where the host device blends, its unit rounds in steps of its own */
	TEST_CHECK("pixel", "random sources blended over random ground under every blend factor and operation, "
		"the blend colour and a colour write mask among them: the frame the backend drew is the software "
		"path's pixel for pixel where the shaders blend themselves (at most a few steps apart where the "
		"card blends)",
		g_checking && !port_vulkan_blending_shapes() ? most <= 4 : apart == 0);
	D3DResource_Release(random);
	keep_frame_and_present();
}

/* Whether each texel of a quad read through the point filter covers four pixels each way, and the texels differ */
static bool texels_four_pixels_wide(int quad)
{
	long const left = (long)grid_quad_x(quad), top = (long)grid_quad_y(quad);
	bool differ = false;
	for (long y = 0; y < 64; y++)
		for (long x = 0; x < 64; x++)
		{
			if (read_pixel(left + x, top + y) != read_pixel(left + x / 4 * 4, top + y / 4 * 4))
				return false;
			differ |= read_pixel(left + x, top + y) != read_pixel(left, top);
		}
	return differ;
}

/* Device format codes from g_texture_hardware_format_table. Y is grey, AY8 uses it for alpha too. */
enum
{
	SWIZZLED_A8 = 0x19, SWIZZLED_Y8 = 0x00, SWIZZLED_AY8 = 0x01, SWIZZLED_A8Y8 = 0x1a,
	SWIZZLED_RGB565 = 0x05, SWIZZLED_ARGB1555 = 0x02, SWIZZLED_ARGB4444 = 0x04, SWIZZLED_XRGB8888 = 0x07,
	FORMAT_DXT3 = 0x0e, FORMAT_DXT5 = 0x0f,
	LINEAR_A8 = 0x1f, LINEAR_Y8 = 0x13, LINEAR_AY8 = 0x1b, LINEAR_A8Y8 = 0x20,
	LINEAR_RGB565 = 0x11, LINEAR_ARGB1555 = 0x10, LINEAR_XRGB8888 = 0x1e
};
static constexpr DWORD random_formats[] = {
	SWIZZLED_A8, SWIZZLED_Y8, SWIZZLED_AY8, SWIZZLED_A8Y8,
	SWIZZLED_RGB565, SWIZZLED_ARGB1555, SWIZZLED_ARGB4444, SWIZZLED_XRGB8888, D3DFMT_A8R8G8B8,
	FORMAT_DXT1, FORMAT_DXT3, FORMAT_DXT5, FORMAT_P8,
	/* The first nine again in rows. */
	LINEAR_A8, LINEAR_Y8, LINEAR_AY8, LINEAR_A8Y8,
	LINEAR_RGB565, LINEAR_ARGB1555, LINEAR_A4R4G4B4, LINEAR_XRGB8888, LINEAR_ARGB
};
enum
{
	FRACTION_FORMATS = 13, FORMAT_COUNT = sizeof(random_formats) / sizeof(random_formats[0]),
	FORMAT_QUADS = 2 * FORMAT_COUNT, MIN_AVERAGE_LIT_PER_QUAD = 64 * 60
};
static_assert(random_formats[FRACTION_FORMATS - 1] == FORMAT_P8 && random_formats[FRACTION_FORMATS] == LINEAR_A8,
	"The formats in rows follow all others");

/* Create a palette of random colors. The caller releases it.
   Call this before making the textures, which continue the same random sequence. */
static D3DPalette *make_random_palette(DWORD &seed)
{
	D3DPalette *palette = D3DDevice_CreatePalette2(D3DPALETTE_256);
	D3DCOLOR *colors = D3DPalette_Lock2(palette, 0);
	for (DWORD i = 0; i < PORT_PALETTE_ENTRIES; i++)
	{
		seed = next_scene_seed(seed);
		colors[i] = seed;
	}
	D3DPalette_Unlock(palette);
	return palette;
}

/* Create a 16 x 16 texture in this format and fill it with random bytes, including row padding. The caller releases
   it. Each compressed row holds four rows of texels. */
static inline __attribute__((always_inline)) D3DTexture *fill_random_format_texture(DWORD format, DWORD &seed)
{
	bool const block = format == FORMAT_DXT1 || format == FORMAT_DXT3 || format == FORMAT_DXT5;
	D3DTexture *texture = D3DDevice_CreateTexture2(16, 16, 1, 1, 0, (D3DFORMAT)format, D3DRTYPE_TEXTURE);
	D3DLOCKED_RECT locked;
	D3DTexture_LockRect(texture, 0, &locked, NULL, 0);
	for (DWORD at = 0; at < (DWORD)locked.Pitch * (block ? 4u : 16u); at++)
	{
		seed = next_scene_seed(seed);
		((BYTE *)locked.pBits)[at] = (BYTE)(seed >> 24);
	}
	D3DTexture_UnlockRect(texture, 0);
	return texture;
}

/* Draw the format through the point filter and then the linear filter in adjacent grid cells. */
static inline __attribute__((always_inline)) void draw_format_pair(int n, D3DPalette *palette, DWORD &seed)
{
	DWORD const format = random_formats[n];
	D3DTexture *texture = fill_random_format_texture(format, seed);
	D3DDevice_SetTexture(0, (D3DBaseTexture *)texture);
	D3DDevice_SetPalette(0, format == FORMAT_P8 ? palette : NULL);
	/* Swizzled and block-compressed textures use fractions of the size. Linear textures use texels. */
	float const scale = n < FRACTION_FORMATS ? 1.0f / 16.0f : 1.0f;
	sampler_states(0, D3DTEXF_POINT, D3DTADDRESS_WRAP);
	set_text_registers(0.25f * scale, 0.25f * scale);
	glyph(grid_quad_x(2 * n), grid_quad_y(2 * n), 64.0f, 64.0f, 0.0f, 0.0f, 0xffffffff);
	sampler_states(0, D3DTEXF_LINEAR, D3DTADDRESS_WRAP);
	set_text_registers(37.0f / 64.0f * scale, 29.0f / 64.0f * scale);
	glyph(grid_quad_x(2 * n + 1), grid_quad_y(2 * n + 1), 64.0f, 64.0f, (float)(5 * n), (float)(3 * n), 0xffffffff);
	D3DDevice_SetTexture(0, NULL);
	D3DDevice_SetPalette(0, NULL);
	D3DResource_Release(texture);
}

/* Compare the frame with memory and check the size of every point-filtered texel. */
static void check_format_frame(void)
{
	int most;
	unsigned long apart = frame_apart(&most), lit = count_lit_pixels();
	TEST_CHECK("pixel", "random texels in each of the game's texture formats but the pairs of bytes (swizzled and linear, the "
		"blocks and the palette among them) through the point and the linear filter: the quads are drawn, and the frame the "
		"backend drew is the software path's pixel for pixel",
		apart == 0 && lit > FORMAT_QUADS * MIN_AVERAGE_LIT_PER_QUAD);
	bool wide = true;
	for (int n = 0; n < FORMAT_COUNT; n++)
		if (!texels_four_pixels_wide(2 * n))
		{
			printf("note format 0x%02lx: a texel of its first quad is not four pixels wide\n", (unsigned long)random_formats[n]);
			wide = false;
		}
	TEST_CHECK("pixel", "in each of the game's texture formats a texel read through the point filter covers four pixels "
		"each way, its coordinates in fractions of the size (swizzled) or in texels (linear)", wide);
}

/* Draw a 16 x 16 texture of random bytes in each bitmap format except the byte pairs tested in water_test.cpp.
   Both draws wrap the texture. Point filtering at four pixels per texel isolates each texel. Linear filtering
   off the texel grid checks how neighboring texels are weighted.

   With HALO2_PORT_VULKAN_TEXTURE_BYTES=1 the backend keeps these as images of bytes, and its shaders divide each
   channel by its own divisor (255, 63, 31 or 15) */
static void draw_texture_formats(void)
{
	begin_plain_frame();
	DWORD seed = 20261216u;
	D3DPalette *palette = make_random_palette(seed);
	plain_program(MODE_FLAT, FIRST_TEXTURE_REGISTER);
	for (int n = 0; n < FORMAT_COUNT; n++)
		draw_format_pair(n, palette, seed);
	sampler_states(0, D3DTEXF_POINT);
	read_frame();
	check_format_frame();
	D3DResource_Release(palette);
	keep_frame_and_present();
}

#endif
