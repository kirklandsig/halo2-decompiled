/* port/graphics/pixel_test_memory.h tests what draws see when targets share memory or the game changes a texture
   between draws. Start in pixel_test.cpp's main at test_target_read_as_texture for reads from color and depth
   targets, overlapping targets, waits, busy tests and locks.
   For swizzled targets and two targets with different row lengths over the same memory, start in
   pixel_test_stages.h's draw_stage_frame at test_fans_into_a_swizzled_target. */
#ifndef PORT_GRAPHICS_PIXEL_TEST_MEMORY_H
#define PORT_GRAPHICS_PIXEL_TEST_MEMORY_H

#include "pixel_test.h"

/* A render target read as a texture, as the game's later passes read the targets of the earlier ones. The surface of a
   64 x 32 linear texture gets two clears; then the texture is drawn on the back buffer, a texel a pixel. The backend
   reads it from the target's own image, with no copy to the memory */
static void test_target_read_as_texture(void)
{
	D3DTexture *texture = D3DDevice_CreateTexture2(64, 32, 1, 1, 0, (D3DFORMAT)LINEAR_32, D3DRTYPE_TEXTURE);
	D3DSurface *level = texture ? D3DTexture_GetSurfaceLevel2(texture, 0) : NULL;
	unsigned long before[PORT_VULKAN_PIXEL_COUNTS], after[PORT_VULKAN_PIXEL_COUNTS];
	bool read = false;
	port_vulkan_pixel_counts(before);
	if (level)
	{
		D3DDevice_SetRenderTarget(level, NULL);
		set_viewport(0, 0, 64, 32);
		D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0xff204080, 1.0f, 0);
		set_viewport(8, 4, 16, 8);
		D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0x80c0a060, 1.0f, 0);
		D3DDevice_SetRenderTarget(g_back, g_depth);
		clear(0xff000000);
		set_text_registers(1.0f, 1.0f);
		text_states();
		D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
		D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_ALL);
		sampler_states(0, D3DTEXF_POINT);
		plain_program(1, SHOW_TEXEL);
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
	TEST_CHECK("pixel", g_drawing ? "a render target read as a texture: the back buffer holds its two clears, read "
		"from the target's own image" : "a render target read as a texture: the back buffer holds its two clears",
		read && (g_drawing ? after[PORT_VKP_TARGET_READS] > before[PORT_VKP_TARGET_READS] :
			after[PORT_VKP_TARGET_READS] == 0));
}

/* A render target read as a texture by a draw into that same target, as the title menus read the back buffer while they
   draw on it, in every frame. A 64 x 32 target gets two clears, and then a quad over its right half that reads its left
   half: both halves must hold the two clears. For the read the backend copies the target's image on the host device;
   but for its check, no image comes to the memory */
static void test_target_read_into_itself(void)
{
	D3DTexture *texture = D3DDevice_CreateTexture2(64, 32, 1, 1, 0, (D3DFORMAT)LINEAR_32, D3DRTYPE_TEXTURE);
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
		D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0xff204080, 1.0f, 0);
		set_viewport(8, 4, 16, 8);
		D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0x80c0a060, 1.0f, 0);
		set_viewport(0, 0, 64, 32);
		set_text_registers(1.0f, 1.0f);
		text_states();
		D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
		D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_ALL);
		sampler_states(0, D3DTEXF_POINT);
		plain_program(1, SHOW_TEXEL);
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
	TEST_CHECK("pixel", g_drawing ? "a render target read as a texture by a draw into that same target: its right half "
		"holds what its left half held, read from a copy of the target's image made on the host device, with no "
		"image copied to the memory for it" : "a render target read as a texture by a draw into that same target: "
		"its right half holds what its left half held",
		read && (g_drawing ? carry_after[5] == carry_before[5] + 1 &&
			(g_checking || targets_after[COPIES_BACK] == targets_before[COPIES_BACK]) : carry_after[5] == carry_before[5]));
	printf("note a target read by a draw into it: copies made on the host device %lu, images copied to the memory "
		"%lu\n", carry_after[5] - carry_before[5], targets_after[COPIES_BACK] - targets_before[COPIES_BACK]);
}

/* The depth buffer's memory read as a colour texture, as the title menus read it once a frame. Each texel is then the
   depth buffer's word: the stencil in the blue, the 24 bits of depth in the green, the red and the alpha.

   The depth and the stencil are cleared to one value and in a rectangle to another, and a 64 x 32 corner is drawn on
   the back buffer, a texel a pixel. Each pixel must hold the word that a lock gives afterwards. On a card with compute
   shaders the backend makes the words from its depth image on the host device: no image comes to the memory before the
   lock */
static void test_depth_buffer_read_as_colours(void)
{
	static D3DTexture words;
	D3DLOCKED_RECT locked;
	unsigned long made_before[2], made_after[2], targets_before[8], targets_after[8];
	bool read = true;
	DWORD wrong = 0, first_got = 0, first_wanted = 0;
	memset(&words, 0, sizeof(words));
	words.Common = TEXTURE_HEADER;
	words.Data = g_depth->Data;
	words.Format = COLOR_LEVEL;
	/* (the pitch in units of 64 bytes, height and width of a linear texture, each less one) */
	words.Size = ((g_width * 4 / 64 - 1) << 24) | ((g_height - 1) << 12) | (g_width - 1);
	port_vulkan_depth_colour_counts(made_before);
	port_backend_counts(targets_before);
	D3DDevice_SetRenderTarget(g_back, g_depth);
	set_viewport(0, 0, g_width, g_height);
	D3DDevice_Clear(0, NULL, CLEAR_DEPTH | CLEAR_STENCIL, 0, 0.25f, 0x5a);
	set_viewport(16, 8, 32, 16);
	D3DDevice_Clear(0, NULL, CLEAR_DEPTH | CLEAR_STENCIL, 0, 0.75f, 0xa5);
	clear(0xff000000);
	set_text_registers(1.0f, 1.0f);
	text_states();
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_ALL);
	sampler_states(0, D3DTEXF_POINT);
	plain_program(1, SHOW_TEXEL);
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
	TEST_CHECK("pixel", g_computing ? "the depth buffer's memory read as a 32-bit colour texture: each pixel holds the "
		"depth buffer's word, the words made from the depth image on the host device, with no image copied to "
		"the memory for the read" : "the depth buffer's memory read as a 32-bit colour texture: each pixel holds "
		"the depth buffer's word",
		read && (g_computing ? made_after[0] == made_before[0] + 1 &&
			targets_after[COPIES_BACK] == targets_before[COPIES_BACK] :
			made_after[0] == made_before[0]));
	printf("note the depth buffer read as a colour texture: words made on the host device %lu, left to the memory "
		"%lu, images copied to the memory before the lock %lu; %lu pixels wrong (the first %08lx, wanted %08lx)\n",
		made_after[0] - made_before[0], made_after[1] - made_before[1],
		targets_after[COPIES_BACK] - targets_before[COPIES_BACK],
		(unsigned long)wrong, (unsigned long)first_got, (unsigned long)first_wanted);
}

