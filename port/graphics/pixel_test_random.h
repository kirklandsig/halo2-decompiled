/* port/graphics/pixel_test_random.h: pixel_test.cpp's frames of random draws: large triangles, the texel filter, the blend
   and the texture formats. The test has no copy of these: the backend's frame must be the software path's, pixel for
   pixel. */
#ifndef PORT_GRAPHICS_PIXEL_TEST_RANDOM_H
#define PORT_GRAPHICS_PIXEL_TEST_RANDOM_H

#include "pixel_test.h"

/* a cleared frame drawn on through the game's own program, with every test and the blend off */
static void begin_plain_frame(void)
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
}

/* 300 triangles with corners anywhere within 2,600 pixels of the window, on sixteenths of a pixel, each corner at its
   own w, each added to the target as 6 in one colour part. No copy: the frame the backend drew must be the software
   path's, pixel for pixel; a pixel one path covers and the other does not would be 6 apart */
static void draw_large_triangles(void)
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
	read_frame();
	int most;
	unsigned long apart = frame_apart(&most), covered = 0;
	for (DWORD y = 0; y < g_height; y++)
		for (DWORD x = 0; x < g_width; x++)
			covered += (read_pixel(x, y) & 0xffffff) != 0;
	TEST_CHECK("pixel", "300 large triangles (corners up to 2,600 pixels outside the window, each at its own w) "
		"cover most of the window, and the frame the backend drew is the software path's pixel for pixel",
		apart == 0 && covered > g_width * g_height / 2);
	/* the frame as it was read back is the test's copy of it (the frame file of a run with no frame number holds the
	   last frame) */
	memcpy(g_expected, g_read, g_width * g_height * 4);
	present();
}

/* Texels of random bytes read through the linear and the point filters at places between them, under the four address
   modes, magnified and minified (two levels weighed), with the alpha test at its reference in half the draws. The
   coordinates step by 37/1024 or 37/256 of the size a pixel (37/64 or 2 5/16 texels), so both paths have exactly the
   same places and the filter's weights are sixty-fourths: a weighed texel's byte often lies half-way between two
   steps, where a filter that rounds its own way lands on the other side. No copy: the frame the backend drew must be
   the software path's, pixel for pixel */
static void draw_filtered_texels(void)
{
	begin_plain_frame();
	/* a swizzled 16 x 16 texture with its five levels and a linear 16 x 16 one, every byte random */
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
	D3DLOCKED_RECT locked;
	D3DTexture_LockRect(linear, 0, &locked, NULL, 0);
	for (DWORD y = 0; y < 16; y++)
		for (DWORD x = 0; x < 16; x++)
		{
			seed = seed * 1664525u + 1013904223u;
			((DWORD *)((BYTE *)locked.pBits + y * locked.Pitch))[x] = seed;
		}
	D3DTexture_UnlockRect(linear, 0);
	plain_program(1, 8);
	static DWORD const addresses[4] = { 3, 1, 2, 4 };
	for (int row = 0; row < 6; row++)
	{
		/* rows 0 and 1 magnified (37/64 texel a pixel), 2 and 3 minified (2 5/16: levels 1 and 2 weighed), each with
		   the linear filters, then with the alpha test (greater than 0x80); row 4 the point filters, magnified and
		   minified; row 5 the linear texture, its coordinates in texels */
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
				/* the linear texture: the coordinates in texels, 37/64 of a texel a pixel */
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
				/* and the other half of the row: the filter the read does not take linear (so the read must take the
				   right one) */
				D3DDevice_SetTextureStageState(0, D3DTSS_MAGFILTER, i & 1 ? 2 : 1);
				D3DDevice_SetTextureStageState(0, D3DTSS_MINFILTER, i & 1 ? 1 : 2);
				glyph(x + 320.0f, 16.0f + 76.0f * (float)row, 64, 64, -8, -5, 0xffffffff);
			}
		}
	}
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
	D3DDevice_SetTexture(0, NULL);
	sampler_states(0, 1);
	read_frame();
	int most;
	unsigned long apart = frame_apart(&most), kept_out = 0, drawn = 0;
	/* the glyphs drawn with the alpha test (rows 1 and 3) */
	for (DWORD y = 92; y < 308; y++)
		for (DWORD x = 20; x < 312; x++)
			if ((x - 20) % 76 < 64 && (y < 156 || y >= 244))
				read_pixel(x, y) == 0xff000000u ? kept_out++ : drawn++;
	TEST_CHECK("pixel", "random texels through the linear and point filters between texels, under the four "
		"address modes, magnified and minified (two levels weighed), with and without the alpha test: the "
		"alpha test keeps some pixels out and lets others through, and the frame the backend drew is the "
		"software path's pixel for pixel",
		apart == 0 && kept_out > 1000 && drawn > 1000);
	memcpy(g_expected, g_read, g_width * g_height * 4);
	D3DResource_Release(levels);
	D3DResource_Release(linear);
	present();
}

