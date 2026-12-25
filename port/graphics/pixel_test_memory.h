/* port/graphics/pixel_test_memory.h: pixel_test.cpp's draws that read or write memory another draw, a target or the game
   itself has used: targets read as textures, targets over one another's memory, textures written between draws. */
#ifndef PORT_GRAPHICS_PIXEL_TEST_MEMORY_H
#define PORT_GRAPHICS_PIXEL_TEST_MEMORY_H

#include "pixel_test.h"

/* A render target read as a texture, as the game reads its own (render_target_create makes linear headers over them,
   and later passes read them as textures): a 64 x 32 linear texture whose surface is the target of two clears, then
   drawn on the back buffer on whole pixels, point read, through a program that gives texture 0. With the backend on it
   reads the target's own image, with no copy to the memory. */
static void test_target_read_as_texture(void)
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
	TEST_CHECK("pixel", g_drawing ? "a render target read as a texture: the back buffer holds its two clears, read "
		"from the target's own image" : "a render target read as a texture: the back buffer holds its two clears",
		read && (g_drawing ? after[PORT_VKP_TARGET_READS] > before[PORT_VKP_TARGET_READS] : after[PORT_VKP_TARGET_READS] == 0));
}

/* A render target read as a texture by a draw into that same target, as the game draws over the back buffer with the
   back buffer's own pixels on a stage in every frame of its title menus. The 64 x 32 texture's surface gets the two
   clears again and then a quad over its right half that reads its left half through stage 0; drawn on the back buffer
   after, both halves hold the two clears. With the backend on, the draw reads a copy of the target's image that the
   host device makes: no image comes to the memory for it */
static void test_target_read_into_itself(void)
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
	TEST_CHECK("pixel", g_drawing ? "a render target read as a texture by a draw into that same target: its right half "
		"holds what its left half held, read from a copy of the target's image made on the host device, with no "
		"image copied to the memory for it" : "a render target read as a texture by a draw into that same target: "
		"its right half holds what its left half held",
		read && (g_drawing ? carry_after[5] == carry_before[5] + 1 &&
			(g_checking || targets_after[4] == targets_before[4]) : carry_after[5] == carry_before[5]));
	printf("note a target read by a draw into it: copies made on the host device %lu, images copied to the memory "
		"%lu\n", carry_after[5] - carry_before[5], targets_after[4] - targets_before[4]);
}

/* The depth buffer's memory read as a linear 32-bit colour texture of its own size and pitch, as the title menus' draw
   that reads the back buffer on one stage reads it on another, once a frame: each texel is the depth buffer's word
   there (the 24-bit depth above the stencil byte), read as blue (the stencil), green, red and alpha. The depth and
   stencil are cleared to two values (all of them, then a rectangle), and a 64 x 32 corner of the texture is drawn on
   the back buffer on whole pixels, point read, with no blend and no alpha test: each pixel must hold the word the
   depth buffer's memory holds there, as a lock gives it after. With the backend on the words are made from the depth
   image on the host device: no image comes to the memory for the read (one comes at the lock) */
static void test_depth_buffer_read_as_colours(void)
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
	TEST_CHECK("pixel", g_computing ? "the depth buffer's memory read as a 32-bit colour texture: each pixel holds the "
		"depth buffer's word, the words made from the depth image on the host device, with no image copied to "
		"the memory for the read" : "the depth buffer's memory read as a 32-bit colour texture: each pixel holds "
		"the depth buffer's word",
		read && (g_computing ? made_after[0] == made_before[0] + 1 && targets_after[4] == targets_before[4] :
			made_after[0] == made_before[0]));
	printf("note the depth buffer read as a colour texture: words made on the host device %lu, left to the memory "
		"%lu, images copied to the memory before the lock %lu; %lu pixels wrong (the first %08lx, wanted %08lx)\n",
		made_after[0] - made_before[0], made_after[1] - made_before[1], targets_after[4] - targets_before[4],
		(unsigned long)wrong, (unsigned long)first_got, (unsigned long)first_wanted);
}

/* A depth target's image parked for a colour target over its memory, as the title menus put a 160 x 120 colour target
   over the first light pass's 512 x 512 shadow map in every frame: the memory beneath keeps the depth target's words
   where the colour target does not draw. A 64 x 32 depth target over a texture's memory gets two clears (all of it,
   then a rectangle) and is locked once for its words, then gets the same two clears again; a 64 x 16 colour target
   over the same memory (the depth target's first 16 rows) gets a quad, with no clear. A lock of the memory then holds
   the quad's colour where it drew and the depth target's words everywhere else. With the backend on, the depth image's
   words are carried on the host device when the colour target comes: no image comes to the memory before the lock */