struct depth_strip_targets
{
	D3DSurface depth, colour, strip;
};

/* Places the depth target, its matching colour target for the clears and a 16-row strip over the same memory. */
static void make_depth_strip_targets(depth_strip_targets *targets, D3DTexture *memory)
{
	memset(&targets->depth, 0, sizeof(targets->depth));
	targets->depth.Common = SURFACE_HEADER;
	targets->depth.Data = memory ? memory->Data : 0;
	targets->depth.Format = DEPTH_LEVEL;
	targets->depth.Size = (3u << 24) | (31u << 12) | 63u;
	targets->colour = targets->depth;
	targets->colour.Format = COLOR_LEVEL;
	targets->strip = targets->colour;
	targets->strip.Size = (3u << 24) | (15u << 12) | 63u;
}

/* Saves the depth words through a lock, then repeats both clears so the draw sees a fresh depth image. */
static void prepare_depth_words(depth_strip_targets *targets, D3DTexture *memory, DWORD *depth_words)
{
	for (int pass = 0; pass < 2; pass++)
	{
		D3DDevice_SetRenderTarget(&targets->colour, &targets->depth);
		set_viewport(0, 0, 64, 32);
		D3DDevice_Clear(0, NULL, CLEAR_DEPTH | CLEAR_STENCIL, 0, 0.25f, 0x5a);
		set_viewport(16, 8, 32, 16);
		D3DDevice_Clear(0, NULL, CLEAR_DEPTH | CLEAR_STENCIL, 0, 0.75f, 0xa5);
		if (pass == 0)
		{
			D3DLOCKED_RECT locked;
			D3DDevice_SetRenderTarget(g_back, g_depth);
			D3DTexture_LockRect(memory, 0, &locked, NULL, 0);
			for (int y = 0; y < 32; y++)
				memcpy(depth_words + y * 64, (BYTE const *)locked.pBits + y * locked.Pitch, 64 * 4);
			D3DTexture_UnlockRect(memory, 0);
		}
	}
}

/* Draws the colour quad on the strip without clearing the depth words underneath. */
static void draw_colour_quad_on_strip(D3DSurface *strip)
{
	D3DDevice_SetRenderTarget(strip, NULL);
	set_viewport(0, 0, 64, 16);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_ALL);
	D3DDevice_SetTexture(0, NULL);
	set_text_registers(1.0f, 1.0f);
	plain_program(0, SHOW_VERTEX_COLOR);
	solid(8, 2, 24, 6, 0xff3366cc);
	D3DDevice_SetRenderTarget(g_back, g_depth);
	set_viewport(0, 0, g_width, g_height);
}

struct depth_word_errors
{
	DWORD wrong, first_got, first_wanted;
};

/* Returns true if the quad matches within one step per channel, every depth word outside it matches exactly
   and the two saved depth clears give different words. Adds mismatches to errors and records the first
   actual and expected words if the count starts at zero. */
static bool strip_preserves_depth_words(D3DTexture *memory, DWORD const *depth_words, depth_word_errors *errors)
{
	bool words = true;
	D3DLOCKED_RECT locked;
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
				if (!errors->wrong++)
				{
					errors->first_got = got;
					errors->first_wanted = wanted;
				}
				words = false;
			}
		}
	D3DTexture_UnlockRect(memory, 0);
	/* The two depth clears must give different words. */
	return words && depth_words[0] != depth_words[10 * 64 + 20];
}

/* Checks that a colour target over a depth target changes only the words inside its quad.
   In every frame the title menus put a 160 x 120 colour target over the first light pass's shadow map.
   Here the strip covers the first 16 rows of a 64 x 32 target. With compute shaders and the backend's check off,
   the host device carries the depth words without copying an image to memory before the lock. */
static void test_colour_target_over_depth_target(void)
{
	D3DTexture *memory = D3DDevice_CreateTexture2(64, 32, 1, 1, 0, (D3DFORMAT)LINEAR_32, D3DRTYPE_TEXTURE);
	static depth_strip_targets targets;
	static DWORD depth_words[64 * 32];
	unsigned long carried_before = port_vulkan_depth_carried(), carried_after = carried_before;
	unsigned long targets_before[8], targets_drawn[8];
	bool words = memory != NULL;
	depth_word_errors errors = { 0, 0, 0 };
	make_depth_strip_targets(&targets, memory);
	port_backend_counts(targets_before);
	memcpy(targets_drawn, targets_before, sizeof(targets_drawn));
	if (memory)
	{
		prepare_depth_words(&targets, memory, depth_words);
		port_backend_counts(targets_before);
		carried_before = port_vulkan_depth_carried();
		draw_colour_quad_on_strip(&targets.strip);
		carried_after = port_vulkan_depth_carried();
		port_backend_counts(targets_drawn);
		words = strip_preserves_depth_words(memory, depth_words, &errors);
		D3DDevice_SetRenderState(D3DRS_CULLMODE, D3DCULL_CCW);
		plain_program(3, SHOW_TEXEL);
		D3DResource_Release(memory);
	}
	TEST_CHECK("pixel", g_computing && !g_checking ? "a depth target's image parked for a colour target over its memory: "
		"the memory holds the colour target's quad where it drew and the depth target's words elsewhere, the depth "
		"image's words carried on the host device, with no image copied to the memory before the lock" :
		"a depth target's image parked for a colour target over its memory: the memory holds the colour target's "
		"quad where it drew and the depth target's words elsewhere",
		words && (g_computing && !g_checking ? carried_after == carried_before + 1 &&
			targets_drawn[COPIES_BACK] == targets_before[COPIES_BACK] : carried_after == carried_before));
	printf("note a depth image parked: words carried on the host device %lu, images copied to the memory before the "
		"lock %lu; %lu words wrong (the first %08lx, wanted %08lx)\n", carried_after - carried_before,
		targets_drawn[COPIES_BACK] - targets_before[COPIES_BACK], (unsigned long)errors.wrong,
		(unsigned long)errors.first_got, (unsigned long)errors.first_wanted);
}

