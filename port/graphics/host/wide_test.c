/* Tests how the Vulkan backend writes triangle records, sets corner
   depth and selects shader keys for alpha tests. Start with main for
   the list of checks, test_random_draws for the record comparisons
   and test_corners_depth for the check at each pixel.

   The test compares records written from SSE registers by port_vk_record_wide
   in vulkan/corners_wide.h with records written one number at a time.
   It also checks that looking up corners by vertex index gives the same
   records and counts as supplying whole triangles. Where the lighter
   calculation applies, its corners must match the full calculation bit for bit,
   also where the triangles of a draw share their vertices.

   Each draw has a random pixel state (stages on and off, their texture modes with the
   cube map's and the dot-product reads' among them, sizes, linear or not,
   mip filters, level counts, largest levels and level biases, the depth
   off, on z with and without the depth offset, or on w) and up to 60
   random triangles: most as a level's draws have them, others with one w,
   a w of 0 or below, no area, corners far outside the window, texture
   changes close to where a stage's level passes level 0, and numbers that
   are infinite, huge, tiny or not numbers. The record made one number at a
   time (corners.h's port_vk_record_one) is the reference: every float a shader reads
   must be the same bits (the three corners, the triangle's own numbers,
   its levels on the stages on, its planes on the stages read) and the
   count of triangles past level 0 the same.

   Then the corners' own depth, with the depth on w (port_vk_nearest). It is
   one depth for all three corners, a lower bound on the depth of every pixel. No
   pixel of a triangle may lie before it, however thin the triangle is or
   however far it goes away from the eye, or the card leaves out pixels it
   should draw.

   Each check prints "PASS wide <what>" or "FAIL wide <what>"; the counts
   follow on a line of their own. */

#define _GNU_SOURCE
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../graphics.h"
#include "../graphics_triangles_internal.h"   /* PORT_DEPTH_WINDOW_Z */
#include "../graphics_shader_internal.h"   /* OP_MODE and PORT_SHADER_COMPARE_NEVER */

#define TEST_NAME "wide"
#include "host_test.h"

/* the draws (a fixed seed: every run the same) */
#define TEST_DRAWS 20000
#define TEST_MOST 60

/* port_vulkan_record_test takes the recording method and returns three counts and two masks. */
enum { TEST_SCALAR, TEST_WIDE, TEST_RECORD_WAYS };
enum { PAST_LEVEL_ZERO, WIDE_TRIANGLES, SCALAR_TRIANGLES, ACTIVE_STAGES, PERSPECTIVE_PLANES, TEST_RECORD_COUNTS };

/* from low to high */
static float test_between(float low, float high)
{
	return low + (high - low) * ((float)(test_next() & 0xffffffu) / 16777216.0f);
}

/* any bits, or a number chosen to try the limits */
static float test_odd(void)
{
	static float const odd[] = { 0.0f, -0.0f, 1e-40f, -1e-40f, 1e30f, -1e30f, 3e38f, -3e38f, 1e-30f, 1.0f, -1.0f };
	DWORD w;
	float f;
	switch (test_next() % 5)
	{
	case 0:
		w = test_next();
		memcpy(&f, &w, sizeof(f));
		return f;
	case 1: return test_next() & 1 ? INFINITY : -INFINITY;
	case 2: return test_next() & 1 ? NAN : -NAN;
	default: return odd[test_next() % (sizeof(odd) / sizeof(odd[0]))];
	}
}

/* The texture modes this test uses, as in enum port_texture_mode (graphics_pixel.h), and 0 for a stage that is off. */
enum
{
	TEST_TEXTURE_OFF = 0, TEST_TEXTURE_FLAT = 1, TEST_TEXTURE_VOLUME_OR_SHADOW = 2, TEST_TEXTURE_CUBE = 3,
	TEST_TEXTURE_COORDINATES = 4, TEST_TEXTURE_DOT_FLAT = 9, TEST_TEXTURE_DOT_CUBE = 11,
	TEST_TEXTURE_REFLECTION = 12, TEST_TEXTURE_DOT = 17
};

