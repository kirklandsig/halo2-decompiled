/* port/graphics/host/fraction_test.c: a host test that test.py runs to check the Vulkan backend's depth
   conversions on the processor for every depth word, and the inverse, square root and quotients that
   the shaders make in exact steps.

   Start at main for the groups of checks. The functions word_of_bits, inverse and
   root reproduce the shader instructions in C. The checks compare their
   results with the processor's arithmetic.

   A depth word here is the depth alone, a whole number from 0 to
   PORT_DEPTH_MAX (24 bits), without the stencil byte.
   In the exact path a depth word is stored as a fraction. The shaders, the
   clear and the copies from and to the game's memory must make the same
   fraction of the same word, bit for bit, on every card, or a pass that
   asks for an equal depth misses. A card may round a division some steps
   of the last place away from the true quotient, so the exact shaders make the fraction without division:
   - a floating-point depth buffer holds the word times 2 to the power
     -24, which is exact, and its 24 bits come back by a shift;
   - a 24-bit depth buffer is handed the nearest float to the word over
     the largest word, made of two products and their sum, the first product exact.
   Each is held here against the plain division. So is what a card would
   make of that division if it multiplied by the reciprocal: the count of
   words that go wrong is printed. The exact shader avoids this division.

   The inverse in exact steps (graphics_shader_spirv.c's port_nearest_inverse, the
   same steps here in C) corrects a nearby quotient to the nearest float
   using whole numbers within its exponent and error limits. Outside those
   limits it keeps the first quotient. It is held against the processor's
   own division for each of the 8,388,608 fractions a number can have,
   with the first quotient pushed up to three steps below the true one
   and four above it, and with port_card_inverse's simulated error of
   one step up on odd fraction fields. Then it checks random numbers of both
   signs with biased exponents from 1 through 252.
   The square root (port_nearest_root) is held against the processor's for the
   same fractions at an odd and an even exponent, from ten steps below to ten
   above in steps of five, or steps of one for every sixteenth input, then
   for random positive normal numbers.

   A whole number, or also a half-integer for 127.5, over one of the constants
   a texel's bytes, bits or halves are divided by (255, 63, 31, 15, 127,
   127.5, 65535, 32767) is made the depth buffer's way, of two products
   and their sum (graphics_shader.h's PORT_OVER_255 and its like); every
   such number is held here against the plain division.

   The last check is of port_shader_store_reciprocals: where it puts the two parts
   of a stage's reciprocals in the draw's uniform vectors. */

#define _GNU_SOURCE
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../graphics.h"

#define TEST_NAME "fraction"
#include "host_test.h"

static uint32_t bits_of(float f)
{
	uint32_t bits;
	memcpy(&bits, &f, sizeof(bits));
	return bits;
}

static float float_of(uint32_t bits)
{
	float f;
	memcpy(&f, &bits, sizeof(f));
	return f;
}

/* the compute shader's whole-number steps for a floating-point depth
   (graphics_shader_fixed.c's port_shader_depth_words): the float's bits to the
   24 bits of the word */
static uint32_t word_of_bits(uint32_t bits)
{
	uint32_t const exponent = bits >> 23 & 255;
	uint32_t const significand = (bits & 0x7fffffu) | 0x800000u;
	uint32_t const shift_count = 126 - exponent;
	uint32_t const depth = shift_count <= 24 ? (significand + ((1u << shift_count) >> 1)) >> shift_count : 0;
	if (bits > 0x7f800000u)
		return 0;
	return exponent >= 127 ? PORT_DEPTH_MAX : depth;
}

/* Round 1/b to the nearest float from a nearby estimate, following
   port_nearest_inverse in graphics_shader_spirv.c step for step.
   The bits of 2^127 are 0x7f000000. Subtract the bits of the magnitude
   of b. If b has biased exponent e, the result has exponent 254 - e
   for a power of two. Otherwise the fraction borrows one from the
   exponent and leaves 253 - e. This is the reciprocal's biased exponent.
   Clamp the estimate's magnitude to the range for that exponent.
   Search from four float steps below that value to three above it.
   Return near unchanged if the biased exponent of b is outside 1 through 252
   or the estimate lies more than eight steps outside the range. */