/* A texture written again between two draws of a frame, through the pointer its first lock gave, with no lock between.
   Each draw must read the bytes the memory held when it was made.

   Before it writes, the test waits until the device is done with the texture (BlockUntilNotBusy). The game waits too
   before it reuses a geometry block (fixup_group_wait_until_idle) or checks for busy targets before freeing them
   (render_target_release). The software path makes its queued draws at that wait.

   A 64 x 32 texture is drawn, a texel a pixel; a row of it and its last texel are written; it is drawn again beside.
   The backend fills its image at both draws, as it compares the texture's bytes after the wait with the copy it kept
   at the last filling */
static void test_texture_written_between_draws(void)
{
	D3DTexture *texture = D3DDevice_CreateTexture2(64, 32, 1, 1, 0, (D3DFORMAT)LINEAR_32, D3DRTYPE_TEXTURE);
	D3DLOCKED_RECT locked;
	unsigned long before[PORT_VULKAN_PIXEL_COUNTS], after[PORT_VULKAN_PIXEL_COUNTS], compared_before[4],
		compared_after[4];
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
		D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_ALL);
		sampler_states(0, D3DTEXF_POINT);
		plain_program(1, SHOW_TEXEL);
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
	TEST_CHECK("pixel", g_drawing ? "a texture written again between two draws of a frame: each draw reads the bytes "
		"it was drawn with, the image filled at both" : "a texture written again between two draws of a frame: each "
		"draw reads the bytes it was drawn with",
		read && (g_drawing ? after[PORT_VKP_UPLOADS] == before[PORT_VKP_UPLOADS] + 2 &&
			compared_after[1] > compared_before[1] && compared_after[3] > 0 :
			after[PORT_VKP_UPLOADS] == before[PORT_VKP_UPLOADS]));
	printf("note a texture written again between two draws: images filled %lu, compares %lu, of them changed %lu, "
		"bytes kept %lu; %lu pixels wrong\n", after[PORT_VKP_UPLOADS] - before[PORT_VKP_UPLOADS],
		compared_after[0] - compared_before[0], compared_after[1] - compared_before[1], compared_after[3],
		(unsigned long)wrong);
}

/* Fills A and B with distinct patterns and keeps the pointer from A's lock for the writes between draws. */
static void fill_busy_textures(D3DTexture *a, D3DTexture *b, D3DLOCKED_RECT *locked_a)
{
	D3DLOCKED_RECT locked_b;
	D3DTexture_LockRect(a, 0, locked_a, NULL, 0);
	D3DTexture_LockRect(b, 0, &locked_b, NULL, 0);
	for (long y = 0; y < 32; y++)
		for (long x = 0; x < 64; x++)
		{
			((DWORD *)((BYTE *)locked_a->pBits + y * locked_a->Pitch))[x] =
				0xff000000u | ((DWORD)x * 4 << 16) | ((DWORD)y * 8 << 8) | 0x20;
			((DWORD *)((BYTE *)locked_b.pBits + y * locked_b.Pitch))[x] =
				0xff000000u | ((DWORD)y * 8 << 16) | ((DWORD)x * 4 << 8) | 0x80;
		}
	D3DTexture_UnlockRect(a, 0);
	D3DTexture_UnlockRect(b, 0);
}

/* Sets up the back buffer to show one texel per pixel without blending. */
static void prepare_busy_texture_draws(void)
{
	D3DDevice_SetRenderTarget(g_back, g_depth);
	clear(0xff000000);
	set_text_registers(1.0f, 1.0f);
	text_states();
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_ALL);
	sampler_states(0, D3DTEXF_POINT);
	plain_program(1, SHOW_TEXEL);
}

/* Draws A above B in the column for this stage of the busy test. */
static void draw_busy_textures(D3DTexture *a, D3DTexture *b, float x)
{
	D3DDevice_SetTexture(0, (D3DBaseTexture *)a);
	glyph(x, 100, 64, 32, 0, 0, 0xffffffff);
	D3DDevice_SetTexture(0, (D3DBaseTexture *)b);
	glyph(x, 200, 64, 32, 0, 0, 0xffffffff);
}

/* Writes every third row of A through the original lock pointer, starting at the given row. */
static void rewrite_busy_rows(D3DLOCKED_RECT const *locked, long row, DWORD colour)
{
	for (long y = row; y < 32; y += 3)
		for (long x = 0; x < 64; x++)
			((DWORD *)((BYTE *)locked->pBits + y * locked->Pitch))[x] = colour + (DWORD)x;
}

/* Counts pixels that differ from A's three successive patterns or B's unchanged pattern. */
static DWORD count_wrong_busy_pixels(void)
{
	DWORD wrong = 0;
	port_backend_read_back_buffer(g_read, g_width * g_height * 4);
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
	return wrong;
}

struct busy_texture_counts
{
	unsigned long pixels[PORT_VULKAN_PIXEL_COUNTS], compared[4];
	unsigned long long busy[4];
};

/* Records the uploads, texture comparisons and memory marked by busy tests. */
static void read_busy_texture_counts(busy_texture_counts *counts)
{
	port_vulkan_pixel_counts(counts->pixels);
	port_vulkan_texture_compare_counts(counts->compared);
	port_busy_counts(counts->busy);
}