/* Fill in a random pixel state. The table of modes gives the common flat read four chances. */
static void test_draw_state(struct port_pixel_state *state)
{
	static DWORD const modes[] = {
		TEST_TEXTURE_OFF, TEST_TEXTURE_FLAT, TEST_TEXTURE_FLAT, TEST_TEXTURE_FLAT, TEST_TEXTURE_FLAT,
		TEST_TEXTURE_VOLUME_OR_SHADOW, TEST_TEXTURE_CUBE, TEST_TEXTURE_COORDINATES, TEST_TEXTURE_DOT_FLAT,
		TEST_TEXTURE_DOT_CUBE, TEST_TEXTURE_REFLECTION, TEST_TEXTURE_DOT
	};
	static float const biases[] = { 0.0f, 0.0f, 0.0f, -0.0f, 0.5f, -0.5f, 1.0f, -3.0f, 0.25f, 16.0f };
	DWORD stage;
	memset(state, 0, sizeof(*state));
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_sampler *s = &state->samplers[stage];
		state->texture_modes[stage] = modes[test_next() % (sizeof(modes) / sizeof(modes[0]))];
		s->on = test_next() % 3 != 0;
		s->linear = test_next() % 8 == 0;
		s->width = 1u << (test_next() % 11);
		s->height = 1u << (test_next() % 11);
		s->mip_filter = test_next() % 3;
		s->mip_levels = 1 + test_next() % 11;
		s->max_level = test_next() % 8 == 0 ? test_next() % 13 : 0;
		s->lod_bias = biases[test_next() % (sizeof(biases) / sizeof(biases[0]))];
		if (test_next() % 16 == 0)
			s->lod_bias = test_between(-4.0f, 4.0f);
		/* the device's rule (graphics_samplers.c), and now and then not */
		s->mip_reads = test_next() % 16 ? (s->mip_levels > 1 && s->mip_filter != D3DTEXF_NONE) : (int)(test_next() % 2);
	}
	state->depth = (int)(test_next() % 3);
	state->depth_offset = test_next() % 4 == 0;
	state->depth_offset_units = test_between(-20.0f, 20.0f);
	state->depth_offset_slope = test_between(-2.0f, 2.0f);
}

/* Fill in a random triangle. Nine times in sixteen, change it into one of the special cases below. */
static void test_triangle(struct port_triangle *triangle, struct port_pixel_state const *state)
{
	DWORD kind = test_next() % 16;
	float *all = (float *)triangle, cx = test_between(-50.0f, 700.0f), cy = test_between(-50.0f, 530.0f);
	float reach = test_next() % 4 ? 12.0f : 400.0f;
	int i, k;
	for (i = 0; i < 3; i++)
	{
		triangle->x[i] = cx + test_between(-reach, reach);
		triangle->y[i] = cy + test_between(-reach, reach);
		triangle->z[i] = test_between(0.0f, (float)PORT_DEPTH_MAX);
		triangle->w[i] = test_between(0.1f, 200.0f);
		triangle->fog[i] = test_between(0.0f, 1.0f);
		for (k = 0; k < 4; k++)
		{
			triangle->color[i][k] = test_between(0.0f, 1.0f);
			triangle->specular[i][k] = test_between(0.0f, 1.0f);
		}
		for (k = 0; k < 4 * PORT_TEXTURE_STAGES; k++)
			triangle->texture[i][k / 4][k % 4] = test_between(-4.0f, 4.0f);
	}
	switch (kind)
	{
	case 0:   /* one w, 1 or the first corner's */
		triangle->w[1] = triangle->w[2] = triangle->w[0] = test_next() % 4 ? 1.0f : triangle->w[0];
		break;
	case 1:   /* a w at or behind the eye */
		triangle->w[test_next() % 3] = test_next() % 3 ? test_between(-10.0f, 0.0f) : 0.0f;
		break;
	case 2:   /* copy one w to a random corner, perhaps its own */
		triangle->w[test_next() % 3] = triangle->w[test_next() % 3];
		break;
	case 3:   /* two corners together or less than a step apart */
		i = (int)(test_next() % 3);
		triangle->x[i] = triangle->x[(i + 1) % 3];
		triangle->y[i] = triangle->y[(i + 1) % 3] + (test_next() % 2 ? 0.0f : 1.0f / 4096.0f);
		break;
	/* Far outside: x up to just over twice the rasterizer's limit, sometimes y within 2 of the wide form's limit of
	   32768 */
	case 4:
		triangle->x[test_next() % 3] = test_between(-2100000.0f, 2100000.0f);
		if (test_next() & 1)
			triangle->y[test_next() % 3] = (test_next() & 1 ? 1.0f : -1.0f) * (32768.0f + (float)(test_next() % 5) - 2.0f);
		break;
	case 5:   /* any numbers anywhere */
		for (i = 1 + (int)(test_next() % 3); i > 0; i--)
			all[test_next() % (sizeof(*triangle) / sizeof(float))] = test_odd();
		break;
	case 6: case 7: case 8:
	{
		/* Make a right triangle with texture changes near the thresholds for reading past level 0.
		   For each stage, choose the texels per pixel so that log2(texels per pixel) plus the
		   stage's bias is 0, 0.25 or 0.5. Then vary the texture change by a few bits in the
		   last place to try values on both sides. */
		static float const levels[] = { 0.0f, 0.25f, 0.5f };
		float side = (float)(1 + test_next() % 64);
		triangle->x[0] = triangle->x[2] = floorf(cx) + 0.5f;
		triangle->x[1] = triangle->x[0] + side;
		triangle->y[0] = triangle->y[1] = floorf(cy) + 0.5f;
		triangle->y[2] = triangle->y[0] + side;
		for (k = 0; k < PORT_TEXTURE_STAGES; k++)
		{
			struct port_sampler const *s = &state->samplers[k];
			float texels = powf(2.0f, levels[test_next() % 3] - s->lod_bias), change;
			int32_t bits;
			change = texels * side / (s->linear ? 1.0f : (float)s->width);
			memcpy(&bits, &change, sizeof(bits));
			bits += (int32_t)(test_next() % 9) - 4;
			memcpy(&change, &bits, sizeof(change));
			for (i = 0; i < 3; i++)
				triangle->texture[i][k][0] = triangle->texture[i][k][1] = 0.0f;
			triangle->texture[1][k][0] = change;
		}
		break;
	}
	default:
		break;
	}
}