static inline float inverse(float b, float near)
{
	uint32_t const bits = bits_of(b), size = bits & 0x7fffffffu;
	uint32_t const significand = (size & 0x7fffffu) | 0x800000u;
	int32_t const first = (int32_t)(bits_of(near) & 0x7fffffffu), start = (int32_t)((0x7f000000u - size) & 0x7f800000u);
	int32_t const end = start | 0x7fffff, from = first < start ? start : first > end ? end : first;
	uint32_t const steps = ((uint32_t)from & 0x7fffffu) | 0x800000u;
	/* The reciprocal's significand is 2^47 divided by b's significand,
	   or 2^46 divided by it for a power of two. Both dividends have
	   zeroes in their low 32 bits. The remainder fits in 32 bits, so
	   subtracting the product from zero gives the same remainder.
	   Double it. Add eight times the significand to start four steps
	   low and one more significand to round to the nearest step. */
	int32_t rest = (int32_t)(9 * significand - steps * (2 * significand)), made = from - 4, k;
	uint32_t const exponent_span = 252u << 23, max_distance = 8;
	/* Bias the unsigned difference so distances from -max_distance through +max_distance start at zero. */
	int const can_correct = size - (1u << 23) < exponent_span &&
		(uint32_t)first - (uint32_t)from + max_distance < 2 * max_distance + 1;
	for (k = 2; k >= 0; k--)
	{
		int32_t const less = (int32_t)((uint32_t)rest - (significand << (k + 1)));
		if (less >= 0)
		{
			rest = less;
			made += 1 << k;
		}
	}
	return can_correct ? float_of((uint32_t)made | (bits & 0x80000000u)) : near;
}

/* Rounds the square root of a positive normal float to the nearest float,
   following port_nearest_root in graphics_shader_spirv.c step for step.
   Clamp the estimate to the range for the root's exponent. Search from
   16 steps below that estimate to 15 above it in the root's significand. */
static inline float root(float x, float near)
{
	uint32_t const bits = bits_of(x), exponent = bits >> 23, start = (exponent + 127) >> 1 << 23;
	uint32_t const radicand_low = ((bits & 0x7fffffu) | 0x800000u) << (24 - (exponent & 1));
	int32_t const first = (int32_t)bits_of(near), end = (int32_t)(start | 0x7fffffu);
	uint32_t const from = (uint32_t)(first < (int32_t)start ? (int32_t)start : first > end ? end : first);
	uint32_t steps = from - start + 0x800000u - 16;
	int k;
	/* Try adding 16, 8, 4, 2 and 1 steps. A candidate t is at most
	   the nearest integer root when t * (t - 1) is below the number
	   whose root we seek. Near the root their difference fits in a
	   signed 32-bit word, so only the low 32 bits of each are needed. */
	for (k = 4; k >= 0; k--)
	{
		uint32_t const t = steps + (1u << k);
		if ((int32_t)(radicand_low - t * (t - 1)) > 0)
			steps = t;
	}
	return float_of(start + (steps - 0x800000u));
}

/* Compares the shader's shift with the processor's rounding on a sample
   of floats, including values between depth steps, negatives and NaN. */
static void other_floats(void)
{
	/* Both zeros, the smallest subnormals, -1, both infinities and a NaN of each sign. */
	static uint32_t const extra[] = { 0, 0x80000000u, 1, 0x80000001u, 0xbf800000u,
		0x7f800000u, 0xff800000u, 0x7fc00000u, 0xffc00000u };
	unsigned long tried = 0, wrong = 0;
	uint32_t bits;
	unsigned i;
	for (bits = 0; bits < 0x40000000u; bits += 977)
	{
		tried++;
		wrong += word_of_bits(bits) != port_vulkan_depth_word(float_of(bits));
	}
	for (i = 0; i < sizeof(extra) / sizeof(extra[0]); i++)
	{
		tried++;
		wrong += word_of_bits(extra[i]) != port_vulkan_depth_word(float_of(extra[i]));
	}
	printf("fraction other floats %lu, %lu wrong\n", tried, wrong);
	test_check("the shift and the processor agree on floats that are no word's fraction", !wrong);
}