/* Checks that a busy test marks only the tested texture's memory, while a test of a type 0 header marks all memory.
   Once the test returns false, the game may reuse the memory, as it does in texture_cache_entry_busy.
   The next draw must read the changed bytes.

   The test draws two 64 x 32 textures, A and B, three times at one texel per pixel. It first draws both as filled.
   It changes rows in A after testing A, then changes more rows after testing a type 0 header as fixup_group_is_busy
   does. Vulkan uploads A on all three draws and B only on the first. With its check off, Vulkan skips the comparison
   with B on the second draw and makes it on the third. frame_tests.py checks the "busy own" counts for each run. */
static void test_busy_test_marks_its_own_memory(void)
{
	D3DTexture *a = D3DDevice_CreateTexture2(64, 32, 1, 1, 0, (D3DFORMAT)LINEAR_32, D3DRTYPE_TEXTURE);
	D3DTexture *b = D3DDevice_CreateTexture2(64, 32, 1, 1, 0, (D3DFORMAT)LINEAR_32, D3DRTYPE_TEXTURE);
	busy_texture_counts before, after;
	bool read = false, answers = false;
	DWORD wrong = 0;
	read_busy_texture_counts(&before);
	if (a && b)
	{
		D3DLOCKED_RECT locked_a;
		fill_busy_textures(a, b, &locked_a);
		prepare_busy_texture_draws();
		draw_busy_textures(a, b, 100);

		answers = D3DResource_IsBusy((D3DResource *)a) == FALSE;
		rewrite_busy_rows(&locked_a, 0, 0xff20a0c0u);
		draw_busy_textures(a, b, 200);

		/* A type 0 header with one reference starts on the second of A's two pages. */
		{
			D3DResource words;
			words.Common = 1;
			words.Data = a->Data + 4096;
			words.Lock = 0;
			answers = answers && D3DResource_IsBusy(&words) == FALSE;
		}
		rewrite_busy_rows(&locked_a, 1, 0xff6040e0u);
		draw_busy_textures(a, b, 300);
		D3DDevice_SetTexture(0, NULL);
		wrong = count_wrong_busy_pixels();
		read = wrong == 0;
		D3DResource_Release(a);
		D3DResource_Release(b);
	}
	read_busy_texture_counts(&after);
	TEST_CHECK("pixel", g_drawing ? "a busy test, then the tested texture's memory written: each draw reads the bytes "
		"the memory holds (the tested texture's image filled again, the other's not)" : "a busy test, then the "
		"tested texture's memory written: each draw reads the bytes the memory holds",
		answers && read && (g_drawing ? after.pixels[PORT_VKP_UPLOADS] == before.pixels[PORT_VKP_UPLOADS] + 4 :
			after.pixels[PORT_VKP_UPLOADS] == before.pixels[PORT_VKP_UPLOADS]));
	/* the compares left out and those made; the kept textures marked; then the busy tests: those that marked a
	   texture's own memory, those of type 0, and those of any other kind that marked all memory */
	printf("busy own %lu %lu %llu %llu %llu %llu\n", after.compared[2] - before.compared[2],
		after.compared[0] - before.compared[0], after.busy[1] - before.busy[1], after.busy[0] - before.busy[0],
		after.busy[2] - before.busy[2], after.busy[3] - before.busy[3]);
	if (wrong)
		printf("note a busy test, then the tested texture's memory written: %lu pixels wrong\n", (unsigned long)wrong);
}

/* What a lock tells the device: the game may write into a texture's memory as soon as it locks it, so a
   lock alone, with no other wait or clear, must make the next draw read the texture anew.

   A 64 x 32 texture is drawn three times, a texel a pixel: as it was filled; after a lock with no unlock and new
   texels, as bitmap_lock_pixels locks the font's; and after a lock, a new row and the unlock, as
   placeholder_textures_create writes. Each draw must read the bytes the memory holds then, and the backend fills the
   texture's image at each */
static void test_lock_waits_for_the_draws(void)
{
	D3DTexture *c = D3DDevice_CreateTexture2(64, 32, 1, 1, 0, (D3DFORMAT)LINEAR_32, D3DRTYPE_TEXTURE);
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
		D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_ALL);
		sampler_states(0, D3DTEXF_POINT);
		plain_program(1, SHOW_TEXEL);
		D3DDevice_SetTexture(0, (D3DBaseTexture *)c);
		glyph(100, 300, 64, 32, 0, 0, 0xffffffff);
		/* bitmap_lock_pixels's way: a lock, a row and a texel written, no unlock */
		D3DTexture_LockRect(c, 0, &locked, NULL, D3DLOCK_NOOVERWRITE);
		for (long x = 0; x < 64; x++)
			((DWORD *)((BYTE *)locked.pBits + 9 * locked.Pitch))[x] = 0xff40e020u + (DWORD)x;
		((DWORD *)((BYTE *)locked.pBits + 30 * locked.Pitch))[2] = 0xffff00ffu;
		glyph(200, 300, 64, 32, 0, 0, 0xffffffff);
		/* placeholder_textures_create's way: a lock, a row written, the unlock */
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
	TEST_CHECK("pixel", g_drawing ? "a texture locked and written between two draws, with no other wait: each draw "
		"reads the bytes the memory holds (the image filled at each of the three)" : "a texture locked and written "
		"between two draws, with no other wait: each draw reads the bytes the memory holds",
		read && (g_drawing ? after[PORT_VKP_UPLOADS] == before[PORT_VKP_UPLOADS] + 3 :
			after[PORT_VKP_UPLOADS] == before[PORT_VKP_UPLOADS]));
	printf("note a texture locked and written between two draws: images filled %lu; %lu pixels wrong\n",
		after[PORT_VKP_UPLOADS] - before[PORT_VKP_UPLOADS], (unsigned long)wrong);
}

/* Whether two pixels are at most one step apart in each byte, as a blend or a filter may leave them */
static bool words_near(DWORD got, DWORD wanted)
{
	for (int shift = 0; shift < 32; shift += 8)
	{
		int a = (int)((got >> shift) & 0xff), b = (int)((wanted >> shift) & 0xff);
		if (a - b > 1 || b - a > 1)
			return false;
	}
	return true;
}