static void test_colour_target_over_depth_target(void)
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
	TEST_CHECK("pixel", g_computing && !g_checking ? "a depth target's image parked for a colour target over its memory: "
		"the memory holds the colour target's quad where it drew and the depth target's words elsewhere, the depth "
		"image's words carried on the host device, with no image copied to the memory before the lock" :
		"a depth target's image parked for a colour target over its memory: the memory holds the colour target's "
		"quad where it drew and the depth target's words elsewhere",
		words && (g_computing && !g_checking ? carried_after == carried_before + 1 &&
			targets_drawn[4] == targets_before[4] : carried_after == carried_before));
	printf("note a depth image parked: words carried on the host device %lu, images copied to the memory before the "
		"lock %lu; %lu words wrong (the first %08lx, wanted %08lx)\n", carried_after - carried_before,
		targets_drawn[4] - targets_before[4], (unsigned long)wrong, (unsigned long)first_got,
		(unsigned long)first_wanted);
}

/* A texture whose bytes are written again between two draws of a frame, through the pointer its lock gave before the
   first (no lock between), as the game may write a texture it reads: each draw reads the bytes the memory held when it
   was drawn. Before the second write the test waits until the device is done with the texture, as the game does before
   it writes over or frees a texture's memory (render_target_release waits while an entry's textures are busy, through
   D3DResource_IsBusy, render_targets_update frees an entry only when none is, and fixup_group_wait_until_idle waits
   through BlockUntilNotBusy); a write with no wait would race the console's own drawing, and the software path's
   queued draws (HALO2_PORT_RASTER_QUEUE) are drawn at that wait. A 64 x 32 linear texture drawn on whole pixels, point
   read, then a row of it and its last texel written, then drawn again beside. With the backend on its image is filled
   at both draws: each texture's bytes are compared at a draw with the copy the backend kept when it last filled the
   image */
static void test_texture_written_between_draws(void)
{
	D3DTexture *texture = D3DDevice_CreateTexture2(64, 32, 1, 1, 0, (D3DFORMAT)0x12, D3DRTYPE_TEXTURE);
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
	TEST_CHECK("pixel", g_drawing ? "a texture written again between two draws of a frame: each draw reads the bytes "
		"it was drawn with, the image filled at both" : "a texture written again between two draws of a frame: each draw reads the bytes it was drawn "
		"with",
		read && (g_drawing ? after[PORT_VKP_UPLOADS] == before[PORT_VKP_UPLOADS] + 2 && compared_after[1] > compared_before[1] && compared_after[3] > 0 :
			after[PORT_VKP_UPLOADS] == before[PORT_VKP_UPLOADS]));
	printf("note a texture written again between two draws: images filled %lu, compares %lu, of them changed %lu, "
		"bytes kept %lu; %lu pixels wrong\n", after[PORT_VKP_UPLOADS] - before[PORT_VKP_UPLOADS], compared_after[0] - compared_before[0],
		compared_after[1] - compared_before[1], compared_after[3], (unsigned long)wrong);
}

/* A busy test marks the tested texture's own memory alone. Two 64 x 32 linear textures, A and B, each drawn on whole
   pixels, point read; then A's busy test answers not busy and A's rows are written with no other wait between (as the
   texture cache fills a block it let go once texture_cache_entry_busy said no, or render_targets_update reuses an
   entry's data); then both drawn again beside. Then a busy test of a header of type 0 over A's last page (A is two
   pages; a common word of one reference, as fixup_group_is_busy's vertex words), other rows of A written (in both
   pages), and both drawn a third time. Each draw reads the bytes the memory holds then. With the backend on, A's image
   is filled at each of its three draws (its bytes compared with the kept copy, changed) and B's once: its second
   draw's compare is left out (the epoch stands for it), and its third compared (the type 0 test moved the whole
   epoch). test.py checks the counts by run (the "busy own" line) */
