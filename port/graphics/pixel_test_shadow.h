/* port/graphics/pixel_test_shadow.h tests how the game's light passes draw and read shadow maps.
   Start with the two calls in pixel_test_stages.h's draw_stage_frame. test_shadow_map stores known depths
   using w and checks the shadow comparisons. test_light_pass_depth checks the game's depth states on z,
   then checks clipping at the eye's plane with depth disabled. */
#ifndef PORT_GRAPHICS_PIXEL_TEST_SHADOW_H
#define PORT_GRAPHICS_PIXEL_TEST_SHADOW_H

#include "pixel_test_memory.h"

/* port_pixel_kind_counts reports mismatched texture types and shadow stages per draw.
   VOLUME_PIXELS and SHADOW_PIXELS count lookups by the software path. */
enum
{
	FLAT_AS_CUBE, VOLUME_AS_FLAT, FLAT_AS_VOLUME, VOLUME_PIXELS, VOLUME_AS_CUBE,
	SHADOW_STAGES, SHADOW_PIXELS, PIXEL_KINDS
};

enum { SHADOW_NEVER = 0x200 };

/* a shadow map of 64 x 32 over the memory of a linear texture: a depth surface, with the header render_target_create
   makes, and the color target that surface_select_with_viewport puts over the same memory
   (g_render_shadow_map_color_surface) */
struct shadow_target
{
	D3DTexture *memory;
	D3DSurface depth, color_target;
};

/* Allocate the map and put both surface headers over its memory. */
static void make_shadow_target(shadow_target *target)
{
	memset(target, 0, sizeof(*target));
	target->memory = D3DDevice_CreateTexture2(64, 32, 1, 1, 0, LINEAR_ARGB, D3DRTYPE_TEXTURE);
	make_depth_and_color_targets(&target->depth, &target->color_target,
		target->memory ? target->memory->Data : 0, 64, 32);
}

/* A map of two depths for the reads: the depth cleared to 1.0, then a quad over the map's left half under the depth test
   on w, so that its words hold W itself. No color is written, as in render mode 10 (_render_mode_shadow_casters). That
   mode's own depth test, on z, is test_light_pass_depth's */
static void draw_shadow_quad(shadow_target *target, float w)
{
	D3DDevice_SetTexture(0, NULL);
	D3DDevice_SetRenderTarget(&target->color_target, &target->depth);
	set_viewport(0, 0, 64, 32);
	D3DDevice_Clear(0, NULL, CLEAR_DEPTH | CLEAR_STENCIL, 0, 1.0f, 0);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, D3DZB_USEW);
	D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
	plain_program(0, VERTEX_COLOR_REGISTER);
	quad(0, 0, 32, 32, w, w, 0xffffffff);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_ALL);
	restore_back_buffer();
}

/* Checks that the device accepts both a depth target and a color target at the game's shadow map address in physical
   memory, below the device's window. Only the surface headers are read. port_surface_taken gives 1 for a depth target
   and 2 for a color target in rows. */
static void test_shadow_surface_in_game_memory(void)
{
	static D3DSurface game_depth, game_color;
	enum { SIDE = 128 };   /* 128 words per row give a pitch of 512 bytes. */
	make_depth_and_color_targets(&game_depth, &game_color, 0x02b1b000, SIDE, SIDE);
	TEST_CHECK("pixel", "a shadow map's depth surface in the game's own physical memory (entry 9's "
		"place in the game, below the device's window) is taken as a depth target, as a color target "
		"there is", port_surface_taken(&game_depth) == 1 && port_surface_taken(&game_color) == 2);
}

struct shadow_read
{
	float u, v, depth, q;
	DWORD filter, comparison, mode, color;
};

enum { SHADOW_SAMPLE_WIDTH = 6, SHADOW_SAMPLE_HEIGHT = 8, SHADOW_SAMPLE_STEP = 8 };