/* the inverse in exact steps, for every fraction at one exponent and a sample at others */
static void inverses(void)
{
	unsigned long tried = 0, wrong = 0, moved = 0;
	uint32_t part;
	int i, k;
	for (part = 0; part < 0x800000u; part++)
	{
		float const b = float_of(0x3f800000u | part), q = 1.0f / b;
		/* First quotients from three steps below the true one to four above it. The last case, 5, is
		   port_card_inverse's simulated error: one step up where the divisor's low bit is set. */
		for (k = -3; k <= 5; k++)
		{
			float const first = float_of(bits_of(q) + (k == 5 ? part & 1 : (uint32_t)k)), made = inverse(b, first);
			tried++;
			moved += bits_of(first) != bits_of(q);
			if (bits_of(made) != bits_of(q) && wrong++ < 8)
				printf("  one over %a from %a: %a, not %a\n", (double)b, (double)first, (double)made, (double)q);
		}
	}
	printf("fraction inverses %lu of every fraction, of them %lu from a first quotient that was not the true one, %lu wrong\n",
		tried, moved, wrong);
	test_check("the inverse in exact steps is the processor's for every fraction, from three steps below to four above",
		!wrong);
	tried = wrong = 0;
	for (i = 0; i < 2000000; i++)
	{
		/* (every exponent the steps take, both signs) */
		float const b = float_of((test_next() & 0x807fffffu) | ((1 + test_next() % 252) << 23)), q = 1.0f / b;
		for (k = -3; k <= 4; k++)
		{
			tried++;
			wrong += bits_of(inverse(b, float_of(bits_of(q) + (uint32_t)k))) != bits_of(q);
		}
	}
	printf("fraction inverses %lu of numbers of all sizes, %lu wrong\n", tried, wrong);
	test_check("and for numbers of all sizes and both signs", !wrong);
	/* What the steps do not correct: zero, infinity, NaN, a subnormal number and 2.0e38, whose biased exponent is
	   above 252. The first quotient comes back as it was given. */
	test_check("one over nothing, infinity, no number or a number of no whole bits is left as it came",
		isinf(inverse(0.0f, INFINITY)) && inverse(INFINITY, 0.0f) == 0.0f && isnan(inverse(NAN, NAN)) &&
		inverse(1.0e-40f, INFINITY) == INFINITY && inverse(2.0e38f, 5.0e-39f) == 5.0e-39f);
}

/* the square root in exact steps */
static void roots(void)
{
	unsigned long tried = 0, wrong = 0;
	uint32_t part;
	int i, k;
	for (part = 0; part < 0x1000000u; part++)
	{
		float const x = float_of(0x3f000000u + part), r = sqrtf(x);
		/* Every sixteenth input gets all 21 offsets. The rest get five. */
		for (k = -10; k <= 10; k += part % 16 ? 5 : 1)
		{
			float const made = root(x, float_of(bits_of(r) + (uint32_t)k));
			tried++;
			if (bits_of(made) != bits_of(r) && wrong++ < 8)
				printf("  the root of %a from %d steps off: %a, not %a\n", (double)x, k, (double)made, (double)r);
		}
	}
	for (i = 0; i < 2000000; i++)
	{
		float const x = float_of((test_next() & 0x7fffffu) | ((1 + test_next() % 254) << 23)), r = sqrtf(x);
		tried++;
		wrong += bits_of(root(x, float_of(bits_of(r) + test_next() % 21 - 10))) != bits_of(r);
	}
	printf("fraction roots %lu, %lu wrong\n", tried, wrong);
	test_check("the square root in exact steps is the processor's for every fraction and for numbers of all sizes", !wrong);
}

/* Checks division by each constant the shaders use for texels by multiplying by its reciprocal in two parts.
   The first product must be exact and the sum must match division bit for bit. The inputs for 127.5
   include half-integers. */
