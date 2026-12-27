/* port/graphics/host/half_test.c: a host test that test.py runs to check which of the lighter way's shaders
   may work in half precision (graphics_shader_light.c).

   A phone's chip may keep what a shader marks so (RelaxedPrecision) in 16-bit floats, or some of it and
   the rest in full. The drivers on a PC work out all of it in full, so no picture drawn there shows what
   comes of it. The game's fog ramps take a pixel's depth apart into bytes and ask whether one of them is at
   least the byte where the fog starts. Equal bytes come to exactly one half, the least that counts.

   Here that sum is made for every byte as the ramps' combiners make it, with both numbers in full, and with
   the texel alone in half precision, which goes wrong. Then the words of the shaders are read: a program that
   chooses so has no mark but on the color it gives, and a plain one has marks. */

#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../graphics.h"
#include "../graphics_shader.h"

#define TEST_NAME "half"
#include "host_test.h"

/* SPIR-V's numbers: the instruction that marks an id, and the mark for half precision */
enum { DECORATE = 71, RELAXED_PRECISION = 0, WORDS_BEFORE = 5 };

/* the nearest 16-bit float */
static float half_of(float value)
{
	int exponent;
	float step;
	if (value == 0.0f)
		return 0.0f;
	frexpf(value, &exponent);
	step = ldexpf(1.0f, exponent - 11);
	return nearbyintf(value / step) * step;
}

/* whether the ramps' second combiner takes a texel's byte for one at the start byte or past it: the texel less the
   start, one half added, as a byte with its top bit set */
static int at_the_start(float texel, float start)
{
	float const moved = texel + (start - 0.5f) * -1.0f;
	return nearbyintf((moved < 0.0f ? 0.0f : moved > 1.0f ? 1.0f : moved) * 255.0f) >= 128.0f;
}

static void check_equal_bytes(void)
{
	int full = 0, half = 0, k;
	for (k = 0; k < 256; k++)
	{
		float const byte = (float)k / 255.0f;
		full += !at_the_start(byte, byte);
		half += !at_the_start(half_of(byte), byte);
	}
	test_check("in full floats a depth's byte is never taken for one before an equal start byte", full == 0);
	test_check("with the texel alone in half precision it is, for some start bytes", half > 0);
	printf("half precision: %d of 256 start bytes go wrong with the texel alone in it\n", half);
}

/* how many ids a shader marks for half precision, or -1 without a shader */
static int marks_of(struct port_shader_key const *key)
{
	size_t count = 0, at;
	uint32_t *words = port_shader_fragment(key, &count);
	int marks = 0;
	if (!words)
		return -1;
	for (at = WORDS_BEFORE; at < count && words[at] >> 16; at += words[at] >> 16)
		marks += (words[at] & 0xffff) == DECORATE && words[at + 2] == RELAXED_PRECISION;
	free(words);
	return marks;
}

/* a program of one flat texture on stage 0, with this many combiner stages */
static struct port_shader_key key_of(int stages, int light)
{
	struct port_shader_key key;
	memset(&key, 0, sizeof(key));
	key.program = 1;
	key.modes[0] = 1;
	key.reads = 1;
	key.combiners = 0x11100u | (DWORD)stages;
	key.light = light;
	return key;
}

int main(void)
{
	struct port_shader_key plain = key_of(1, 1), ramp = key_of(3, 1), exact = key_of(3, 0);
	int marks;
	check_equal_bytes();
	/* the texel times the vertex color */
	plain.stage_rgb_in[0] = 0x08040000;
	plain.stage_rgb_out[0] = 0xc0;
	plain.final_abcd = 0xc;
	plain.final_efg = 0x1c00;
	marks = marks_of(&plain);
	test_check("a plain program's colors may be in half precision", marks > 1);
	/* depth_ramp_set_pixel_shader's first three stages: the depth's two bytes, each less the start's, and the choice */
	ramp.stage_rgb_in[0] = 0x08010802;
	ramp.stage_rgb_out[0] = 0x3045;
	ramp.stage_rgb_in[1] = 0x04201140;
	ramp.stage_rgb_out[1] = 0xc00;
	ramp.stage_alpha_in[1] = 0x04209140;
	ramp.stage_alpha_out[1] = 0xc00;
	ramp.stage_rgb_in[2] = 0x2020;
	ramp.stage_rgb_out[2] = 0x4d00;
	ramp.final_abcd = 0xd;
	test_check("a program that chooses by such a sum has the mark on its result alone", marks_of(&ramp) == 1);
	memcpy(exact.stage_rgb_in, plain.stage_rgb_in, sizeof(exact.stage_rgb_in));
	memcpy(exact.stage_rgb_out, plain.stage_rgb_out, sizeof(exact.stage_rgb_out));
	test_check("the exact way's shaders have no such mark", marks_of(&exact) == 0);
	printf("half precision: %d marks in the plain program\n", marks);
	return test_done();
}