/* Draw the samples across row 110 and mark their expected colors. Only change states that differ between draws. */
static inline __attribute__((always_inline)) void draw_shadow_reads(D3DTexture *map, int left,
	shadow_read const *reads, int count)
{
	D3DDevice_SetTexture(0, (D3DBaseTexture *)map);
	for (int i = 0; i < count; i++, left += SHADOW_SAMPLE_STEP)
	{
		shadow_read const &sample = reads[i];
		if (i == 0 || sample.mode != reads[i - 1].mode)
			plain_program(sample.mode, FIRST_TEXTURE_REGISTER);
		if (i == 0 || sample.filter != reads[i - 1].filter)
			sampler_states(0, sample.filter);
		if (i == 0 || sample.comparison != reads[i - 1].comparison)
			D3DDevice_SetRenderState(D3DRS_SHADOWFUNC, sample.comparison);
		float const place[4][4] = { { sample.u, sample.v, sample.depth, sample.q } };
		coordinate_quad((float)left, 110, (float)(left + SHADOW_SAMPLE_WIDTH), 110 + SHADOW_SAMPLE_HEIGHT, place);
		expect_rectangle(left, 110, left + SHADOW_SAMPLE_WIDTH, 110 + SHADOW_SAMPLE_HEIGHT, 0xffffffffu, sample.color);
	}
	D3DDevice_SetRenderState(D3DRS_SHADOWFUNC, SHADOW_NEVER);
}

/* Checks eight reads of the map. They follow render mode 11 (_render_mode_shadow_receivers), which reads it on stage 0
   with the compare "greater" (shadow_compare_states_begin) and texture mode 2, the light programs' own. The seventh
   read has the compare "never" and the last is under mode 1. The first two coordinates are in texels,
   the third is a depth in the depth word's steps. Divide all three by the fourth coordinate, q. */
static void test_shadow_reads(D3DTexture *map)
{
	unsigned long kinds[PIXEL_KINDS], kinds_after[PIXEL_KINDS];
	port_pixel_kind_counts(kinds);
	static shadow_read const reads[] = {
		/* In front of and behind the quad at depth 4000. */
		{ 10.5f, 10.5f, 3000, 1, D3DTEXF_POINT, D3DCMP_GREATER, MODE_VOLUME, 0xffffffffu },
		{ 10.5f, 10.5f, 5000, 1, D3DTEXF_POINT, D3DCMP_GREATER, MODE_VOLUME, 0 },
		/* Just in front of the clear depth, then exactly at it. */
		{ 50.5f, 20.5f, 16777000, 1, D3DTEXF_POINT, D3DCMP_GREATER, MODE_VOLUME, 0xffffffffu },
		{ 50.5f, 20.5f, DEPTH_STEPS, 1, D3DTEXF_POINT, D3DCMP_GREATER, MODE_VOLUME, 0 },
		/* Dividing by q = 2 gives the first sample again. */
		{ 21, 21, 6000, 2, D3DTEXF_POINT, D3DCMP_GREATER, MODE_VOLUME, 0xffffffffu },
		/* The linear filter gives the lit texel at column 32 a quarter of the weight. */
		{ 31.75f, 10.5f, 5000, 1, D3DTEXF_LINEAR, D3DCMP_GREATER, MODE_VOLUME, 0x40404040u },
		{ 10.5f, 10.5f, 3000, 1, D3DTEXF_POINT, SHADOW_NEVER, MODE_VOLUME, 0 },
		{ 10.5f, 10.5f, 3000, 1, D3DTEXF_POINT, D3DCMP_GREATER, MODE_FLAT, 0xffffffffu }
	};
	enum { SAMPLES = sizeof(reads) / sizeof(reads[0]) };
	draw_shadow_reads(map, 262, reads, SAMPLES);
	bool same = drawn_as_expected("shadow map");
	port_pixel_kind_counts(kinds_after);
	/* all eight draws are counted, and each of a quad's 6 x 8 pixels where the software path reads it (with the
	   backend alone it reads none, as the shaders compare) */
	TEST_CHECK("pixel", "a shadow map read under D3DRS_SHADOWFUNC: the texel's depth greater than the third "
		"coordinate over q gives 1, else 0, compared at each texel before the linear filter weighs them, and "
		"the function never gives 0, under mode 2 as the game reads it and under mode 1 (each draw counted, "
		"and each pixel the software path reads)",
		same && kinds_after[SHADOW_STAGES] == kinds[SHADOW_STAGES] + SAMPLES &&
			(g_drawing && !g_checking ? kinds_after[SHADOW_PIXELS] == kinds[SHADOW_PIXELS] :
				kinds_after[SHADOW_PIXELS] >= kinds[SHADOW_PIXELS] +
					SAMPLES * SHADOW_SAMPLE_WIDTH * SHADOW_SAMPLE_HEIGHT));
}