static void test_busy_test_marks_its_own_memory(void)
{
	D3DTexture *a = D3DDevice_CreateTexture2(64, 32, 1, 1, 0, (D3DFORMAT)0x12, D3DRTYPE_TEXTURE);
	D3DTexture *b = D3DDevice_CreateTexture2(64, 32, 1, 1, 0, (D3DFORMAT)0x12, D3DRTYPE_TEXTURE);
	D3DLOCKED_RECT locked_a, locked_b;
	unsigned long before[PORT_VULKAN_PIXEL_COUNTS], after[PORT_VULKAN_PIXEL_COUNTS], compared_before[4],
		compared_after[4];
	unsigned long long busy_before[4], busy_after[4];
	bool read = false, answers = false;
	DWORD wrong = 0;
	port_vulkan_pixel_counts(before);
	port_vulkan_texture_compare_counts(compared_before);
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
		/* a busy test of a header of type 0 over A's last page (the whole epoch), then other rows of A written */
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
	port_busy_counts(busy_after);
	TEST_CHECK("pixel", g_drawing ? "a busy test, then the tested texture's memory written: each draw reads the bytes "
		"the memory holds (the tested texture's image filled again, the other's not)" : "a busy test, then the "
		"tested texture's memory written: each draw reads the bytes the memory holds",
		answers && read && (g_drawing ? after[PORT_VKP_UPLOADS] == before[PORT_VKP_UPLOADS] + 4 : after[PORT_VKP_UPLOADS] == before[PORT_VKP_UPLOADS]));
	/* compares left out, compares, kept textures marked, busy tests of a texture on its own memory, of type 0 and of
	   any other kind moving the whole epoch */
	printf("busy own %lu %lu %llu %llu %llu %llu\n", compared_after[2] - compared_before[2],
		compared_after[0] - compared_before[0], busy_after[1] - busy_before[1], busy_after[0] - busy_before[0],
		busy_after[2] - busy_before[2], busy_after[3] - busy_before[3]);
	if (wrong)
		printf("note a busy test, then the tested texture's memory written: %lu pixels wrong\n", (unsigned long)wrong);
}

/* A lock is the wait before the game's own writes. A present leaves the memory's epoch where it is, so the lock is all
   that stands between a texture's draw and its next one when the game writes it (every write of the game's own into a
   texture's memory follows a lock in the same function). A 64 x 32 linear texture C, drawn once; then locked as
   bitmap_lock_pixels locks the font cache's glyphs (no unlock after) and a row and a texel written, with no other wait
   or clear before the next draw, and drawn again beside; then locked as placeholder_textures_create does (lock, write,
   unlock), another row written, and drawn a third time. Each draw reads the bytes the memory holds then; with the
   backend on, C's image is filled at each of its three draws */
static void test_lock_waits_for_the_draws(void)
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
	TEST_CHECK("pixel", g_drawing ? "a texture locked and written between two draws, with no other wait: each draw "
		"reads the bytes the memory holds (the image filled at each of the three)" : "a texture locked and written "
		"between two draws, with no other wait: each draw reads the bytes the memory holds",
		read && (g_drawing ? after[PORT_VKP_UPLOADS] == before[PORT_VKP_UPLOADS] + 3 : after[PORT_VKP_UPLOADS] == before[PORT_VKP_UPLOADS]));
	printf("note a texture locked and written between two draws: images filled %lu; %lu pixels wrong\n",
		after[PORT_VKP_UPLOADS] - before[PORT_VKP_UPLOADS], (unsigned long)wrong);
}

/* A target of the test's own: its words, a step apart in a byte at most where a blend or a filter made them */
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

/* A four-corner fan in one colour, at w 1 */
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

/* A swizzled render texture's level as the colour target (small_render_targets_create's two 64 x 64 textures, bitmap
   format 11, surface_select_with_viewport's targets 16, 29 and 17; the title draws four-corner fans into one, the
   format word 0x06610629). Cleared, then a fan of four corners in the vertex colour over columns 8 to 39, rows 8 to
   23, then one added over it and the clear (the blend reads the target's pixels back) over columns 32 to 55, rows 16
   to 39: each word at its pixel's swizzled offset (bitmap_get_swizzled_offsets's order) holds what the pixel's place
   gives, a step apart in a byte at most */