/* 1 where every w is above 0 and they are not all the same */
static int test_weighed(struct port_triangle const *triangle)
{
	return triangle->w[0] > 0.0f && triangle->w[1] > 0.0f && triangle->w[2] > 0.0f &&
		!(triangle->w[0] == triangle->w[1] && triangle->w[1] == triangle->w[2]);
}

enum { PLANE_FLOATS_PER_STAGE = 12, PLANE_FLOATS = PORT_TEXTURE_STAGES * PLANE_FLOATS_PER_STAGE };

/* Compare the floats a shader reads in two triangles' records, bit by bit.
   Returns the number of the first float that differs, or -1 if none does.
   on has a bit for each stage whose level of detail counts, planes one for each stage whose planes count. */
static int test_same(float const *a, float const *b, DWORD on, DWORD planes)
{
	int i;
	for (i = 0; i < PORT_PIXEL_TRIANGLE_FLOATS; i++)
	{
		int at = i - PORT_PIXEL_RECORD;
		if (at >= PORT_PIXEL_RECORD_LODS && at < PORT_PIXEL_RECORD_LODS + PORT_TEXTURE_STAGES && !(on & (1u << at)))
			continue;
		if (at >= PORT_PIXEL_RECORD_LOD_PLANES && at < PORT_PIXEL_RECORD_LOD_PLANES + PLANE_FLOATS &&
			!(planes & (1u << ((at - PORT_PIXEL_RECORD_LOD_PLANES) / PLANE_FLOATS_PER_STAGE))))
			continue;
		if (memcmp(&a[i], &b[i], sizeof(float)) != 0)
			return i;
	}
	return -1;
}

/* Write the triangles' corners to vertices in a random order.
   places[t] receives the numbers of triangle t's three corners among them. */
static void test_places(struct port_triangle const *triangles, unsigned count, struct port_vertex_out *vertices,
	unsigned (*places)[3])
{
	unsigned order[3 * TEST_MOST], i, j, t;
	for (i = 0; i < 3 * count; i++)
		order[i] = i;
	for (i = 3 * count - 1; i > 0; i--)
	{
		unsigned const other = test_next() % (i + 1), kept = order[i];
		order[i] = order[other];
		order[other] = kept;
	}
	for (t = 0; t < count; t++)
		for (i = 0; i < 3; i++)
		{
			struct port_vertex_out *v = &vertices[places[t][i] = order[3 * t + i]];
			v->x = triangles[t].x[i];
			v->y = triangles[t].y[i];
			v->z = triangles[t].z[i];
			v->w = triangles[t].w[i];
			for (j = 0; j < 4; j++)
			{
				v->color[j] = triangles[t].color[i][j];
				v->specular[j] = triangles[t].specular[i][j];
			}
			memcpy(v->texture, triangles[t].texture[i], sizeof(v->texture));
			v->fog = triangles[t].fog[i];
			v->point_size = 1.0f;
		}
}