static void over_constants(void)
{
	static struct { char const *name; double from, to, step; float over, part[2]; } const kinds[] = {
		{ "255", 0, 255, 1, 255.0f, { PORT_OVER_255 } }, { "63", 0, 63, 1, 63.0f, { PORT_OVER_63 } },
		{ "31", 0, 31, 1, 31.0f, { PORT_OVER_31 } }, { "15", 0, 15, 1, 15.0f, { PORT_OVER_15 } },
		{ "127", -128, 128, 1, 127.0f, { PORT_OVER_127 } }, { "127.5", -127.5, 127.5, 0.5, 127.5f, { PORT_OVER_127_5 } },
		{ "65535", 0, 65535, 1, 65535.0f, { PORT_OVER_65535 } },
		{ "32767", -32768, 32768, 1, 32767.0f, { PORT_OVER_32767 } } };
	unsigned long tried = 0, wrong = 0, inexact = 0;
	unsigned i;
	for (i = 0; i < sizeof(kinds) / sizeof(kinds[0]); i++)
	{
		double x;
		for (x = kinds[i].from; x <= kinds[i].to; x += kinds[i].step)
		{
			float const k = (float)x, first = k * kinds[i].part[0], rest = k * kinds[i].part[1];
			tried++;
			inexact += (double)first != x * (double)kinds[i].part[0];
			if (bits_of(first + rest) != bits_of(k / kinds[i].over) && wrong++ < 8)
				printf("  %a over %s: %a, not %a\n", x, kinds[i].name, (double)(first + rest), (double)(k / kinds[i].over));
		}
	}
	printf("fraction numbers over a constant %lu, %lu wrong, %lu first products rounded\n", tried, wrong, inexact);
	test_check("a whole number times a constant's inverse in two parts is the division's own number, for each the shaders have",
		tried > 131000 && !wrong && !inexact);
}

/* Check how the draw packs its four reciprocals. Blue shares the second part of red. */
static void test_packed_reciprocals(void)
{
	static float const divisors[4] = { 31, 63, 31, 255 };
	static float const red[] = { PORT_OVER_31 }, green[] = { PORT_OVER_63 }, alpha[] = { PORT_OVER_255 };
	static float const fallback[] = { PORT_OVER_15 }, unknown[4] = { 0, 15, 0, 15 };
	float u[4 * PORT_U_VECTORS] = { 0 };
	int stage = PORT_TEXTURE_STAGES - 1;
	float *first = u + 4 * (PORT_U_OVER + stage), *rest = u + 4 * PORT_U_OVER_REST + 3 * stage;
	port_shader_store_reciprocals(stage, divisors, u);
	test_check("the last stage packs RGBA then the remaining parts of red, green and alpha",
		first[0] == red[0] && first[1] == green[0] && first[2] == red[0] && first[3] == alpha[0] &&
		rest[0] == red[1] && rest[1] == green[1] && rest[2] == alpha[1]);
	port_shader_store_reciprocals(stage, unknown, u);
	test_check("an unknown divisor uses both parts of the reciprocal of 15",
		first[0] == fallback[0] && rest[0] == fallback[1] && first[1] == first[0] && rest[1] == rest[0]);
}

/* The exact shader and the lighter z corners use the same fraction. When
   the last draw used w, a partial clear can leave the buffer in reciprocal
   form. Follow port_light_depth in both directions for constant depths. */