/* A rectangle in one colour, as a fan of four corners at w 1 */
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

/* the clear and the two fans of test_fans_into_a_swizzled_target. Whether each pixel's word is where it belongs */
static bool draw_fans_swizzled(D3DTexture *texture, D3DSurface *level)
{
	bool right = true;
	D3DDevice_SetRenderTarget(level, NULL);
	set_viewport(0, 0, 64, 64);
	D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0xff102030, 1.0f, 0);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_ALL);
	D3DDevice_SetTexture(0, NULL);
	plain_program(0, SHOW_VERTEX_COLOR);
	fan(8.0f, 8.0f, 40.0f, 24.0f, 0xff80c040);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
	D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
	D3DDevice_SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
	fan(32.0f, 16.0f, 56.0f, 40.0f, 0x00101010);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DLOCKED_RECT locked;
	D3DTexture_LockRect(texture, 0, &locked, NULL, 0);
	for (DWORD y = 0; y < 64 && right; y++)
		for (DWORD x = 0; x < 64 && right; x++)
		{
			bool first = x >= 8 && x < 40 && y >= 8 && y < 24, second = x >= 32 && x < 56 && y >= 16 && y < 40;
			DWORD wanted = first ? 0xff80c040u : 0xff102030u;
			if (second)
				wanted += 0x00101010u;
			right = words_near(((DWORD const *)locked.pBits)[swizzled(x, y, 64, 64)], wanted);
		}
	D3DTexture_UnlockRect(texture, 0);
	return right;
}

/* A swizzled texture's level as the colour target, as the title draws fans of four corners into one of the 64 x 64
   textures of small_render_targets_create. The level is cleared; a fan covers columns 8 to 39 of rows 8 to 23; and
   another is added over columns 32 to 55 of rows 16 to 39, a blend that reads the target's pixels back. Each pixel's
   word must lie at its swizzled offset (bitmap_get_swizzled_offsets).

   Then the counts of swizzled targets by their shape: the 64 x 64 level's, and those of a 32 x 16 level that is only
   cleared */
static void test_fans_into_a_swizzled_target(void)
{
	D3DTexture *texture = D3DDevice_CreateTexture2(64, 64, 1, 1, 0, (D3DFORMAT)SWIZZLED_32, D3DRTYPE_TEXTURE);
	D3DSurface *level = texture ? D3DTexture_GetSurfaceLevel2(texture, 0) : NULL;
	bool drawn = level != NULL;
	unsigned long square_before[2], square_after[2];
	port_swizzled_shape_counts(64, 64, square_before);
	if (level)
		drawn = draw_fans_swizzled(texture, level);
	TEST_CHECK("pixel", "four-corner fans drawn into a swizzled render texture's level (small_render_targets_create's, "
		"the title's): each pixel's word at its swizzled offset, the blend reading the target's words back",
		level != NULL && drawn);
	port_swizzled_shape_counts(64, 64, square_after);
	/* the counts: two draws and a clear for the level above. A 32 x 16 level cleared once gives one clear under its
	   own shape, none under 16 x 32 and no more under 64 x 64 */
	D3DTexture *wide = D3DDevice_CreateTexture2(32, 16, 1, 1, 0, (D3DFORMAT)SWIZZLED_32, D3DRTYPE_TEXTURE);
	D3DSurface *wide_level = wide ? D3DTexture_GetSurfaceLevel2(wide, 0) : NULL;
	unsigned long wide_before[2], wide_after[2], tall[2], square_last[2];
	bool cleared = wide_level != NULL;
	port_swizzled_shape_counts(32, 16, wide_before);
	if (wide_level)
	{
		D3DDevice_SetRenderTarget(wide_level, NULL);
		set_viewport(0, 0, 32, 16);
		D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0xff405060, 1.0f, 0);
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
	D3DDevice_SetRenderState(D3DRS_CULLMODE, D3DCULL_CCW);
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
}

enum { AVERAGE_PASSES = 20 };

/* One pass of test_picture_averaged_often: each pixel of a 64 x 32 target gets half the sum of two neighboring texels, the
   one at its own place on stage 0 and the one to the right of it on stage 1 */
static void average_neighbors(D3DTexture *from, D3DSurface *to)
{
	float const xs[4] = { 0.0f, 64.0f, 64.0f, 0.0f }, ys[4] = { 0.0f, 0.0f, 32.0f, 32.0f };
	D3DDevice_SetRenderTarget(to, NULL);
	set_viewport(0, 0, 64, 32);
	for (DWORD stage = 0; stage < 2; stage++)
	{
		D3DDevice_SetTexture(stage, (D3DBaseTexture *)from);
		sampler_states(stage, D3DTEXF_POINT);
	}
	memset(&g_program, 0, sizeof(g_program));
	g_program.PSTextureModes = 1 | 1 << 5;
	g_program.PSCombinerCount = 0x11101;
	g_program.PSRGBInputs[0] = 0x08200920;      /* texel 0 times 1, texel 1 times 1 */
	g_program.PSRGBOutputs[0] = 0xc00 | 6 << 15; /* half their sum */
	g_program.PSFinalCombinerInputsABCD = 0xc;
	g_program.PSFinalCombinerInputsEFG = 0x1c00;
	D3DDevice_SetPixelShaderProgram(&g_program);
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
	{
		D3DDevice_SetVertexData4f(8, xs[i], ys[i], 0.0f, 1.0f);
		D3DDevice_SetVertexData4f(10, xs[i] + 1.0f, ys[i], 0.0f, 1.0f);
		corner(xs[i], ys[i], 1000.0f, 0xffffffff);
	}
	D3DDevice_End();
}

/* A picture averaged again and again, as the game's glow is. A ramp of 64 columns, each a step brighter than the one before,
   goes to and fro between two targets. A pixel's mean always lies halfway between two steps, and is rounded down, so the
   ramp stays as it was. Rounded up, each pass would make it a step brighter. (The columns that the last one, which has no
   neighbor, has reached by then are not compared) */