/* A ground of random bytes (a random linear texture through the point filter, every part written), then over it the
   same texture through the linear filter off its texel grid (so the source's parts lie between the byte steps),
   blended under each source factor (the destination's one less the source alpha), each destination factor (the
   source's the source alpha), each operation with both factors one and with the two alpha factors, the blend colour's
   factors among them, and the last with red, green and blue written alone; each quad drawn twice, the second over half
   of the first, so a pixel is blended with what the draw before left. No copy: the frame the backend drew must be the
   software path's, pixel for pixel */
static void draw_blends(void)
{
	static DWORD const factors[15] = { 0, 1, 0x300, 0x301, 0x302, 0x303, 0x304, 0x305, 0x306, 0x307, 0x308,
		0x8001, 0x8002, 0x8003, 0x8004 };
	static DWORD const operations[5] = { 0x8006, 0x8007, 0x8008, 0x800a, 0x800b };
	begin_plain_frame();
	D3DDevice_SetRenderState(D3DRS_BLENDCOLOR, 0x80c04010u);
	DWORD seed = 20261215u;
	D3DTexture *random = D3DDevice_CreateTexture2(16, 16, 1, 1, 0, (D3DFORMAT)0x12, D3DRTYPE_TEXTURE);
	D3DLOCKED_RECT locked;
	D3DTexture_LockRect(random, 0, &locked, NULL, 0);
	for (DWORD y = 0; y < 16; y++)
		for (DWORD x = 0; x < 16; x++)
		{
			seed = seed * 1664525u + 1013904223u;
			((DWORD *)((BYTE *)locked.pBits + y * locked.Pitch))[x] = seed;
		}
	D3DTexture_UnlockRect(random, 0);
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
	read_frame();
	int most;
	unsigned long apart = frame_apart(&most);
	/* the host device's blend unit rounds in its own steps: one step apart at most there; none where the shaders
	   blend themselves */
	TEST_CHECK("pixel", "random sources blended over random ground under every blend factor and operation, "
		"the blend colour and a colour write mask among them: the frame the backend drew is the software "
		"path's pixel for pixel where the shaders blend themselves (at most a few steps apart where the "
		"card blends)",
		g_checking && !port_vulkan_blending_shapes() ? most <= 4 : apart == 0);
	memcpy(g_expected, g_read, g_width * g_height * 4);
	D3DResource_Release(random);
	present();
}

/* Every texture format the game's bitmaps are made in (g_texture_hardware_format_table's device formats, swizzled and
   linear: the alpha alone, the greys, the grey that is the alpha too, alpha above grey, 5-6-5, 1-5-5-5, 4-4-4-4, the
   words with and without alpha, the three block formats and the palette), each a 16 x 16 texture of random bytes (a
   random palette), drawn twice: through the point filter four pixels a texel, and through the linear filter off its
   texel grid, wrapped, so each channel is read alone and weighed. On Vulkan with HALO2_PORT_VULKAN_TEXTURE_BYTES=1
   these are the backend's images of bytes, each channel divided by its own divisor (255, 63, 31 or 15) in the shaders.
   No copy: the frame the backend drew must be the software path's, pixel for pixel */
static void draw_texture_formats(void)
{
	static DWORD const formats[22] = { 0x19, 0x00, 0x01, 0x1a, 0x05, 0x02, 0x04, 0x07, 0x06, 0x0c, 0x0e, 0x0f, 0x0b,
		0x1f, 0x13, 0x1b, 0x20, 0x11, 0x10, 0x1d, 0x1e, 0x12 };
	begin_plain_frame();
	DWORD seed = 20261216u;
	D3DPalette *palette = D3DDevice_CreatePalette2((D3DPALETTESIZE)3);
	D3DCOLOR *colors = D3DPalette_Lock2(palette, 0);
	for (DWORD i = 0; i < 256; i++)
	{
		seed = seed * 1664525u + 1013904223u;
		colors[i] = seed;
	}
	D3DPalette_Unlock(palette);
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
		/* a linear texture's coordinates in texels, a swizzled one's in fractions of its size */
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
	read_frame();
	int most;
	unsigned long apart = frame_apart(&most), lit = 0;
	for (DWORD y = 0; y < g_height; y++)
		for (DWORD x = 0; x < g_width; x++)
			lit += (read_pixel(x, y) & 0xffffffu) != 0;
	TEST_CHECK("pixel", "random texels in each of the game's texture formats (swizzled and linear, the blocks and "
		"the palette among them) through the point and the linear filter: the quads are drawn, and the frame the "
		"backend drew is the software path's pixel for pixel",
		apart == 0 && lit > 44u * 64u * 60u);
	memcpy(g_expected, g_read, g_width * g_height * 4);
	D3DResource_Release(palette);
	present();
}

#endif
