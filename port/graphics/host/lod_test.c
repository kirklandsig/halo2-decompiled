/* port/graphics/host/lod_test.c: the Vulkan backend's levels of detail on
   the flat stages alone (graphics_vulkan.c's port_vulkan_flat_lods, round
   359) on random triangles, a host C test of test.py's (one folder down,
   so port/link.py, which links every C file one level under port/, never
   takes it into the game). Each triangle has four random stages: on or
   off, their texture modes (the cube map's and the dot-product reads'
   among them), sizes, linear or not, mip filters, level counts, largest
   levels and level biases (some numbers no rule of the device's makes,
   such as reads of levels with one level), the stages worked out at each
   pixel a random set of those that read a flat texture, and random
   changes of the coordinates across a pixel: NaNs of both signs,
   infinities, zeros of both signs, tiny and huge values among them. The
   old way (port_pixel_lods on every stage, then -1 on the stages worked
   out at each pixel) is the reference: the levels must be the same bits
   and the answer (a stage reads past level 0) the same. Each check
   prints "PASS lod <what>" or "FAIL lod <what>"; the counts follow on a
   line of their own. */

#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../graphics.h"

/* the triangles (a fixed seed: every run the same) */
#define TEST_TRIANGLES 400000

static unsigned long long test_state = 0x9e3779b97f4a7c15ull;

static DWORD test_next(void)
{
	test_state ^= test_state << 13;
	test_state ^= test_state >> 7;
	test_state ^= test_state << 17;
	return (DWORD)(test_state >> 11);
}

/* a coordinate's change across a pixel */
static float test_change(void)
{
	static float const special[] = { 0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 2.0f, 1e-40f, -1e-40f, 1e30f, -1e30f,
		1.0f / 256.0f, 1.0f / 512.0f, 1.0f / 1024.0f, 0.0009765625f, 3.0e-5f, 7.0f };
	float f;
	DWORD w;
	switch (test_next() % 16)
	{
	case 0:
		w = test_next();
		memcpy(&f, &w, sizeof(f));
		return f;
	case 1: return INFINITY;
	case 2: return -INFINITY;
	case 3: return NAN;
	case 4: case 5: return special[test_next() % (sizeof(special) / sizeof(special[0]))];
	default:
		/* about a texel of a 1 to 1024 texel texture, either sign */
		return ((float)(int)(test_next() % 4001) - 2000.0f) / 1000.0f / (float)(1u << (test_next() % 11));
	}
}

static int test_failures;

static void test_check(char const *what, int good)
{
	printf("%s lod %s\n", good ? "PASS" : "FAIL", what);
	if (!good)
		test_failures++;
}

int main(void)
{
	static struct port_pixel_state state;
	static DWORD const modes[] = { 0, 1, 2, 3, 4, 9, 11, 12, 1, 1 };
	static float const biases[] = { 0.0f, 0.0f, 0.0f, -0.0f, 0.5f, -0.5f, 1.0f, -3.0f, 0.25f, 16.0f };
	unsigned long triangles = 0, different = 0, answers_different = 0, per_pixel_stages = 0, past = 0;
	unsigned long long counts[5];
	long t;
	port_vulkan_flat_lod_counts(counts);
	for (t = 0; t < TEST_TRIANGLES; t++)
	{
		float dtdx[4][4], dtdy[4][4], old[PORT_TEXTURE_STAGES], lods[PORT_TEXTURE_STAGES];
		DWORD stage, per_pixel = 0;
		int a, b, k;
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		{
			struct port_sampler *s = &state.samplers[stage];
			memset(s, 0, sizeof(*s));
			state.texture_modes[stage] = modes[test_next() % (sizeof(modes) / sizeof(modes[0]))];
			s->on = test_next() % 5 != 0;
			s->linear = test_next() % 8 == 0;
			s->width = 1u << (test_next() % 11);
			s->height = 1u << (test_next() % 11);
			s->mip_filter = test_next() % 3;
			s->mip_levels = 1 + test_next() % 11;
			s->max_level = test_next() % 4 == 0 ? test_next() % 13 : 0;
			s->lod_bias = biases[test_next() % (sizeof(biases) / sizeof(biases[0]))];
			/* the device's rule (graphics_pixel.c), and now and then not */
			s->mip_reads = test_next() % 16 ? (s->mip_levels > 1 && s->mip_filter != D3DTEXF_NONE) : (int)(test_next() % 2);
			if (!port_pixel_mode_looks_up(state.texture_modes[stage]) && test_next() % 3 == 0)
				per_pixel |= 1u << stage;
			for (k = 0; k < 4; k++)
			{
				dtdx[stage][k] = test_change();
				dtdy[stage][k] = test_change();
			}
		}
		a = port_pixel_lods(&state, (float const (*)[4])dtdx, (float const (*)[4])dtdy, old);
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if (per_pixel & (1u << stage))
			{
				old[stage] = -1.0f;
				per_pixel_stages++;
			}
		memset(lods, 0x5a, sizeof(lods));
		b = port_vulkan_flat_lods(&state, (float const (*)[4])dtdx, (float const (*)[4])dtdy, per_pixel, lods);
		triangles++;
		past += a != 0;
		if (memcmp(old, lods, sizeof(old)) != 0)
		{
			if (++different <= 5)
				printf("triangle %ld: levels %g %g %g %g against %g %g %g %g (stages at each pixel %#lx)\n", t,
					(double)lods[0], (double)lods[1], (double)lods[2], (double)lods[3], (double)old[0],
					(double)old[1], (double)old[2], (double)old[3], (unsigned long)per_pixel);
		}
		if ((a != 0) != (b != 0))
		{
			if (++answers_different <= 5)
				printf("triangle %ld: past level 0 %d against %d (stages at each pixel %#lx)\n", t, b, a,
					(unsigned long)per_pixel);
		}
	}
	{
		unsigned long long after[5];
		port_vulkan_flat_lod_counts(after);
		test_check("levels: the old way's bits on every stage", triangles == TEST_TRIANGLES && different == 0);
		test_check("past level 0: the old way's answer", answers_different == 0);
		test_check("both answers and both ways of the count met (past level 0 and not; stages at each pixel decided "
			"with the logarithm and without)", past > 0 && past < triangles && after[1] - counts[1] > 0 &&
			after[2] - counts[2] > 0 && after[2] - counts[2] < after[1] - counts[1]);
		printf("random triangles %lu, stages worked out at each pixel %lu (%llu of them still with the logarithm), "
			"past level 0 %lu, levels different %lu, answers different %lu\n", triangles, per_pixel_stages,
			after[2] - counts[2], past, different, answers_different);
	}
	printf("done %d failures\n", test_failures);
	return test_failures ? 1 : 0;
}