/* The map drawn again, its quad at w 6000, and read by two draws with no lock between, as the game's light passes do.
   On a card with compute shaders the backend makes the map's raw depths from the depth image once: the second draw
   reads what the first had made, as the map is unchanged. No image comes to the memory for the reads */
static void test_shadow_map_drawn_again(shadow_target *target, D3DTexture *map)
{
	enum { RAW_MADE, RAW_IN_MEMORY, RAW_REUSED, DEPTH_WORDS_REUSED, RAW_COUNTS };
	unsigned long raw_before[RAW_COUNTS], raw_after[RAW_COUNTS];
	unsigned long targets_before[PORT_BACKEND_COUNTS], targets_after[PORT_BACKEND_COUNTS];
	port_vulkan_shadow_raw_counts(raw_before);
	port_backend_counts(targets_before);
	draw_shadow_quad(target, 6000);
	/* In front of and behind the new depth of 6000. */
	static shadow_read const again[] = {
		{ 10.5f, 10.5f, 5000, 1, D3DTEXF_POINT, D3DCMP_GREATER, MODE_VOLUME, 0xffffffffu },
		{ 10.5f, 10.5f, 7000, 1, D3DTEXF_POINT, D3DCMP_GREATER, MODE_VOLUME, 0 }
	};
	draw_shadow_reads(map, 326, again, sizeof(again) / sizeof(again[0]));
	port_vulkan_shadow_raw_counts(raw_after);
	port_backend_counts(targets_after);
	bool again_same = drawn_as_expected("shadow map drawn again");
	TEST_CHECK("pixel", g_computing ? "a shadow map drawn again and read with no lock between: in front of its "
		"new depth lit, behind it 0; its raw depths made on the host device once for the two draws, with "
		"no image copied to the memory for the reads" : "a shadow map drawn again and read with no lock "
		"between: in front of its new depth lit, behind it 0",
		again_same && (g_computing ? raw_after[RAW_MADE] == raw_before[RAW_MADE] + 1 &&
			raw_after[RAW_REUSED] == raw_before[RAW_REUSED] + 1 &&
			raw_after[RAW_IN_MEMORY] == raw_before[RAW_IN_MEMORY] &&
			targets_after[COPIES_BACK] == targets_before[COPIES_BACK] :
			raw_after[RAW_MADE] == raw_before[RAW_MADE]));
	printf("note the shadow map read again: raw depths made on the host device %lu, read again unchanged "
		"%lu, left to the memory %lu, images copied to the memory %lu\n", raw_after[RAW_MADE] - raw_before[RAW_MADE],
		raw_after[RAW_REUSED] - raw_before[RAW_REUSED], raw_after[RAW_IN_MEMORY] - raw_before[RAW_IN_MEMORY],
		targets_after[COPIES_BACK] - targets_before[COPIES_BACK]);
}

/* Checks that a shadow map's words hold the drawn depth and the cleared depth. Then runs the tests of the map's address
   in the game, of its reads and of a map drawn again. The level's light passes make and read their maps this way. */