static void test_picture_averaged_often(void)
{
	D3DTexture *textures[2];
	D3DSurface *levels[2];
	D3DLOCKED_RECT locked;
	bool stays = true;
	for (int i = 0; i < 2; i++)
	{
		textures[i] = D3DDevice_CreateTexture2(64, 32, 1, 1, 0, (D3DFORMAT)LINEAR_32, D3DRTYPE_TEXTURE);
		levels[i] = D3DTexture_GetSurfaceLevel2(textures[i], 0);
	}
	D3DDevice_SetRenderTarget(levels[0], NULL);
	for (DWORD x = 0; x < 64; x++)
	{
		set_viewport(x, 0, 1, 32);
		D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0xff202020u + 0x010101u * x, 1.0f, 0);
	}
	for (int pass = 0; pass < AVERAGE_PASSES; pass++)
		average_neighbors(textures[pass % 2], levels[1 - pass % 2]);
	for (DWORD stage = 0; stage < 2; stage++)
		D3DDevice_SetTexture(stage, NULL);
	D3DDevice_SetRenderTarget(g_back, g_depth);
	set_viewport(0, 0, g_width, g_height);
	D3DTexture_LockRect(textures[AVERAGE_PASSES % 2], 0, &locked, NULL, 0);
	for (DWORD y = 0; y < 32; y++)
		for (DWORD x = 0; x < 64 - AVERAGE_PASSES; x++)
			stays = stays && words_near(((DWORD const *)((BYTE const *)locked.pBits + y * locked.Pitch))[x],
				0xff202020u + 0x010101u * x);
	D3DTexture_UnlockRect(textures[AVERAGE_PASSES % 2], 0);
	for (int i = 0; i < 2; i++)
	{
		D3DResource_Release(levels[i]);
		D3DResource_Release(textures[i]);
	}
	TEST_CHECK("pixel", "a picture averaged twenty times over is no brighter: a mean halfway between two steps is rounded "
		"down", stays);
}

/* The word of test_swizzled_target_read's target at a texel: after the first three fans, or LATER, after the game's two
   texels and the fourth fan */
static DWORD swizzled_target_word(DWORD x, DWORD y, bool later)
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

/* The swizzled target, a texture on stage 0, drawn on the back buffer at X0, 252, a texel a pixel */
static void draw_swizzled_target(float x0)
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

/* The draw and clear counts cover both reads. The copy and texture counts cover only the first read. */
struct swizzled_read_counts
{
	unsigned long kinds[7], targets[8], stage[PORT_VULKAN_PIXEL_COUNTS];
};

/* Clears the level and draws a wide band, a tall band to expose transposed coordinates and a fan with alpha 0x80. */
static void draw_swizzled_pattern(D3DSurface *read_level)
{
	D3DDevice_SetRenderTarget(read_level, NULL);
	set_viewport(0, 0, 64, 64);
	D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0xff204060, 1.0f, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetTexture(0, NULL);
	plain_program(0, SHOW_VERTEX_COLOR);
	fan(4.0f, 2.0f, 60.0f, 10.0f, 0xff0000ffu);
	fan(6.0f, 12.0f, 14.0f, 62.0f, 0xff00ff00u);
	fan(30.0f, 30.0f, 45.0f, 37.0f, 0x80ff0000u);
}

/* Puts the expected rows of texels at the given column in the expected frame. Returns true if the whole
   back buffer passes the frame comparison. */
static bool swizzled_rows_match(DWORD column, bool later, char const *what)
{
	for (DWORD y = 0; y < 64; y++)
		for (DWORD x = 0; x < 64; x++)
			expect_pixel(column + x, 252 + y, 0xffffffffu, swizzled_target_word(x, y, later));
	return drawn_as_expected(what);
}

/* Draws the three fans as a texture in columns 170 to 233. Returns true if the resulting frame passes the
   comparison. Records the target and texture counts around the draw to catch copies back before the first lock. */
static bool read_swizzled_pattern(D3DTexture *read, swizzled_read_counts *before, swizzled_read_counts *after)
{
	port_backend_counts(before->targets);
	port_vulkan_pixel_counts(before->stage);
	D3DDevice_SetRenderTarget(g_back, g_depth);
	set_viewport(0, 0, g_width, g_height);
	D3DDevice_SetTexture(0, (D3DBaseTexture *)read);
	sampler_states(0, D3DTEXF_POINT);
	plain_program(1, SHOW_TEXEL);
	draw_swizzled_target(170.0f);
	port_backend_counts(after->targets);
	port_vulkan_pixel_counts(after->stage);
	bool match = swizzled_rows_match(170, false, "a swizzled target read as a texture");
	D3DDevice_SetTexture(0, NULL);
	return match;
}

/* Compares every locked word at its swizzled offset, keeping any mismatch from the earlier lock. */
static void compare_swizzled_words(D3DLOCKED_RECT const *locked, bool later, bool *words_right)
{
	for (DWORD y = 0; y < 64; y++)
		for (DWORD x = 0; x < 64; x++)
			if (!words_near(((DWORD const *)locked->pBits)[swizzled(x, y, 64, 64)], swizzled_target_word(x, y, later)))
				*words_right = false;
}

/* Checks the first read in memory before writing the game's two texels through the same lock. */
static void edit_swizzled_texels(D3DTexture *read, bool *words_right)
{
	D3DLOCKED_RECT locked;
	D3DTexture_LockRect(read, 0, &locked, NULL, 0);
	compare_swizzled_words(&locked, false, words_right);
	((DWORD *)locked.pBits)[swizzled(50, 9, 64, 64)] = 0xff123456u;
	((DWORD *)locked.pBits)[swizzled(1, 60, 64, 64)] = 0xff654321u;
	D3DTexture_UnlockRect(read, 0);
}

/* Draws the fourth fan and reads the target into columns 250 to 313. Returns true if the frame passes the
   comparison with the fourth fan and both edited texels in place. The fan misses both edits so they must
   still be visible. */
