/* port/graphics/pixel_test_shadow.h: pixel_test.cpp's shadow maps: drawn as the light passes draw them, with their depth
   states, and read through the depth compare. */
#ifndef PORT_GRAPHICS_PIXEL_TEST_SHADOW_H
#define PORT_GRAPHICS_PIXEL_TEST_SHADOW_H

#include "pixel_test.h"

/* a shadow map of 64 x 32 over the memory of a linear texture: the headers the game's render_target_create builds for
   its depth surface (format 0x12e29: texture_pack_format's alternate kind, 0x2e, linear, with the packed size word),
   and the colour target surface_select_with_viewport puts over the same memory (g_render_shadow_map_color_surface:
   format 0x11229) */
struct shadow_target
{
	D3DTexture *memory;
	D3DSurface depth, colour;
};

static void make_shadow_target(shadow_target *target)
{
	memset(target, 0, sizeof(*target));
	target->memory = D3DDevice_CreateTexture2(64, 32, 1, 1, 0, (D3DFORMAT)0x12, D3DRTYPE_TEXTURE);
	target->depth.Common = 0x50001;
	target->depth.Data = target->memory ? target->memory->Data : 0;
	target->depth.Format = 0x12e29;
	target->depth.Size = (3u << 24) | (31u << 12) | 63u;
	target->colour = target->depth;
	target->colour.Format = 0x11229;
}

/* as render mode 10 draws: the depth cleared to 1.0, colour writes off, a quad over the map's left half (the depth
   test on w, less or equal, written) */
static void draw_shadow_quad(shadow_target *target, float w)
{
	D3DDevice_SetTexture(0, NULL);
	D3DDevice_SetRenderTarget(&target->colour, &target->depth);
	set_viewport(0, 0, 64, 32);
	D3DDevice_Clear(0, NULL, 1 | 2, 0, 1.0f, 0);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 2);
	D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
	plain_program(0, 4);
	quad(0, 0, 32, 32, w, w, 0xffffffff);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
	D3DDevice_SetRenderTarget(g_back, g_depth);
	set_viewport(0, 0, g_width, g_height);
}

/* The game's own entry 9 lies in its physical memory, below the device's window, as its colour targets do (128 x 128
   at 0x02b1b000 in the menus); only the headers are read here */