static void test_shadow_map(void)
{
	static shadow_target target;
	static D3DTexture map;
	make_shadow_target(&target);
	memset(&map, 0, sizeof(map));
	map.Common = TEXTURE_ONE_REFERENCE;
	map.Data = target.depth.Data;
	map.Format = target.depth.Format;
	map.Size = target.depth.Size;
	draw_shadow_quad(&target, 4000);
	D3DTexture *memory = target.memory;
	/* the depth words in the memory: 4000 where the quad was drawn, the clear's elsewhere */
	bool words = false;
	if (memory)
	{
		D3DLOCKED_RECT locked;
		D3DTexture_LockRect(memory, 0, &locked, NULL, 0);
		DWORD const *row10 = locked_row(locked, 10);
		DWORD const *row20 = locked_row(locked, 20);
		words = row10[10] == (4000u << 8) && row10[31] == (4000u << 8) && row10[32] == CLEARED_DEPTH &&
			row20[50] == CLEARED_DEPTH;
		D3DTexture_UnlockRect(memory, 0);
	}
	TEST_CHECK("pixel", "a shadow map: the depth surface of the game's own format (0x2e) is drawn into with "
		"color writes off, through a color target over the same memory: its words hold the quad's depth "
		"and the clear's", memory != NULL && words);
	test_shadow_surface_in_game_memory();
	test_shadow_reads(&map);
	test_shadow_map_drawn_again(&target, &map);
	D3DDevice_SetTexture(0, NULL);
	if (memory)
		D3DResource_Release(memory);
}

/* The word at a pixel, through a lock (0 when there is no memory) */
static DWORD locked_pixel_word(D3DTexture *texture, int x, int y)
{
	if (!texture)
		return 0;
	D3DLOCKED_RECT locked;
	D3DTexture_LockRect(texture, 0, &locked, NULL, 0);
	DWORD word = locked_row(locked, y)[x];
	D3DTexture_UnlockRect(texture, 0);
	return word;
}

/* Whether a word holds this depth, or one at most WITHIN steps from it, and the stencil 0 */
static bool depth_near(DWORD word, double depth, double within)
{
	double got = (double)(word >> 8);
	return (word & 0xffu) == 0 && got >= depth - within && got <= depth + within;
}

/* Prints a named checksum of all the words in the 64 x 32 target. test.py expects the same checksum in every
   run. For the caster tests the backend's depth on z must match the software path word for word.
   The eye-plane test checks color words with depth disabled. */
static void print_locked_words(D3DTexture *texture, char const *name)
{
	if (!texture)
		return;
	D3DLOCKED_RECT locked;
	D3DTexture_LockRect(texture, 0, &locked, NULL, 0);
	DWORD sum = PORT_HASH32;
	for (int y = 0; y < 32; y++)
		sum = checksum_step(sum, checksum((BYTE const *)locked_row(locked, y), 64 * sizeof(DWORD)));
	D3DTexture_UnlockRect(texture, 0);
	printf("depth words %s %08lx\n", name, (unsigned long)sum);
}

/* Send a white vertex at window coordinates x and y with window depth z and the given w.
   The window transform multiplies clip-space z by 16777215 and divides by w.
   Undo that transform to get the clip-space z that set_colored_window_vertex takes. */
static void caster_corner(float x, float y, float z, float w)
{
	set_colored_window_vertex(x, y, z * w / DEPTH_STEPS, w, 0xffffffffu);
}

/* A quad at w 1 whose window z goes from z_left to z_right */
static void caster_quad(float x0, float y0, float x1, float y1, float z_left, float z_right)
{
	D3DDevice_Begin(D3DPT_QUADLIST);
	caster_corner(x0, y0, z_left, 1.0f);
	caster_corner(x1, y0, z_right, 1.0f);
	caster_corner(x1, y1, z_right, 1.0f);
	caster_corner(x0, y1, z_left, 1.0f);
	D3DDevice_End();
}

/* Checks how D3DRS_DEPTHCLIPCONTROL handles a caster whose depth crosses zero. The value 1 leaves out pixels with
   negative depth. The value 0x10 holds their depth at zero. */
