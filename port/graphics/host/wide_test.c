/* port/graphics/host/wide_test.c: the Vulkan backend's record of a
   triangle written from the SSE registers (graphics_vulkan.c's
   port_vk_record_wide, round 368) on random draws, a host C test of
   test.py's (one folder down, so port/link.py, which links every C file
   one level under port/, never takes it into the game). Each draw has a
   random pixel state (stages on and off, their texture modes with the
   cube map's and the dot-product reads' among them, sizes, linear or not,
   mip filters, level counts, largest levels and level biases, the depth
   off, on z with and without the depth offset, or on w) and up to 60
   random triangles: most as a level's draws have them, others with one w,
   a w of 0 or below, no area, corners far outside the window, texture
   changes close to where a stage's level passes level 0, and numbers that
   are infinite, huge, tiny or not numbers. The old way, one number at a
   time (port_vk_record_one), is the reference: every float a shader reads
   must be the same bits (the three corners, the triangle's own numbers,
   its levels on the stages on, its planes on the stages read) and the
   count of triangles past level 0 the same. Each check prints "PASS wide
   <what>" or "FAIL wide <what>"; the counts follow on a line of their
   own. */

#define _GNU_SOURCE
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../graphics.h"

/* the draws (a fixed seed: every run the same) */
#define TEST_DRAWS 20000
#define TEST_MOST 60

static unsigned long long test_state = 0x243f6a8885a308d3ull;

static DWORD test_next(void)
{
	test_state ^= test_state << 13;
	test_state ^= test_state >> 7;
	test_state ^= test_state << 17;
	return (DWORD)(test_state >> 11);
}

/* from low to high */
static float test_between(float low, float high)
{
	return low + (high - low) * ((float)(test_next() & 0xffffffu) / 16777216.0f);
}

/* a number no draw should have */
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

static int test_failures;

static void test_check(char const *what, int good)
{
	printf("%s wide %s\n", good ? "PASS" : "FAIL", what);
	if (!good)
		test_failures++;
}