static void test_fans_into_a_swizzled_target(void)
{
	D3DTexture *texture = D3DDevice_CreateTexture2(64, 64, 1, 1, 0, (D3DFORMAT)0x06, D3DRTYPE_TEXTURE);
	D3DSurface *level = texture ? D3DTexture_GetSurfaceLevel2(texture, 0) : NULL;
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
		fan(8.0f, 8.0f, 40.0f, 24.0f, 0xff80c040);
		D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
		D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
		D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
		D3DDevice_SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
		fan(32.0f, 16.0f, 56.0f, 40.0f, 0x00101010);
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
				drawn = words_near(((DWORD const *)locked.pBits)[at], wanted);
			}
		D3DTexture_UnlockRect(texture, 0);
	}
	TEST_CHECK("pixel", "four-corner fans drawn into a swizzled render texture's level (small_render_targets_create's, the "
		"title's): each pixel's word at its swizzled offset, the blend reading the target's words back",
		level != NULL && drawn);
	port_swizzled_shape_counts(64, 64, square_after);
	/* the notes count a swizzled target's draws and clears under its shape. The 64 x 64 level above: two draws and
	   one clear more. Then a 32 x 16 level cleared once, every word the clear's: one clear under 32 x 16, nothing
	   under 16 x 32 and nothing more under 64 x 64 */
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
}

/* The swizzled target's word at a texel after the first three fans (and, later, the game's two texels and the fourth
   fan) */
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

/* The swizzled target, a texture on stage 0, drawn onto the back buffer at x0, 252 */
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

/* The drawing backend clears and draws a swizzled target on an image of its own (in rows; the pixels go to the memory
   in bitmap_get_swizzled_offsets's order when the game or the software path reads them, and come back unswizzled when
   the game has written there), and a later draw reads the level as a texture from that image (the game draws into
   small_render_targets_create's textures and then reads them). A 64 x 64 level cleared, three flat fans over it (a
   wide band, a tall one, so a level read across would show, and a small one with alpha 0x80), then read through the
   point filter onto the back buffer at columns 170 to 233, rows 252 to 315 (free in the stages' frame), one texel a
   pixel (the coordinates in fractions of the size, at the texels' centres). Then the game writes two texels through a
   lock and a fourth fan is drawn, and the level is read again at columns 250 to 313. Each word at its swizzled offset,
   the back buffer the level's texels in rows. With the backend on, the clear and the four draws are its own (with the
   check the software path does the same in memory beside it), and the first read comes from its image with no copy of
   the image to the memory first */