static void test_caster_depth_range(shadow_target *target)
{
	D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 1);
	caster_quad(0, 0, 32, 8, -4000000.0f, 12000000.0f);
	D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 0x10);
	caster_quad(0, 8, 32, 16, -4000000.0f, 12000000.0f);
	bool range = locked_pixel_word(target->memory, 2, 4) == CLEARED_DEPTH &&
		depth_near(locked_pixel_word(target->memory, 20, 4), -4000000.0 + 20.5 * 500000.0, 64.0) &&
		depth_near(locked_pixel_word(target->memory, 31, 4), -4000000.0 + 31.5 * 500000.0, 64.0) &&
		locked_pixel_word(target->memory, 2, 12) == 0 &&
		depth_near(locked_pixel_word(target->memory, 20, 12), -4000000.0 + 20.5 * 500000.0, 64.0);
	TEST_CHECK("pixel", "the light passes' depth range: with the depth test on z, D3DRS_DEPTHCLIPCONTROL 1 "
		"(shadow_map_states_begin) leaves out the pixels whose depth lies before 0, and 0x10 holds them at 0",
		target->memory != NULL && range);
	print_locked_words(target->memory, "range");
}

/* A triangle across the eye's plane, as a light's casters reach behind the light. A and B are at w 2, at 36, 18 and 60,
   18 in the window; C is behind the eye, at w -2.

   Each corner's z before the division is w - 1, so the depth is 16777215 (1 - 1/w). It reaches 0 at w 1, and there the
   triangle must be cut: at window y 26, from x 30 to 66. What is left lies below A and B, in rows 18 to 25, and 1/w
   runs evenly from 0.5 to 1 over them. Uncut the triangle would cover the rows above A and B instead, up to C's own
   window place at 48, 2 */
static void test_caster_behind_the_light(shadow_target *target)
{
	D3DDevice_Clear(0, NULL, CLEAR_DEPTH | CLEAR_STENCIL, 0, 1.0f, 0);
	D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 1);
	D3DDevice_Begin(D3DPT_TRIANGLELIST);
	set_colored_window_vertex(36.0f, 18.0f, 1.0f, 2.0f, 0xffffffffu);
	set_window_vertex(60.0f, 18.0f, 1.0f, 2.0f);
	set_window_vertex(48.0f, 2.0f, -3.0f, -2.0f);
	D3DDevice_End();
	bool behind = locked_pixel_word(target->memory, 48, 10) == CLEARED_DEPTH &&
		locked_pixel_word(target->memory, 48, 28) == CLEARED_DEPTH &&
		depth_near(locked_pixel_word(target->memory, 48, 22), DEPTH_STEPS * (1.0 - (0.5 + 0.5 * 4.5 / 8.0)), 256.0) &&
		depth_near(locked_pixel_word(target->memory, 48, 18), DEPTH_STEPS * (1.0 - (0.5 + 0.5 * 0.5 / 8.0)), 256.0);
	TEST_CHECK("pixel", "a caster across the light's own plane (a corner behind the eye) is cut where its "
		"depth reaches 0, before the division: the rows its corner behind the eye would reach are left "
		"alone, and the part in front holds its depth", target->memory != NULL && behind);
	print_locked_words(target->memory, "behind");
}

/* Checks the constant and slope-dependent depth offsets on flat and slanted casters. With the offset off, as
   shadow_map_states_end leaves it, the next flat quad must keep its original depth. */