static void test_shadow_surface_in_game_memory(void)
{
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

/* As render mode 11 reads the map: on stage 0 under D3DRS_SHADOWFUNC 0x204 (shadow_compare_states_begin) and mode 2
   (the game's light programs: PSTextureModes 0x22), at the coordinates in texels and the third coordinate (over q) in
   depth units; the last read under mode 1 */
static void test_shadow_reads(D3DTexture *map)
{
	unsigned long kinds[7], kinds_after[7];
	port_pixel_kind_counts(kinds);
	plain_program(2, 8);
	sampler_states(0, 1);
	D3DDevice_SetTexture(0, (D3DBaseTexture *)map);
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
	bool same = drawn_as_expected("shadow map");
	port_pixel_kind_counts(kinds_after);
	/* each draw counted; each pixel the software path reads counted (none with the backend alone: its shaders
	   compare) */
	TEST_CHECK("pixel", "a shadow map read under D3DRS_SHADOWFUNC: the texel's depth greater than the third "
		"coordinate over q gives 1, else 0, compared at each texel before the linear filter weighs them, and "
		"the function never gives 0, under mode 2 as the game reads it and under mode 1 (each draw counted, "
		"and each pixel the software path reads)",
		same && kinds_after[5] == kinds[5] + 8 &&
			(g_drawing && !g_checking ? kinds_after[6] == kinds[6] : kinds_after[6] >= kinds[6] + 8 * 36));
}

/* The map drawn again (the quad at w 6000 now) and read with no lock between, as the game's light passes do: in front
   of 6000 lit, behind it 0, and two draws reading it. With the backend on, its raw depths are made from the depth
   image on the host device once (the second draw reads what the first made: the map is unchanged), and no image comes
   to the memory for the reads */
static void test_shadow_map_drawn_again(shadow_target *target, D3DTexture *map)
{
	unsigned long raw_before[4], raw_after[4], targets_before[8], targets_after[8];
	port_vulkan_shadow_raw_counts(raw_before);
	port_backend_counts(targets_before);
	draw_shadow_quad(target, 6000);
	plain_program(2, 8);
	sampler_states(0, 1);
	D3DDevice_SetTexture(0, (D3DBaseTexture *)map);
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
	TEST_CHECK("pixel", g_computing ? "a shadow map drawn again and read with no lock between: in front of its "
		"new depth lit, behind it 0; its raw depths made on the host device once for the two draws, with "
		"no image copied to the memory for the reads" : "a shadow map drawn again and read with no lock "
		"between: in front of its new depth lit, behind it 0",
		again_same && (g_computing ? raw_after[0] == raw_before[0] + 1 && raw_after[2] == raw_before[2] + 1 &&
			raw_after[1] == raw_before[1] && targets_after[4] == targets_before[4] :
			raw_after[0] == raw_before[0]));
	printf("note the shadow map read again: raw depths made on the host device %lu, read again unchanged "
		"%lu, left to the memory %lu, images copied to the memory %lu\n", raw_after[0] - raw_before[0],
		raw_after[2] - raw_before[2], raw_after[1] - raw_before[1], targets_after[4] - targets_before[4]);
}

/* A shadow map, as the level's light passes make and read one */
static void test_shadow_map(void)
{
	static shadow_target target;
	static D3DTexture map;
	make_shadow_target(&target);
	memset(&map, 0, sizeof(map));
	map.Common = 0x40001;
	map.Data = target.depth.Data;
	map.Format = target.depth.Format;
	map.Size = target.depth.Size;
	draw_shadow_quad(&target, 4000);
	D3DTexture *memory = target.memory;
	/* the depth words in the memory: 4000 where the quad was drawn, the clear's 0xffffff elsewhere, the stencil 0 */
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
	test_shadow_surface_in_game_memory();
	test_shadow_reads(&map);
	test_shadow_map_drawn_again(&target, &map);
	D3DDevice_SetTexture(0, NULL);
	if (memory)
		D3DResource_Release(memory);
}

/* The depth word at a pixel (0 when there is no memory) */
static DWORD depth_word(D3DTexture *texture, int x, int y)
{
	if (!texture)
		return 0;
	D3DLOCKED_RECT locked;
	D3DTexture_LockRect(texture, 0, &locked, NULL, 0);
	DWORD word = ((DWORD const *)((BYTE const *)locked.pBits + y * locked.Pitch))[x];
	D3DTexture_UnlockRect(texture, 0);
	return word;
}

static bool depth_near(DWORD word, double depth, double within)
{
	double got = (double)(word >> 8);
	return (word & 0xffu) == 0 && got >= depth - within && got <= depth + within;
}

/* The checksum of every depth word, for test.py, which wants the same from every run (the backend's depth on z is the
   software path's word for word) */
static void print_depth_words(D3DTexture *texture, char const *name)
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

/* A corner at a window place, window z and w (the test's window registers: z times 16777215 over w) */
static void caster_corner(float x, float y, float z, float w)
{
	D3DDevice_SetVertexDataColor(9, 0xffffffffu);
	D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (x - 320.5f) * w / 320.0f, (y - 240.5f) * w / -240.0f,
		z * w / 16777215.0f, w);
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

/* The depth range: rows 0 to 7, the window z from -4,000,000 at the left edge to 12,000,000 at x 32 (500,000 a pixel,
   0 at x 8), under 1: the pixels before 0 are left out; rows 8 to 15 the same under 0x10: held at 0 */
static void test_caster_depth_range(shadow_target *target)
{
	D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 1);
	caster_quad(0, 0, 32, 8, -4000000.0f, 12000000.0f);
	D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 0x10);
	caster_quad(0, 8, 32, 16, -4000000.0f, 12000000.0f);
	bool range = depth_word(target->memory, 2, 4) == 0xffffff00u && depth_near(depth_word(target->memory, 20, 4),
		-4000000.0 + 20.5 * 500000.0, 64.0) && depth_near(depth_word(target->memory, 31, 4),
		-4000000.0 + 31.5 * 500000.0, 64.0) && depth_word(target->memory, 2, 12) == 0 &&
		depth_near(depth_word(target->memory, 20, 12), -4000000.0 + 20.5 * 500000.0, 64.0);
	TEST_CHECK("pixel", "the light passes' depth range: with the depth test on z, D3DRS_DEPTHCLIPCONTROL 1 "
		"(shadow_map_states_begin) leaves out the pixels whose depth lies before 0, and 0x10 holds them at 0",
		target->memory != NULL && range);
	print_depth_words(target->memory, "range");
}