/* Rounds a coordinate to the rasterizer's grid of 256 steps per pixel.
   Leaves it alone if its magnitude is at least 1048576 or it is NaN.
   The device already applies this rounding to draws that use vertex indices. */
static float test_step(float x)
{
	return fabsf(x) < 1048576.0f ? nearbyintf((x - 0.5f) * PORT_RASTER_STEP) / PORT_RASTER_STEP + 0.5f : x;
}

/* ---- the corners' own depth, with the depth on w ---- */

#define TEST_DEPTHS 60000

/* A level triangle has one w at all three corners. Allow its depth to trail its corners by eight depth steps
   plus one part in 65536. Compare the three corners with a tighter relative tolerance. */
#define TEST_DEPTH_ABSOLUTE_STEPS 8.0f
#define TEST_DEPTH_RELATIVE_DIVISOR 65536.0f
#define TEST_CORNER_RELATIVE_TOLERANCE 0x1p-22f

/* Makes a random triangle with depths as the game's scenes have them, near and far alike. It has any shape. It can be
   thin as a hair, smaller than a pixel, or level (one w). */
static void test_deep_triangle(struct port_triangle *triangle)
{
	float const cx = test_between(0.0f, 640.0f), cy = test_between(0.0f, 480.0f), reach = test_next() % 4 ? 30.0f : 1.5f;
	int i;
	memset(triangle, 0, sizeof(*triangle));
	for (i = 0; i < 3; i++)
	{
		triangle->x[i] = cx + test_between(-reach, reach);
		triangle->y[i] = cy + test_between(-reach, reach);
		triangle->w[i] = powf(2.0f, test_between(4.0f, 24.0f));
	}
	if (test_next() % 3 == 0)
	{
		/* the third corner a little beside the line of the other two */
		float const along = test_between(-0.5f, 1.5f), beside = powf(2.0f, test_between(-10.0f, 0.0f));
		triangle->x[2] = triangle->x[0] + along * (triangle->x[1] - triangle->x[0]) + beside;
		triangle->y[2] = triangle->y[0] + along * (triangle->y[1] - triangle->y[0]) - beside;
	}
	if (test_next() % 4 == 0)
		triangle->w[1] = triangle->w[2] = triangle->w[0];
}

/* Returns the depth word at a pixel as the software path and shader (port_shader_depth_word) calculate it.
   Skips their near and far clip tests. */
static float test_depth_word(float const plane[5], int x, int y, float offset)
{
	float const over = plane[0] + plane[1] * ((float)x - plane[3]) + plane[2] * ((float)y - plane[4]);
	float const w = (over > 0.0f ? 1.0f / over : 0.0f) + offset;
	return w >= (float)PORT_DEPTH_MAX ? (float)PORT_DEPTH_MAX : w <= 0.0f ? 0.0f : floorf(w + 0.5f);
}

/* Counts the pixels of a triangle that lie before its corners' own depth, and those of a level one that lie more than a
   few steps behind it. */