static bool read_edited_swizzled_target(D3DTexture *read, D3DSurface *read_level)
{
	D3DDevice_SetRenderTarget(read_level, NULL);
	set_viewport(0, 0, 64, 64);
	plain_program(0, SHOW_VERTEX_COLOR);
	fan(40.0f, 44.0f, 48.0f, 52.0f, 0xffffff00u);
	D3DDevice_SetRenderTarget(g_back, g_depth);
	set_viewport(0, 0, g_width, g_height);
	D3DDevice_SetTexture(0, (D3DBaseTexture *)read);
	plain_program(1, SHOW_TEXEL);
	draw_swizzled_target(250.0f);
	D3DDevice_SetTexture(0, NULL);
	return swizzled_rows_match(250, true, "a swizzled target written by the game, drawn again and read");
}

/* Copies the two draws into the expected frame so that a fault here fails only the swizzled target checks. */
static void keep_swizzled_draws_in_expected_frame(void)
{
	if (port_backend_read_back_buffer(g_read, g_width * g_height * 4) == g_width * g_height * 4)
		for (DWORD y = 252; y < 316; y++)
			for (DWORD x = 170; x < 314; x++)
				g_expected[y * g_width + x] = read_pixel(x, y);
}

/* Checks that both draws show the level's texels in rows, including the edits and fourth fan on the second draw. */
static void test_back_buffer_shows_swizzled_texels_in_rows(D3DSurface *read_level, bool first_read, bool second_read)
{
	TEST_CHECK("pixel", "a swizzled target cleared and drawn, then read as a texture by a draw on the back "
		"buffer (small_render_targets_create's level): the back buffer the level's texels in rows; written by the game "
		"through a lock, drawn again and read again: its words, the drawn ones' and the fan's",
		read_level != NULL && first_read && second_read);
}

/* Checks that both locks found the words in swizzled order. */
static void test_locks_find_words_at_swizzled_offsets(D3DSurface *read_level, bool words_right)
{
	TEST_CHECK("pixel", "and the level's words, read through a lock after each read, at their swizzled "
		"offsets", read_level != NULL && words_right);
}

/* Checks that the backend reads its own image without a copy back, or that the software path draws when headless. */
static void test_backend_reads_swizzled_image_without_copying_back(D3DSurface *read_level,
	swizzled_read_counts const *before, swizzled_read_counts const *after)
{
	TEST_CHECK("pixel", "with the drawing backend on, a swizzled target's clear and draws are the backend's "
		"own, on its image, and a draw reads the level from that image with no copy to the memory first "
		"(headless: the software path's, in rows)",
		read_level != NULL && (g_drawing ?
			after->kinds[0] == before->kinds[0] + 4 && after->kinds[1] == before->kinds[1] + 1 &&
			after->kinds[2] == before->kinds[2] && after->kinds[3] == before->kinds[3] &&
			after->stage[PORT_VKP_TARGET_READS] == before->stage[PORT_VKP_TARGET_READS] + 1 &&
			after->targets[COPIES_BACK] == before->targets[COPIES_BACK] :
			after->kinds[0] == before->kinds[0] && after->kinds[1] == before->kinds[1] &&
			after->kinds[2] == before->kinds[2] + 4 && after->kinds[3] == before->kinds[3] + 1));
	printf("note swizzled read: backend draws %lu, clears %lu, software draws %lu, clears %lu; the first "
		"read: target reads %lu, copies back %lu\n", after->kinds[0] - before->kinds[0],
		after->kinds[1] - before->kinds[1], after->kinds[2] - before->kinds[2], after->kinds[3] - before->kinds[3],
		after->stage[PORT_VKP_TARGET_READS] - before->stage[PORT_VKP_TARGET_READS],
		after->targets[COPIES_BACK] - before->targets[COPIES_BACK]);
}

/* Checks a swizzled target read as a texture before and after the game writes through a lock.
   The game uses textures from small_render_targets_create this way. The backend keeps the image in rows and
   writes it to memory in swizzled order when the game or the software path reads it there. The next draw must
   pick up what the game wrote. */
static void test_swizzled_target_read(void)
{
	D3DTexture *read = D3DDevice_CreateTexture2(64, 64, 1, 1, 0, (D3DFORMAT)SWIZZLED_32, D3DRTYPE_TEXTURE);
	D3DSurface *read_level = read ? D3DTexture_GetSurfaceLevel2(read, 0) : NULL;
	swizzled_read_counts before = {}, after = {};
	bool words_right = read_level != NULL, first_read = false, second_read = false;
	port_swizzled_counts(before.kinds);
	if (read_level)
	{
		draw_swizzled_pattern(read_level);
		first_read = read_swizzled_pattern(read, &before, &after);
		edit_swizzled_texels(read, &words_right);
		second_read = read_edited_swizzled_target(read, read_level);
		D3DLOCKED_RECT locked;
		D3DTexture_LockRect(read, 0, &locked, NULL, 0);
		compare_swizzled_words(&locked, true, &words_right);
		D3DTexture_UnlockRect(read, 0);
		keep_swizzled_draws_in_expected_frame();
	}
	port_swizzled_counts(after.kinds);
	test_back_buffer_shows_swizzled_texels_in_rows(read_level, first_read, second_read);
	test_locks_find_words_at_swizzled_offsets(read_level, words_right);
	test_backend_reads_swizzled_image_without_copying_back(read_level, &before, &after);
	if (read_level)
		D3DResource_Release(read_level);
	g_swizzled_read = read;
	D3DDevice_SetRenderState(D3DRS_CULLMODE, D3DCULL_CCW);
	D3DDevice_SetRenderTarget(g_back, g_depth);
	set_viewport(0, 0, g_width, g_height);
}

/* test_targets_that_share_memory's block: the word at an index after the clear and the three draws, whose places in it
   go by the row of the target each was drawn on (160 or 128 pixels) */
static DWORD shared_block_word(DWORD i)
{
	DWORD x = i % 160, y = i / 160, sx = i % 128, sy = i / 128;
	if (x < 16 && y >= 60 && y < 64)
		return 0xff7722aau;
	if (i < 128 * 128 && sx >= 100 && sx < 120 && sy >= 100 && sy < 110)
		return 0xff11ee55u;
	return (x >= 10 && x < 150 && y >= 5 && y < 20) ? 0xffc08040u : 0xff203040u;
}