static void test_draw_state(struct port_pixel_state *state)
{
	static DWORD const modes[] = { 0, 1, 1, 1, 1, 2, 3, 4, 9, 11, 12, 17 };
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
		/* the device's rule (graphics_pixel.c), and now and then not */
		s->mip_reads = test_next() % 16 ? (s->mip_levels > 1 && s->mip_filter != D3DTEXF_NONE) : (int)(test_next() % 2);
	}
	state->depth = (int)(test_next() % 3);
	state->depth_offset = test_next() % 4 == 0;
	state->depth_offset_units = test_between(-20.0f, 20.0f);
	state->depth_offset_slope = test_between(-2.0f, 2.0f);
}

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
		triangle->z[i] = test_between(0.0f, 16777215.0f);
		triangle->w[i] = test_between(0.1f, 200.0f);
		triangle->fog[i] = test_between(0.0f, 1.0f);
		for (k = 0; k < 4; k++)
		{
			triangle->color[i][k] = test_between(0.0f, 1.0f);
			triangle->specular[i][k] = test_between(0.0f, 1.0f);
		}
		for (k = 0; k < 16; k++)
			triangle->texture[i][k / 4][k % 4] = test_between(-4.0f, 4.0f);
	}
	switch (kind)
	{
	case 0:   /* one w, any of them */
		triangle->w[1] = triangle->w[2] = triangle->w[0] = test_next() % 4 ? 1.0f : triangle->w[0];
		break;
	case 1:   /* a w at or behind the eye */
		triangle->w[test_next() % 3] = test_next() % 3 ? test_between(-10.0f, 0.0f) : 0.0f;
		break;
	case 2:   /* two of three the same */
		triangle->w[test_next() % 3] = triangle->w[test_next() % 3];
		break;
	case 3:   /* no area, or none in whole steps */
		i = (int)(test_next() % 3);
		triangle->x[i] = triangle->x[(i + 1) % 3];
		triangle->y[i] = triangle->y[(i + 1) % 3] + (test_next() % 2 ? 0.0f : 1.0f / 4096.0f);
		break;
	case 4:   /* far outside */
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
		/* a right triangle whose stages change by about as many texels a
		   pixel as takes some stage past level 0: a half of log2(rho)
		   and the bias at 0, 0.25 or 0.5, give or take a few last bits */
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

/* the floats a shader reads, the same bits in both; the first that is not
   (its number among the triangle's), or -1 */
static int test_same(float const *a, float const *b, DWORD on, DWORD planes)
{
	int i;
	for (i = 0; i < PORT_PIXEL_TRIANGLE_FLOATS; i++)
	{
		int at = i - PORT_PIXEL_RECORD;
		if (at >= PORT_PIXEL_RECORD_LODS && at < PORT_PIXEL_RECORD_LODS + 4 && !(on & (1u << at)))
			continue;
		if (at >= PORT_PIXEL_RECORD_LOD_PLANES && at < PORT_PIXEL_RECORD_LOD_PLANES + 48 &&
			!(planes & (1u << ((at - PORT_PIXEL_RECORD_LOD_PLANES) / 12))))
			continue;
		if (memcmp(&a[i], &b[i], sizeof(float)) != 0)
			return i;
	}
	return -1;
}

/* round 373: the triangles as vertices in a random order, three each, and
   each triangle's three numbers among them */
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

int main(void)
{
	static struct port_triangle triangles[TEST_MOST];
	static struct port_vertex_out vertices[3 * TEST_MOST];
	static unsigned places[TEST_MOST][3];
	static float room[3][TEST_MOST * PORT_PIXEL_TRIANGLE_FLOATS + 4];
	unsigned long placed[2] = { 0, 0 }, placed_counts = 0;
	static struct port_pixel_state state;
	float *way[3];
	unsigned long total = 0, wide = 0, handed = 0, past = 0, different[2] = { 0, 0 }, past_different[2] = { 0, 0 };
	unsigned long compared = 0, checked_different = 0;
	long d;
	int k;
	for (k = 0; k < 3; k++)
		way[k] = (float *)(((uintptr_t)room[k] + 15) & ~(uintptr_t)15);
	for (d = 0; d < TEST_DRAWS; d++)
	{
		unsigned count = 1 + test_next() % TEST_MOST, t;
		size_t first = (size_t)(test_next() % 1000) * PORT_PIXEL_TRIANGLE_FLOATS;
		unsigned long counts[3][7];
		test_draw_state(&state);
		for (t = 0; t < count; t++)
			test_triangle(&triangles[t], &state);
		/* 0 the old way; 1 the wide form; 2 the switch's check */
		for (k = 0; k < 3; k++)
		{
			memset(way[k], 0x5a, (size_t)count * PORT_PIXEL_TRIANGLE_FLOATS * sizeof(float));
			port_vulkan_record_triangles(&state, state.depth, k, triangles, count, way[k], first, counts[k]);
		}
		/* round 373: the wide form from the triangles' places among
		   vertices, every float of the wide form's own; and the old way
		   from the places */
		test_places(triangles, count, vertices, places);
		for (k = 0; k < 2; k++)
		{
			static float from_places[TEST_MOST * PORT_PIXEL_TRIANGLE_FLOATS + 4];
			unsigned long mine[7];
			memset(from_places, 0x5a, sizeof(from_places));
			port_vulkan_record_places(&state, state.depth, k, vertices, (unsigned const (*)[3])places, count, from_places,
				first, mine);
			placed[k] += memcmp(from_places, way[k], (size_t)count * PORT_PIXEL_TRIANGLE_FLOATS * sizeof(float)) != 0;
			placed_counts += memcmp(mine, counts[k], sizeof(mine)) != 0;
		}
		total += count;
		past += counts[0][0];
		wide += counts[1][1];
		handed += counts[1][2];
		compared += counts[2][3];
		checked_different += counts[2][4];
		for (k = 1; k < 3; k++)
		{
			if (counts[k][0] != counts[0][0] && ++past_different[k - 1] <= 5)
				printf("draw %ld way %d: %lu triangles past level 0 against %lu\n", d, k, counts[k][0], counts[0][0]);
			for (t = 0; t < count; t++)
			{
				DWORD needs = port_pixel_lookup_needs(state.texture_modes, counts[0][5]);
				int at = test_same(way[k] + t * PORT_PIXEL_TRIANGLE_FLOATS, way[0] + t * PORT_PIXEL_TRIANGLE_FLOATS,
					counts[0][5], test_weighed(&triangles[t]) ? counts[1][6] | needs : needs);
				if (at >= 0 && ++different[k - 1] <= 5)
					printf("draw %ld triangle %u way %d: float %d is %a against %a\n", d, t, k, at,
						(double)way[k][t * PORT_PIXEL_TRIANGLE_FLOATS + (unsigned)at],
						(double)way[0][t * PORT_PIXEL_TRIANGLE_FLOATS + (unsigned)at]);
			}
		}
	}
	test_check("the old way's bits", different[0] == 0);
	test_check("the old way's count past level 0", past_different[0] == 0);
	test_check("the record from the triangles' places among vertices is the record from them written out",
		placed[0] == 0 && placed[1] == 0);
	test_check("and its counts are the same", placed_counts == 0);
	test_check("the check takes the old way's record and finds none different", different[1] == 0 &&
		past_different[1] == 0 && compared == wide && checked_different == 0);
	test_check("both forms met, and both answers", wide > total / 2 && handed > total / 50 && past > total / 50 &&
		past < total);
	printf("random records %lu: %lu written wide, %lu one at a time, %lu past level 0; different %lu, compared by the check %lu\n",
		total, wide, handed, past, different[0], compared);
	printf("done %d failures\n", test_failures);
	return test_failures ? 1 : 0;
}