static void test_caster_depth_offset(shadow_target *target)
{
	D3DDevice_Clear(0, NULL, CLEAR_DEPTH | CLEAR_STENCIL, 0, 1.0f, 0);
	D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 1);
	set_depth_offset(550.0f, 2.0f);
	caster_quad(0, 0, 64, 8, 1000000.0f, 1000000.0f);
	caster_quad(0, 8, 64, 16, 2000000.0f, 2064000.0f);
	D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 0);
	caster_quad(0, 16, 64, 24, 3000000.0f, 3000000.0f);
	bool offset = depth_near(locked_pixel_word(target->memory, 10, 4), 1000550.0, 1.0) &&
		depth_near(locked_pixel_word(target->memory, 10, 12), 2000000.0 + 10.5 * 1000.0 + 2550.0, 2.0) &&
		depth_near(locked_pixel_word(target->memory, 50, 12), 2000000.0 + 50.5 * 1000.0 + 2550.0, 2.0) &&
		depth_near(locked_pixel_word(target->memory, 10, 20), 3000000.0, 1.0) &&
		locked_pixel_word(target->memory, 10, 28) == CLEARED_DEPTH;
	TEST_CHECK("pixel", "the light passes' depth offset (shadow_map_states_begin: D3DRS_SOLIDOFFSETENABLE 1, the "
		"offset 550.0, the slope 2.0): a caster's depth is written 550 plus twice its change across a "
		"pixel further, and not once the offset is off (shadow_map_states_end)", target->memory != NULL && offset);
	print_locked_words(target->memory, "offset");
}

/* Return true if over 600 pixels have caster depths and every other word is still clear. */
static bool slanted_depths_match(D3DTexture *texture)
{
	if (!texture)
		return false;
	D3DLOCKED_RECT locked;
	D3DTexture_LockRect(texture, 0, &locked, NULL, 0);
	int drawn = 0, cleared = 0;
	for (int y = 0; y < 32; y++)
	{
		DWORD const *row = locked_row(locked, y);
		for (int x = 0; x < 64; x++)
		{
			DWORD const word = row[x];
			if (word == CLEARED_DEPTH)
				cleared++;
			else if ((word & 0xffu) == 0 && (word >> 8) > 1000000u && (word >> 8) < 4000000u)
				drawn++;
		}
	}
	D3DTexture_UnlockRect(texture, 0);
	return drawn > 600 && drawn + cleared == 64 * 32;
}

/* Slanted casters whose depths fall between the 24-bit steps, as the light's own do: two triangles over one another,
   the corners of each at three w, with the offset on. The offset's amounts are those that test_caster_depth_offset
   sets, so that test must run first. Every run must write the same words (print_locked_words) */
static void test_slanted_casters(shadow_target *target)
{
	D3DDevice_Clear(0, NULL, CLEAR_DEPTH | CLEAR_STENCIL, 0, 1.0f, 0);
	D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 1);
	D3DDevice_Begin(D3DPT_TRIANGLELIST);
	caster_corner(1.3f, 0.7f, 1234567.3f, 1.3f);
	caster_corner(63.1f, 5.9f, 2345678.9f, 2.7f);
	caster_corner(9.6f, 31.2f, 3456789.1f, 0.9f);
	caster_corner(0.4f, 30.8f, 2800000.7f, 1.1f);
	caster_corner(62.7f, 1.5f, 1500000.3f, 2.1f);
	caster_corner(58.2f, 31.6f, 1999999.9f, 1.7f);
	D3DDevice_End();
	D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 0);
	bool const depths = slanted_depths_match(target->memory);
	TEST_CHECK("pixel", "slanted casters through 1/w with the depth offset: their depths written between "
		"the corners' (the rest of the map at the clear)", depths);
	print_locked_words(target->memory, "slanted");
}

/* Return true if the rows above the triangle are clear and the five samples below its top match. */
static bool eye_pixels_match(D3DTexture *texture)
{
	if (!texture)
		return false;
	D3DLOCKED_RECT locked;
	D3DTexture_LockRect(texture, 0, &locked, NULL, 0);
	bool clear_above = true;
	for (int y = 0; y < 18; y++)
	{
		DWORD const *row = locked_row(locked, y);
		for (int x = 0; x < 64; x++)
			if (row[x] != 0)
				clear_above = false;
	}
	bool const match = clear_above && locked_row(locked, 22)[48] == 0xffffffffu &&
		locked_row(locked, 30)[48] == 0xffffffffu && locked_row(locked, 31)[30] == 0xffffffffu &&
		locked_row(locked, 26)[8] == 0 && locked_row(locked, 30)[20] == 0;
	D3DTexture_UnlockRect(texture, 0);
	return match;
}