/* A triangle across the eye's plane, as a light's casters reach behind the light: A and B at w 2 (window 36, 18 and
   60, 18), C at w -2 (behind the eye), each corner's z before the division w - 1, so the window z is 16777215 (1 -
   1/w): 0 at w 1, where the cut lies (window y 26, from x 30 to 66). C's own window place is 48, 2: drawn as it is,
   the triangle would cover the rows above A and B; cut, it covers the rows from 18 to 26 below them, its depth
   16777215 (1 - 1/w) with 1/w even on the screen (0.5 at row 18, 1 at row 26) */
static void test_caster_behind_the_light(shadow_target *target)
{
	D3DDevice_Clear(0, NULL, 1 | 2, 0, 1.0f, 0);
	D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 1);
	float const ax = (36.0f - 320.5f) * 2.0f / 320.0f, bx = (60.0f - 320.5f) * 2.0f / 320.0f;
	float const top = (18.0f - 240.5f) * 2.0f / -240.0f;
	float const cx = (48.0f - 320.5f) * -2.0f / 320.0f, cy = (2.0f - 240.5f) * -2.0f / -240.0f;
	D3DDevice_Begin(D3DPT_TRIANGLELIST);
	D3DDevice_SetVertexDataColor(9, 0xffffffffu);
	D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, ax, top, 1.0f, 2.0f);
	D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, bx, top, 1.0f, 2.0f);
	D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, cx, cy, -3.0f, -2.0f);
	D3DDevice_End();
	bool behind = depth_word(target->memory, 48, 10) == 0xffffff00u && depth_word(target->memory, 48, 28) == 0xffffff00u &&
		depth_near(depth_word(target->memory, 48, 22), 16777215.0 * (1.0 - (0.5 + 0.5 * 4.5 / 8.0)), 256.0) &&
		depth_near(depth_word(target->memory, 48, 18), 16777215.0 * (1.0 - (0.5 + 0.5 * 0.5 / 8.0)), 256.0);
	TEST_CHECK("pixel", "a caster across the light's own plane (a corner behind the eye) is cut where its "
		"depth reaches 0, before the division: the rows its corner behind the eye would reach are left "
		"alone, and the part in front holds its depth", target->memory != NULL && behind);
	print_depth_words(target->memory, "behind");
}

/* The depth offset: a flat quad at 1,000,000 (rows 0 to 7) is written 550 further; a quad at 2,000,000 rising 1,000 a
   pixel across x (rows 8 to 15) 550 plus twice 1,000 further; with the offset off again (shadow_map_states_end), a
   flat quad at 3,000,000 (rows 16 to 23) as it is */
static void test_caster_depth_offset(shadow_target *target)
{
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
	caster_quad(0, 0, 64, 8, 1000000.0f, 1000000.0f);
	caster_quad(0, 8, 64, 16, 2000000.0f, 2064000.0f);
	D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 0);
	caster_quad(0, 16, 64, 24, 3000000.0f, 3000000.0f);
	bool offset = depth_near(depth_word(target->memory, 10, 4), 1000550.0, 1.0) &&
		depth_near(depth_word(target->memory, 10, 12), 2000000.0 + 10.5 * 1000.0 + 2550.0, 2.0) &&
		depth_near(depth_word(target->memory, 50, 12), 2000000.0 + 50.5 * 1000.0 + 2550.0, 2.0) &&
		depth_near(depth_word(target->memory, 10, 20), 3000000.0, 1.0) && depth_word(target->memory, 10, 28) == 0xffffff00u;
	TEST_CHECK("pixel", "the light passes' depth offset (shadow_map_states_begin: D3DRS_SOLIDOFFSETENABLE 1, the "
		"offset 550.0, the slope 2.0): a caster's depth is written 550 plus twice its change across a "
		"pixel further, and not once the offset is off (shadow_map_states_end)", target->memory != NULL && offset);
	print_depth_words(target->memory, "offset");
}