static void test_pixels(struct port_triangle const *triangle, float offset, float corners, unsigned long *pixels,
	unsigned long *before, unsigned long *behind)
{
	int const level = triangle->w[0] == triangle->w[1] && triangle->w[1] == triangle->w[2];
	long sx[3], sy[3], low[2], high[2], x, y;
	long long area;
	float plane[5];
	int i;
	port_raster_snap_corners(triangle->x, triangle->y, sx, sy);
	area = (long long)(sx[1] - sx[0]) * (sy[2] - sy[0]) - (long long)(sy[1] - sy[0]) * (sx[2] - sx[0]);
	if (!area)
		return;
	port_triangle_depth_plane(triangle, plane);
	low[0] = high[0] = sx[0];
	low[1] = high[1] = sy[0];
	for (i = 1; i < 3; i++)
	{
		low[0] = sx[i] < low[0] ? sx[i] : low[0];
		high[0] = sx[i] > high[0] ? sx[i] : high[0];
		low[1] = sy[i] < low[1] ? sy[i] : low[1];
		high[1] = sy[i] > high[1] ? sy[i] : high[1];
	}
	for (y = low[1] / PORT_RASTER_STEP - 1; y <= high[1] / PORT_RASTER_STEP + 1; y++)
		for (x = low[0] / PORT_RASTER_STEP - 1; x <= high[0] / PORT_RASTER_STEP + 1; x++)
		{
			int inside = 1;
			float word;
			for (i = 0; i < 3 && inside; i++)
			{
				int const next = (i + 1) % 3;
				long long const edge = (long long)(sx[next] - sx[i]) * (y * PORT_RASTER_STEP - sy[i]) -
					(long long)(sy[next] - sy[i]) * (x * PORT_RASTER_STEP - sx[i]);
				inside = area < 0 ? edge <= 0 : edge >= 0;
			}
			if (!inside)
				continue;
			word = test_depth_word(plane, (int)x, (int)y, offset);
			++*pixels;
			*before += word * PORT_DEPTH_STEP < corners;
			*behind += level &&
				(word - TEST_DEPTH_ABSOLUTE_STEPS - word / TEST_DEPTH_RELATIVE_DIVISOR) * PORT_DEPTH_STEP > corners;
		}
}

enum { TEST_SPIRV_HEADER_WORDS = 5, TEST_DEPTH_GREATER = 14 };

/* Returns whether the shader of a draw with this depth says that no pixel lies before its corners: it then has an
   OpExecutionMode of three words, the last of them DepthGreater. */
static int test_says_nearest(int depth)
{
	struct port_shader_key key;
	size_t count = 0, at;
	uint32_t *words;
	int said = 0;
	memset(&key, 0, sizeof(key));
	key.depth = depth;
	words = port_shader_fragment(&key, &count);
	for (at = TEST_SPIRV_HEADER_WORDS; words && at + 2 < count && words[at] >> 16; at += words[at] >> 16)
		said |= words[at] == (3u << 16 | OP_MODE) && words[at + 2] == TEST_DEPTH_GREATER;
	free(words);
	return said;
}

/* Stipple rows and groups of four packed texels need the same vector type. */
static void test_integer_vectors(void)
{
	struct port_shader_key key = {0};
	struct port_fragment f = {0};
	uint32_t rows;
	size_t count;
	key.stipple = 1;
	key.fixed[0] = PORT_FIXED_SET | PORT_FIXED_FOURS;
	f.key = &key;
	port_spirv_start(&f.s);
	port_fragment_uniforms(&f);
	rows = f.t_ivec4;
	port_fragment_textures(&f);
	test_check("stipple rows and packed texels share one integer vector type",
		!f.s.failed && rows && f.t_ivec4 == rows);
	free(port_spirv_finish(&f.s, &count));
}

/* In the lighter water shader, the sample and its gradients must share
   the products that put the coordinates over q. Stop at the gradient read
   because the subsequent combiner may legitimately repeat products. */
static void test_bump_coordinates(void)
{
	struct port_shader_key key = {0};
	size_t count = 0, at, earlier;
	uint32_t *words;
	int gradients = 0, repeated = 0;
	key.light = key.program = 1;
	key.reads = 3;
	key.modes[0] = PORT_MODE_FLAT;
	key.modes[1] = PORT_MODE_BUMP;
	words = port_shader_fragment(&key, &count);
	for (at = TEST_SPIRV_HEADER_WORDS; words && at < count && words[at] >> 16; at += words[at] >> 16)
	{
		if ((words[at] & 0xffff) == OP_IMAGE_SAMPLE_BY)
		{
			gradients = 1;
			break;
		}
		if (words[at] != (5u << 16 | OP_FMUL) || at + 4 >= count)
			continue;
		/* A product has a type and result ID followed by its two operands. */
		for (earlier = TEST_SPIRV_HEADER_WORDS; earlier < at; earlier += words[earlier] >> 16)
			if (words[earlier] == words[at] && words[earlier + 3] == words[at + 3] && words[earlier + 4] == words[at + 4])
				repeated++;
	}
	test_check("the lighter water shader uses gradients without repeating any coordinate product", gradients && !repeated);
	free(words);
}