/* the header of a color target of the test's own over a block's memory: PITCH bytes a row */
static void lay_target(D3DSurface *target, D3DTexture const *block, DWORD width, DWORD height, DWORD pitch)
{
	memset(target, 0, sizeof(*target));
	target->Common = SURFACE_HEADER;
	target->Data = block->Data;
	target->Format = COLOR_LEVEL;
	target->Size = ((pitch / 64 - 1) << 24) | ((height - 1) << 12) | (width - 1);
}

/* the clear and the three draws of test_targets_that_share_memory */
static void draw_over_one_block(D3DTexture const *block)
{
	static D3DSurface wide_target, square_target;
	lay_target(&wide_target, block, 160, 120, 640);
	lay_target(&square_target, block, 128, 128, 512);
	D3DDevice_SetRenderTarget(&wide_target, NULL);
	set_viewport(0, 0, 160, 120);
	D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0xff203040, 1.0f, 0);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_ALL);
	D3DDevice_SetTexture(0, NULL);
	plain_program(0, SHOW_VERTEX_COLOR);
	quad(10, 5, 150, 20, 1000, 1000, 0xffc08040);
	D3DDevice_SetRenderTarget(&square_target, NULL);
	set_viewport(0, 0, 128, 128);
	quad(100, 100, 120, 110, 1000, 1000, 0xff11ee55);
	D3DDevice_SetRenderTarget(&wide_target, NULL);
	set_viewport(0, 0, 160, 120);
	quad(0, 60, 16, 64, 1000, 1000, 0xff7722aa);
}

/* whether the block's memory holds every word where the clear and the draws put it */
static bool block_holds_words(D3DTexture *block)
{
	DWORD first_wrong = 0, wrong = 0;
	D3DLOCKED_RECT locked;
	D3DTexture_LockRect(block, 0, &locked, NULL, 0);
	for (DWORD i = 0; i < 160 * 120; i++)
		if (!words_near(((DWORD const *)locked.pBits)[i], shared_block_word(i)) && !wrong++)
			first_wrong = i;
	D3DTexture_UnlockRect(block, 0);
	if (wrong)
		printf("note shared memory: %lu words wrong, the first at word %lu\n", (unsigned long)wrong,
			(unsigned long)first_wrong);
	return wrong == 0;
}

/* Two targets of different shapes over one block of memory, as in the second level's frames, where
   render_target_create_temporary lays targets over memory that the texture cache lends: one of 160 x 120 and one of 128
   x 128, from the same address.

   The first is cleared and gets a quad. The second gets a quad with no clear, so its other pixels are the first one's
   words, 128 to a row. The first gets another quad over what the second left. At the end the memory must hold every
   word where the clear and the three draws put it.

   Without its check the backend carries the pixels from one target's image to the next on the host device: none is
   copied to the memory before the lock. A target's image is parked while the other draws and taken up again, and the
   first use of the first target, a clear of all of it, fills nothing from the memory */
static void test_targets_that_share_memory(void)
{
	D3DTexture *block = D3DDevice_CreateTexture2(160, 120, 1, 1, 0, (D3DFORMAT)LINEAR_32, D3DRTYPE_TEXTURE);
	unsigned long targets_before[8], targets_drawn[8], targets_after[8];
	unsigned long carry_before[7], carry_drawn[7], carry_after[7];
	bool words = false;
	port_backend_counts(targets_before);
	port_vulkan_carry_counts(carry_before);
	memcpy(targets_drawn, targets_before, sizeof(targets_drawn));
	memcpy(targets_after, targets_before, sizeof(targets_after));
	memcpy(carry_drawn, carry_before, sizeof(carry_drawn));
	memcpy(carry_after, carry_before, sizeof(carry_after));
	if (block)
	{
		draw_over_one_block(block);
		port_backend_counts(targets_drawn);
		port_vulkan_carry_counts(carry_drawn);
		D3DDevice_SetRenderTarget(g_back, g_depth);
		set_viewport(0, 0, g_width, g_height);
		words = block_holds_words(block);
		port_backend_counts(targets_after);
		port_vulkan_carry_counts(carry_after);
	}
	TEST_CHECK("pixel", "two targets of different shapes over one block of memory (160 x 120 and 128 x 128, the "
		"second level's), drawn on one after the other: the memory holds every word where the clear and the "
		"three draws put it, the second target's rows over the first's bytes", words);
	TEST_CHECK("pixel", "with the drawing backend on, the pixels go from one target's image to the next on the "
		"host device: two images parked with their pixels carried and two filled over carried bytes, the "
		"first target's image taken up again, its first use (a clear of all of it) not filled, and no image "
		"copied back to the memory before the lock (one at the lock); with the check or headless nothing "
		"is carried",
		block != NULL && (g_drawing && !g_checking ?
			carry_drawn[0] == carry_before[0] + 2 && carry_drawn[1] == carry_before[1] + 2 &&
			carry_drawn[3] == carry_before[3] + 1 && carry_drawn[4] == carry_before[4] + 1 &&
			targets_drawn[COPIES_BACK] == targets_before[COPIES_BACK] &&
			targets_after[COPIES_BACK] == targets_before[COPIES_BACK] + 1 :
			carry_after[0] == carry_before[0] && carry_after[1] == carry_before[1] &&
			carry_after[2] == carry_before[2]));
	printf("note shared memory: parked with pixels carried %lu, filled over carried bytes %lu, carried bytes "
		"to the memory %lu, parked images taken up again %lu, first use a whole clear %lu; copies back "
		"before the lock %lu, at the lock %lu\n", carry_after[0] - carry_before[0],
		carry_after[1] - carry_before[1], carry_after[2] - carry_before[2], carry_after[3] - carry_before[3],
		carry_after[4] - carry_before[4], targets_drawn[COPIES_BACK] - targets_before[COPIES_BACK],
		targets_after[COPIES_BACK] - targets_drawn[COPIES_BACK]);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, D3DCULL_CCW);
	if (block)
		D3DResource_Release(block);
	plain_program(3, SHOW_TEXEL);
}

#endif