static void test_swizzled_target_read(void)
{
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
		fan(4.0f, 2.0f, 60.0f, 10.0f, 0xff0000ffu);
		fan(6.0f, 12.0f, 14.0f, 62.0f, 0xff00ff00u);
		fan(30.0f, 30.0f, 45.0f, 37.0f, 0x80ff0000u);
		port_backend_counts(targets_before);
		port_vulkan_pixel_counts(stage_before);
		D3DDevice_SetRenderTarget(g_back, g_depth);
		set_viewport(0, 0, g_width, g_height);
		D3DDevice_SetTexture(0, (D3DBaseTexture *)read);
		sampler_states(0, 1);
		plain_program(1, 8);
		draw_swizzled_target(170.0f);
		port_backend_counts(targets_after);
		port_vulkan_pixel_counts(stage_after);
		for (DWORD y = 0; y < 64; y++)
			for (DWORD x = 0; x < 64; x++)
				expect_pixel(170 + x, 252 + y, 0xffffffffu, swizzled_target_word(x, y, false));
		first_read = backend_holds_expected();
		if (!first_read)
			show_difference("a swizzled target read as a texture");
		D3DDevice_SetTexture(0, NULL);
		/* the game's own two texels, through a lock */
		D3DLOCKED_RECT locked;
		D3DTexture_LockRect(read, 0, &locked, NULL, 0);
		for (DWORD y = 0; y < 64; y++)
			for (DWORD x = 0; x < 64; x++)
				if (!words_near(((DWORD const *)locked.pBits)[swizzled(x, y, 64, 64)], swizzled_target_word(x, y, false)))
					words_right = false;
		((DWORD *)locked.pBits)[swizzled(50, 9, 64, 64)] = 0xff123456u;
		((DWORD *)locked.pBits)[swizzled(1, 60, 64, 64)] = 0xff654321u;
		D3DTexture_UnlockRect(read, 0);
		/* a fourth fan over them, and the level read again */
		D3DDevice_SetRenderTarget(read_level, NULL);
		set_viewport(0, 0, 64, 64);
		plain_program(0, 4);
		fan(40.0f, 44.0f, 48.0f, 52.0f, 0xffffff00u);
		D3DDevice_SetRenderTarget(g_back, g_depth);
		set_viewport(0, 0, g_width, g_height);
		D3DDevice_SetTexture(0, (D3DBaseTexture *)read);
		plain_program(1, 8);
		draw_swizzled_target(250.0f);
		D3DDevice_SetTexture(0, NULL);
		for (DWORD y = 0; y < 64; y++)
			for (DWORD x = 0; x < 64; x++)
				expect_pixel(250 + x, 252 + y, 0xffffffffu, swizzled_target_word(x, y, true));
		second_read = backend_holds_expected();
		if (!second_read)
			show_difference("a swizzled target written by the game, drawn again and read");
		D3DTexture_LockRect(read, 0, &locked, NULL, 0);
		for (DWORD y = 0; y < 64; y++)
			for (DWORD x = 0; x < 64; x++)
				if (!words_near(((DWORD const *)locked.pBits)[swizzled(x, y, 64, 64)], swizzled_target_word(x, y, true)))
					words_right = false;
		D3DTexture_UnlockRect(read, 0);
		/* what the back buffer holds there from here on, so a fault here fails these checks alone */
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
		read_level != NULL && (g_drawing ?
			kinds_after[0] == kinds_before[0] + 4 && kinds_after[1] == kinds_before[1] + 1 &&
			kinds_after[2] == kinds_before[2] && kinds_after[3] == kinds_before[3] &&
			stage_after[PORT_VKP_TARGET_READS] == stage_before[PORT_VKP_TARGET_READS] + 1 && targets_after[4] == targets_before[4] :
			kinds_after[0] == kinds_before[0] && kinds_after[1] == kinds_before[1] &&
			kinds_after[2] == kinds_before[2] + 4 && kinds_after[3] == kinds_before[3] + 1));
	printf("note swizzled read: backend draws %lu, clears %lu, software draws %lu, clears %lu; the first "
		"read: target reads %lu, copies back %lu\n", kinds_after[0] - kinds_before[0],
		kinds_after[1] - kinds_before[1], kinds_after[2] - kinds_before[2], kinds_after[3] - kinds_before[3],
		stage_after[PORT_VKP_TARGET_READS] - stage_before[PORT_VKP_TARGET_READS], targets_after[4] - targets_before[4]);
	if (read_level)
		D3DResource_Release(read_level);
	g_swizzled_read = read;
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0x901);
	D3DDevice_SetRenderTarget(g_back, g_depth);
	set_viewport(0, 0, g_width, g_height);
}

/* The shared block's word at an index after the three draws */
static DWORD shared_block_word(DWORD i)
{
	DWORD x = i % 160, y = i / 160, sx = i % 128, sy = i / 128;
	if (x < 16 && y >= 60 && y < 64)
		return 0xff7722aau;
	if (i < 128 * 128 && sx >= 100 && sx < 120 && sy >= 100 && sy < 110)
		return 0xff11ee55u;
	return (x >= 10 && x < 150 && y >= 5 && y < 20) ? 0xffc08040u : 0xff203040u;
}

/* Targets that share memory, as the second level's frames use them: over one block (a 160 x 120 linear texture's
   76,800 bytes) a 160 x 120 colour target and a 128 x 128 one from the same address (the game's render surfaces lie
   over memory the texture cache lends, render_target_create_temporary). The first is cleared and gets a quad; the
   second, with no clear, gets a quad of its own, so its other pixels are the first target's bytes as its own rows hold
   them (160 pixels a row against 128); then the first again, with a third quad over what the second left. The memory,
   read through a lock at the end, holds every word where the three draws and the clear put it. With the drawing
   backend on, the pixels go from one target's image to the next on the host device: no image is copied back to the
   memory before the lock, each image is parked and taken up again, and the first target, cleared whole at its first
   use, is not filled from the memory */
static void test_targets_that_share_memory(void)
{
	D3DTexture *block = D3DDevice_CreateTexture2(160, 120, 1, 1, 0, (D3DFORMAT)0x12, D3DRTYPE_TEXTURE);
	static D3DSurface wide_target, square_target;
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
			if (!words_near(((DWORD const *)locked.pBits)[i], shared_block_word(i)))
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
		block != NULL && (g_drawing && !g_checking ?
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

#endif