/* Check the alpha test's part of a shader key (port_shader_key_of). A test that is off, unset or always passes gives 0.
   Any other comparison keeps its value, even one outside the usual range. */
static void test_alpha_key(void)
{
	static DWORD const functions[] = { 0, D3DCMP_ALWAYS, D3DCMP_EQUAL, PORT_SHADER_COMPARE_NEVER, 0xffffffffu };
	static struct port_pixel_state state;
	struct port_shader_key key;
	unsigned i;
	int good = 1;
	for (i = 0; i < sizeof(functions) / sizeof(functions[0]); i++)
	{
		int const always_passes = functions[i] == 0 || functions[i] == D3DCMP_ALWAYS;
		state.alpha_function = functions[i];
		state.alpha_test = 0;
		port_shader_key_of(&state, &key);
		good &= key.alpha_function == 0;
		state.alpha_test = 1;
		port_shader_key_of(&state, &key);
		good &= key.alpha_function == (always_passes ? 0 : functions[i]);
	}
	test_check("disabled, unset and always-pass alpha tests share a key, other comparisons keep their value", good);
}

/* Check that a shader using w depth tells the card that no pixel lies
   before its corners. A shader using z depth omits this guarantee.
   Turning off the early depth test removes it for w depth too. */
static void test_nearest_told(void)
{
	test_check("the shader of a draw on w tells the card that no pixel lies before its corners, one on z does not",
		test_says_nearest(D3DZB_USEW) && !test_says_nearest(PORT_DEPTH_WINDOW_Z));
	port_shader_nearest_told(0);
	test_check("and with the early test off no shader does", !test_says_nearest(D3DZB_USEW));
	port_shader_nearest_told(1);
}

/* Check the corners' depth of each random triangle against the depth at
   each of its pixels. Choose one recording mode at random per triangle.
   The wide mode can fall back to writing one number at a time. */
static void test_corners_depth(void)
{
	static struct port_pixel_state state;
	unsigned long pixels = 0, before = 0, behind = 0, uneven = 0;
	long d;
	memset(&state, 0, sizeof(state));
	state.depth = D3DZB_USEW;
	for (d = 0; d < TEST_DEPTHS; d++)
	{
		struct port_triangle triangle;
		float record[PORT_PIXEL_TRIANGLE_FLOATS] __attribute__((aligned(16)));
		float corners;
		unsigned long counts[TEST_RECORD_COUNTS];
		int i;
		test_deep_triangle(&triangle);
		state.depth_offset = test_next() % 2;
		state.depth_offset_units = test_between(-2000.0f, 200.0f);
		port_vulkan_record_test(&state, (int)(test_next() & 1), &triangle, NULL, NULL, 1, record, 0, counts);
		corners = record[2] / record[PORT_PIXEL_CORNER_W];
		for (i = 1; i < 3; i++)
		{
			float const *corner = record + i * PORT_PIXEL_CORNER_FLOATS;
			uneven += fabsf(corner[2] / corner[PORT_PIXEL_CORNER_W] - corners) > corners * TEST_CORNER_RELATIVE_TOLERANCE;
		}
		test_pixels(&triangle, state.depth_offset ? state.depth_offset_units : 0.0f, corners, &pixels, &before, &behind);
	}
	test_check("no pixel lies before its corners' own depth", before == 0);
	test_check("and none of a level triangle more than a few steps behind it", behind == 0);
	test_check("which is one for the three corners", uneven == 0);
	test_check("and pixels were met", pixels > 1000000);
	printf("corners' depth: %lu pixels, %lu before it, %lu of level triangles far behind it\n", pixels, before, behind);
}

/* ---- the random draws (test_random_draws) ---- */

/* a draw of random triangles, written out and named by their places among its vertices */
struct test_draw
{
	struct port_pixel_state state;
	struct port_triangle triangles[TEST_MOST];
	struct port_vertex_out vertices[3 * TEST_MOST];
	unsigned places[TEST_MOST][3], count;
};

/* what the random draws came to */
struct test_tally
{
	unsigned long total, wide, scalar_triangles, past;   /* triangles: all, written wide, one at a time, past level 0 */
	unsigned long different, past_different;   /* triangles whose floats differ, draws whose count past level 0 does */
	unsigned long placed, placed_counts;       /* draw comparisons with different records or counts, respectively */
	unsigned long light, light_different;      /* the lighter way's triangles within the planes, and draws with a wrong one */
	unsigned long meshed, meshed_different;    /* the same where triangles share vertices */
	unsigned long meshed_corners;              /* and the corners that these triangles took */
};