/* Slanted casters whose depths fall between the 24-bit steps, as the light's own are: two triangles with corners at
   three w (weighed through 1/w), the offset on, the second over the first under less or equal; the words (printed for
   test.py) are the same in every way, and some pixels of the second kept the first's depth */
static void test_slanted_casters(shadow_target *target)
{
	D3DDevice_Clear(0, NULL, 1 | 2, 0, 1.0f, 0);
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
	int drawn = 0, cleared = 0;
	for (int y = 0; y < 32; y++)
		for (int x = 0; x < 64; x++)
		{
			DWORD word = depth_word(target->memory, x, y);
			if (word == 0xffffff00u)
				cleared++;
			else if ((word & 0xffu) == 0 && (word >> 8) > 1000000u && (word >> 8) < 4000000u)
				drawn++;
		}
	TEST_CHECK("pixel", "slanted casters through 1/w with the depth offset: their depths written between "
		"the corners' (the rest of the map at the clear)", target->memory != NULL && drawn > 600 &&
		drawn + cleared == 64 * 32);
	print_depth_words(target->memory, "slanted");
}

/* The eye's plane with no depth test, the same memory as a colour target alone, the colour written: the triangle
   across the eye above (A and B at w 2, window 36, 18 and 60, 18; C at w -2, its window place 48, 2) is cut where w
   nears 0, so it covers the rows from 18 down (widening to the target's bottom), not those above A and B up to C's
   place; one wholly behind the eye (w -1 at window 4, 4, 28, 4 and 16, 14) and one with a corner of no number (w NaN
   at window 8, 30, the others at w 1 at 2, 22 and 14, 22) are left out. Drawn as they were, the first covered 48, 10
   and the second 16, 8 */
static void test_eye_plane_without_depth(shadow_target *target)
{
	D3DDevice_SetRenderTarget(&target->colour, NULL);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 0);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
	D3DDevice_Clear(0, NULL, 0xf0, 0, 1.0f, 0);
	volatile float zero = 0.0f;
	float const no_number = zero / zero;
	unsigned long eye_before[2], eye_after[2];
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
	int above = 0;
	for (int y = 0; y < 18; y++)
		for (int x = 0; x < 64; x++)
			if (depth_word(target->memory, x, y) != 0)
				above++;
	bool eye = above == 0 && depth_word(target->memory, 48, 22) == 0xffffffffu &&
		depth_word(target->memory, 48, 30) == 0xffffffffu && depth_word(target->memory, 30, 31) == 0xffffffffu &&
		depth_word(target->memory, 8, 26) == 0 && depth_word(target->memory, 20, 30) == 0 &&
		eye_after[0] == eye_before[0] + 2 && eye_after[1] == eye_before[1] + 1;
	TEST_CHECK("pixel", "with no depth test, a triangle across the eye's plane is cut where w nears 0 "
		"(drawn from its corners in front, not through infinity), and those wholly behind the eye or "
		"with a corner of no number are left out (two cut, one of no place)", target->memory != NULL && eye);
	print_depth_words(target->memory, "eye");
}

/* The light passes' depth state, as render mode 10 draws the casters into the shadow map: the depth test on z
   (D3DRS_ZENABLE 1), less or equal, written, colour writes off, through a colour target over the depth surface's
   memory (64 x 32 here). shadow_map_states_begin sets D3DRS_DEPTHCLIPCONTROL to 1 (0x10 when
   g_render_view_storage.flags's bit 4 is set) and the depth offset: D3DRS_SOLIDOFFSETENABLE 1, the offset 550.0 and
   the slope 2.0 */
static void test_light_pass_depth(void)
{
	static shadow_target target;
	make_shadow_target(&target);
	D3DDevice_SetRenderTarget(&target.colour, &target.depth);
	set_viewport(0, 0, 64, 32);
	D3DDevice_Clear(0, NULL, 1 | 2, 0, 1.0f, 0);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
	D3DDevice_SetTexture(0, NULL);
	plain_program(0, 4);
	test_caster_depth_range(&target);
	test_caster_behind_the_light(&target);
	test_caster_depth_offset(&target);
	test_slanted_casters(&target);
	test_eye_plane_without_depth(&target);
	D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 0);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0x901);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
	D3DDevice_SetRenderTarget(g_back, g_depth);
	set_viewport(0, 0, g_width, g_height);
	if (target.memory)
		D3DResource_Release(target.memory);
}

#endif