/* Checks that triangles are clipped at the eye's plane even with the depth test off. The same memory serves as
   a color target alone. The corners are in window coordinates.
   Clipping the triangle from test_caster_behind_the_light near w = 0 makes it widen from row 18 to the bottom.
   It covers nothing above row 18. Without clipping it covers (48, 10).
   The triangle wholly behind the eye would cover (16, 8). The device skips it and the triangle with a NaN for w
   at one corner. */
static void test_eye_plane_without_depth(shadow_target *target)
{
	D3DDevice_SetRenderTarget(&target->color_target, NULL);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 0);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_ALL);
	D3DDevice_Clear(0, NULL, CLEAR_COLOR, 0, 1.0f, 0);
	volatile float zero = 0.0f;
	float const no_number = zero / zero;
	enum { EYE_CUT, EYE_PLACELESS, EYE_COUNTS };
	unsigned long eye_before[EYE_COUNTS], eye_after[EYE_COUNTS];
	port_eye_counts(eye_before);
	D3DDevice_Begin(D3DPT_TRIANGLELIST);
	caster_corner(36.0f, 18.0f, 8000000.0f, 2.0f);
	caster_corner(60.0f, 18.0f, 8000000.0f, 2.0f);
	caster_corner(48.0f, 2.0f, 8000000.0f, -2.0f);
	caster_corner(4.0f, 4.0f, 8000000.0f, -1.0f);
	caster_corner(28.0f, 4.0f, 8000000.0f, -1.0f);
	caster_corner(16.0f, 14.0f, 8000000.0f, -1.0f);
	caster_corner(2.0f, 22.0f, 8000000.0f, 1.0f);
	caster_corner(14.0f, 22.0f, 8000000.0f, 1.0f);
	caster_corner(8.0f, 30.0f, 8000000.0f, no_number);
	D3DDevice_End();
	port_eye_counts(eye_after);
	bool const eye = eye_pixels_match(target->memory) &&
		eye_after[EYE_CUT] == eye_before[EYE_CUT] + 2 && eye_after[EYE_PLACELESS] == eye_before[EYE_PLACELESS] + 1;
	TEST_CHECK("pixel", "with no depth test, a triangle across the eye's plane is cut where w nears 0 "
		"(drawn from its corners in front, not through infinity), and those wholly behind the eye or "
		"with a corner of no number are left out (two cut, one of no place)", eye);
	print_locked_words(target->memory, "eye");
}

/* Runs five tests of drawing casters into one shadow map. The first four use the light passes' depth states, as render
   mode 10 (_render_mode_shadow_casters) does: the depth test on z (D3DRS_ZENABLE 1) and no color written.
   shadow_map_states_begin also sets D3DRS_DEPTHCLIPCONTROL, to 1 or, for an object's own shadow, to 0x10. It turns the
   depth offset on too, 550.0 with the slope 2.0. The last test turns the depth test off and writes color. */
static void test_light_pass_depth(void)
{
	static shadow_target target;
	make_shadow_target(&target);
	D3DDevice_SetRenderTarget(&target.color_target, &target.depth);
	set_viewport(0, 0, 64, 32);
	D3DDevice_Clear(0, NULL, CLEAR_DEPTH | CLEAR_STENCIL, 0, 1.0f, 0);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
	D3DDevice_SetTexture(0, NULL);
	plain_program(0, VERTEX_COLOR_REGISTER);
	test_caster_depth_range(&target);
	test_caster_behind_the_light(&target);
	test_caster_depth_offset(&target);
	test_slanted_casters(&target);
	test_eye_plane_without_depth(&target);
	D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 0);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, D3DCULL_CCW);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_ALL);
	restore_back_buffer();
	if (target.memory)
		D3DResource_Release(target.memory);
}

#endif