typedef float test_draw_records[TEST_MOST * PORT_PIXEL_TRIANGLE_FLOATS] __attribute__((aligned(16)));

/* Compare records from whole triangles and from indexed vertices with each recording method.
   FIRST is the first corner's offset in floats. Both buffers start with the same filler, so the parts
   that no call writes compare equal. */
static void test_record_both_ways(struct test_draw const *draw, size_t first, test_draw_records way[TEST_RECORD_WAYS],
	unsigned long counts[TEST_RECORD_WAYS][TEST_RECORD_COUNTS], struct test_tally *tally)
{
	static test_draw_records from_places;
	size_t const bytes = (size_t)draw->count * PORT_PIXEL_TRIANGLE_FLOATS * sizeof(float);
	int k;
	for (k = 0; k < TEST_RECORD_WAYS; k++)
	{
		unsigned long mine[TEST_RECORD_COUNTS];
		memset(way[k], 0x5a, bytes);
		port_vulkan_record_test(&draw->state, k, draw->triangles, NULL, NULL, draw->count, way[k], first, counts[k]);
		memset(from_places, 0x5a, sizeof(from_places));
		port_vulkan_record_test(&draw->state, k, NULL, draw->vertices, draw->places, draw->count, from_places, first, mine);
		tally->placed += memcmp(from_places, way[k], bytes) != 0;
		tally->placed_counts += memcmp(mine, counts[k], sizeof(mine)) != 0;
	}
}

/* Compare the lighter path's corners with the full calculation for each triangle that can share vertices.
   On success, add the number of such triangles to *shared and return the number of corners written.
   A triangle counts even if no other triangle uses its vertices.
   If the results differ or the vertex list cannot be allocated, increment *different and return 0. */
static unsigned long test_light_draw(struct test_draw const *draw, unsigned const (*places)[3], unsigned long *shared,
	unsigned long *different)
{
	static float corners[3 * TEST_MOST][PORT_PIXEL_CORNER_FLOATS];
	static uint32_t numbers[3 * TEST_MOST];
	unsigned i, written = 0;
	long const count = port_vulkan_light_test(&draw->state, draw->vertices, 3 * draw->count, places, draw->count, corners[0],
		numbers);
	*different += count < 0;
	for (i = 0; count > 0 && i < 3 * (unsigned)count; i++)
		written = numbers[i] >= written ? numbers[i] + 1 : written;
	*shared += count > 0 ? (unsigned long)count : 0;
	return written;
}

/* Compare the lighter path's shared and full rules between the clip planes, for the draw's triangles as they are and for
   others that name the same vertices at random, so that most are named several times. */
static void test_light_corners(struct test_draw *draw, float depth_far, struct test_tally *tally)
{
	unsigned mesh[TEST_MOST][3], t;
	draw->state.depth_near_test = 1.0f;
	draw->state.depth_far = depth_far;
	for (t = 0; t < 3 * draw->count; t++)
	{
		draw->vertices[t].x = test_step(draw->vertices[t].x);
		draw->vertices[t].y = test_step(draw->vertices[t].y);
	}
	(void)test_light_draw(draw, (unsigned const (*)[3])draw->places, &tally->light, &tally->light_different);
	for (t = 0; t < 3 * draw->count; t++)
		mesh[t / 3][t % 3] = test_next() % (1 + draw->count);
	tally->meshed_corners += test_light_draw(draw, (unsigned const (*)[3])mesh, &tally->meshed, &tally->meshed_different);
}

/* Compare the wide and scalar records and their counts of triangles past level 0.
   Report the first five count differences and the first five triangles with different floats. */