static void depth_ends(void)
{
	static DWORD const words[] = { 0, 1, 2, 0x800000, PORT_DEPTH_MAX - 1, PORT_DEPTH_MAX };
	float const farthest = 1.0f - PORT_DEPTH_STEP;
	int fractions = 1, reciprocals = 1, converted = 1;
	unsigned i;
	for (i = 0; i < sizeof(words) / sizeof(words[0]); i++)
	{
		DWORD const word = words[i];
		float const z = (float)word * PORT_DEPTH_STEP;
		float const over = port_vulkan_depth_over(word);
		float const draw = z < farthest ? PORT_DEPTH_STEP * (1.0f / fmaxf(z, PORT_DEPTH_STEP)) : 0.0f;
		/* Words 0 and 1 both map to 1. The reverse conversion gives word 1. */
		DWORD const w = word ? word : 1;
		float const back = over > 0.0f ? PORT_DEPTH_STEP * (1.0f / over) : farthest;
		fractions &= z == port_vulkan_depth_fraction(word, 1) &&
			z + z * PORT_DEPTH_REST == port_vulkan_depth_fraction(word, 0);
		reciprocals &= draw == over;
		converted &= back == port_vulkan_depth_fraction(w, 1) &&
			back + back * PORT_DEPTH_REST == port_vulkan_depth_fraction(w, 0);
	}
	test_check("exact and light z fractions match clears at both ends and the middle in both formats", fractions);
	test_check("light z drawn into a reciprocal buffer matches the clear, including words 0, 1 and the largest", reciprocals);
	test_check("light w drawn into a fraction buffer matches the clear in both formats", converted);
}

/* every word of a depth buffer to its fraction and back, by the processor and in the shaders' steps */
static void every_word(void)
{
	uint32_t w;
	unsigned long wrong_float = 0, wrong_back = 0, wrong_fixed = 0, wrong_shift = 0, wrong_read = 0;
	unsigned long card_float = 0, card_float_back = 0, card_fixed = 0;
	float const over_largest = 1.0f / (float)PORT_DEPTH_MAX;       /* rounded reciprocal for the comparison below */
	volatile float product, rest, sum;                   /* each step rounded to single precision */

	for (w = 0; w <= PORT_DEPTH_MAX; w++)
	{
		float const exact = (float)w / (float)PORT_DEPTH_MAX;
		float const fraction = port_vulkan_depth_fraction(w, 1), fixed = port_vulkan_depth_fraction(w, 0);
		/* the shader's steps for each kind of depth buffer */
		product = (float)w * PORT_DEPTH_STEP;
		rest = product * PORT_DEPTH_REST;
		sum = product + rest;
		wrong_float += bits_of(fraction) != bits_of(product) || (double)fraction != (double)w / 16777216.0;
		wrong_back += port_vulkan_depth_word(fraction) != w;
		wrong_shift += word_of_bits(bits_of(fraction)) != w;
		/* the early test's read: the fraction times 2 to the 24 is the word */
		product = fraction * 16777216.0f;
		wrong_read += product != (float)w;
		wrong_fixed += bits_of(sum) != bits_of(exact) || bits_of(fixed) != bits_of(exact) ||
			port_depth_of(sum) != w;
		/* the word over the largest on a card that multiplies by the reciprocal, for both kinds of buffer */
		product = (float)w * over_largest;
		card_float += bits_of(product) != bits_of(exact);
		card_float_back += port_depth_of(product) != w;
		card_fixed += (uint32_t)((double)product * (double)PORT_DEPTH_MAX + 0.5) != w;
	}
	printf("fraction words %lu: as a floating-point depth %lu wrong, back from it %lu wrong, by the shift %lu wrong, "
		"read in the shader %lu wrong; as a 24-bit depth's float %lu wrong\n", (unsigned long)PORT_DEPTH_MAX + 1, wrong_float,
		wrong_back, wrong_shift, wrong_read, wrong_fixed);
	printf("fraction a card that multiplies by the reciprocal, on the word over the largest: %lu floats not the processor's, "
		"%lu words back wrong from a floating-point depth, %lu from a 24-bit one\n", card_float, card_float_back, card_fixed);
	test_check("a floating-point depth holds every word times 2 to the -24, and gives it back", !wrong_float && !wrong_back);
	test_check("the compute shader's shift gives every word back", !wrong_shift);
	test_check("the shader's read of a floating-point depth is the word", !wrong_read);
	test_check("a 24-bit depth's float from two products and a sum is the division's, for every word", !wrong_fixed);
	test_check("the plain division does go wrong on a card that multiplies by the reciprocal",
		card_float > 1000000 && card_float_back > 1000000 && card_fixed > 1000000);
}

int main(void)
{
	depth_ends();
	every_word();
	other_floats();
	inverses();
	roots();
	over_constants();
	test_packed_reciprocals();
	return test_done();
}