static void test_compare_ways(struct test_draw const *draw, long number, test_draw_records way[TEST_RECORD_WAYS],
	unsigned long counts[TEST_RECORD_WAYS][TEST_RECORD_COUNTS], struct test_tally *tally)
{
	DWORD const needs = port_pixel_lookup_needs(draw->state.texture_modes, counts[TEST_SCALAR][ACTIVE_STAGES]);
	unsigned t;
	if (counts[TEST_WIDE][PAST_LEVEL_ZERO] != counts[TEST_SCALAR][PAST_LEVEL_ZERO] && ++tally->past_different <= 5)
		printf("draw %ld: %lu triangles past level 0 against %lu\n", number,
			counts[TEST_WIDE][PAST_LEVEL_ZERO], counts[TEST_SCALAR][PAST_LEVEL_ZERO]);
	for (t = 0; t < draw->count; t++)
	{
		float const *wide = way[TEST_WIDE] + t * PORT_PIXEL_TRIANGLE_FLOATS;
		float const *one = way[TEST_SCALAR] + t * PORT_PIXEL_TRIANGLE_FLOATS;
		int const at = test_same(wide, one, counts[TEST_SCALAR][ACTIVE_STAGES],
			test_weighed(&draw->triangles[t]) ? counts[TEST_WIDE][PERSPECTIVE_PLANES] | needs : needs);
		if (at >= 0 && ++tally->different <= 5)
			printf("draw %ld triangle %u: float %d is %a against %a\n", number, t, at, (double)wide[at], (double)one[at]);
	}
}

/* draws of random triangles, recorded by the wide form and one number at a time, and the lighter way's corners of each */
static void test_random_draws(void)
{
	static struct test_draw draw;
	static test_draw_records way[TEST_RECORD_WAYS];
	struct test_tally tally = { 0 };
	unsigned t;
	long d;
	test_state = 0x243f6a8885a308d3ull;
	for (d = 0; d < TEST_DRAWS; d++)
	{
		unsigned long counts[TEST_RECORD_WAYS][TEST_RECORD_COUNTS];
		size_t first;
		draw.count = 1 + test_next() % TEST_MOST;
		first = (size_t)(test_next() % 1000) * PORT_PIXEL_TRIANGLE_FLOATS;
		test_draw_state(&draw.state);
		for (t = 0; t < draw.count; t++)
			test_triangle(&draw.triangles[t], &draw.state);
		test_places(draw.triangles, draw.count, draw.vertices, draw.places);
		test_record_both_ways(&draw, first, way, counts, &tally);
		test_light_corners(&draw, d & 1 ? 100.0f : (float)PORT_DEPTH_MAX, &tally);
		tally.total += draw.count;
		tally.past += counts[TEST_SCALAR][PAST_LEVEL_ZERO];
		tally.wide += counts[TEST_WIDE][WIDE_TRIANGLES];
		tally.scalar_triangles += counts[TEST_WIDE][SCALAR_TRIANGLES];
		test_compare_ways(&draw, d, way, counts, &tally);
	}
	test_check("the wide form's bits are those of one number at a time", tally.different == 0);
	test_check("and so is its count past level 0", tally.past_different == 0);
	test_check("the record from the triangles' places among vertices is the record from them written out", tally.placed == 0);
	test_check("and its counts are the same", tally.placed_counts == 0);
	test_check("the lighter corners within the planes have the same bits as by the full rule",
		tally.light > tally.total / 3 && tally.light_different == 0);
	test_check("and so have the corners that triangles share", tally.meshed > tally.total / 6 && tally.meshed_different == 0);
	/* (Without sharing there would be three corners a triangle. A draw's triangles name at most one vertex more than there
	   are triangles (test_light_corners). A vertex may take two corners, one with its own w and one with a w of 1.
	   Only triangles that can share count in the tally. We expect fewer than two corners per such triangle
	   on average.) */
	test_check("a vertex that several triangles name is written once", tally.meshed_corners < 2 * tally.meshed);
	test_check("both forms met, and both answers", tally.wide > tally.total / 2 &&
		tally.scalar_triangles > tally.total / 50 && tally.past > tally.total / 50 && tally.past < tally.total);
	printf("random records %lu: %lu written wide, %lu one at a time, %lu past level 0; different %lu\n", tally.total,
		tally.wide, tally.scalar_triangles, tally.past, tally.different);
	printf("lighter corners: %lu triangles of %lu shared theirs; %lu of a mesh took %lu corners\n", tally.light, tally.total,
		tally.meshed, tally.meshed_corners);
}

int main(void)
{
	test_random_draws();
	test_corners_depth();
	test_nearest_told();
	test_alpha_key();
	test_integer_vectors();
	test_bump_coordinates();
	return test_done();
}
