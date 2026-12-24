/* port/graphics/host/fraction_test.c: the numbers a depth word passes
   through on the Vulkan backend, worked on the processor for every one of
   the 24-bit words, and the quotient the shaders make in exact steps (no
   part of the port; test.py builds and runs it).

   A depth buffer of the card holds a word as a fraction. The shaders, the
   clear and the copies from and to the game's memory must make the same
   fraction of the same word, bit for bit, on every card, or a pass that
   asks for an equal depth misses. A card may round a division some steps
   of the last place away from the true quotient, so none of them divides:
   - a floating-point depth buffer holds the word times 2 to the power
     -24, which is exact, and its 24 bits come back by a shift;
   - a 24-bit depth buffer is handed the nearest float to the word over
     the largest word, made of two exact products and their sum.
   Each is held here against the plain division, and so is what a card
   that multiplies by a reciprocal made of the fractions as they were
   written before (the count of words it got wrong is printed: it is why
   they are written as they are).

   The quotient in exact steps (graphics_shader.c's port_divided_ids, the
   same steps here in C) takes any quotient within some steps of the true
   one and gives the nearest float to it, from whole numbers alone. It is
   held against the processor's own division for random numbers, with the
   first quotient pushed up to three steps below the true one and four
   above it, with the reciprocal's, and with that of a reciprocal which is
   itself a step up at times (the shaders' own test, port_div).

   A whole number over one of the constants a texel's bytes, bits or
   halves are divided by (255, 63, 31, 15, 127, 127.5, 65535, 32767) is
   made the depth buffer's way, of two products and their sum
   (graphics.h's PORT_OVER_ pairs); every such number is held here against
   the plain division. */

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../graphics.h"

static int failures;

static void check(char const *what, int passed)
{
	printf("%s fraction %s\n", passed ? "PASS" : "FAIL", what);
	failures += !passed;
}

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
   (graphics_vulkan.c's port_spirv_depth_words): the float's bits to the
   24 bits of the word */
static uint32_t word_of_bits(uint32_t bits)
{
	uint32_t const e = bits >> 23 & 255, m = (bits & 0x7fffffu) | 0x800000u, s = 126 - e;
	uint32_t const shift = s <= 24 ? s : 31, depth = s <= 24 ? (m + ((1u << shift) >> 1)) >> shift : 0;
	if (bits == 0 || bits > 0x7f800000u)
		return 0;
	return e >= 127 ? 0xffffffu : depth;
}

/* graphics_shader.c's port_divided_ids, step for step: a over b from any
   quotient near it */
static float divided(float a, float b, float near)
{
	uint32_t const ab = bits_of(a), bb = bits_of(b);
	int32_t const nb = (int32_t)(bits_of(near) & 0x7fffffffu);
	int32_t const ea = (int32_t)(ab >> 23 & 255), eb = (int32_t)(bb >> 23 & 255);
	uint32_t const ma = (ab & 0x7fffffu) | 0x800000u, mb = (bb & 0x7fffffu) | 0x800000u;
	int32_t const below = ma < mb, e = ea - eb + 127 - below;
	int32_t const start = (int32_t)((uint32_t)e << 23), end = (int32_t)((uint32_t)start + 0x7fffffu);
	int32_t const from = nb < start ? start : nb > end ? end : nb;
	int32_t const left = (int32_t)(((below ? 2 * ma : ma) << 23) - ((uint32_t)from - (uint32_t)start + 0x800000u) * mb);
	int32_t rest = (int32_t)(2 * (uint32_t)left + 9 * mb), made = from - 4, k;
	int const whole = (uint32_t)(ea - 1) < 254 && (uint32_t)(eb - 1) < 254 && (uint32_t)(e - 1) < 254 &&
		(uint32_t)nb - (uint32_t)from + 8 < 17;
	for (k = 2; k >= 0; k--)
	{
		int32_t const less = (int32_t)((uint32_t)rest - (mb << (k + 1)));
		if (less >= 0)
		{
			rest = less;
			made += 1 << k;
		}
	}
	return whole ? float_of((uint32_t)made | ((ab ^ bb) & 0x80000000u)) : near;
}

static uint32_t seed = 0x2545f491u;

static uint32_t next(void)
{
	seed ^= seed << 13;
	seed ^= seed >> 17;
	seed ^= seed << 5;
	return seed;
}

int main(void)
{
	uint32_t w;
	unsigned long wrong_float = 0, wrong_back = 0, wrong_fixed = 0, wrong_shift = 0, wrong_read = 0;
	unsigned long card_float = 0, card_float_back = 0, card_fixed = 0;
	float const over_largest = 1.0f / 16777215.0f;       /* what a card's compiler makes of the division */
	volatile float product, rest, sum;                   /* each step rounded to single precision */

	/* every word */
	for (w = 0; w <= PORT_DEPTH_MAX; w++)
	{
		float const exact = (float)w / 16777215.0f;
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
		/* a card that multiplies by the reciprocal, on the fractions as
		   they were: the word over the largest for both kinds */
		product = (float)w * over_largest;
		card_float += bits_of(product) != bits_of(exact);
		card_float_back += port_depth_of(product) != w;
		card_fixed += (uint32_t)((double)product * 16777215.0 + 0.5) != w;
	}
	printf("fraction words %lu: as a floating-point depth %lu wrong, back from it %lu wrong, by the shift %lu wrong, "
		"read in the shader %lu wrong; as a 24-bit depth's float %lu wrong\n", (unsigned long)PORT_DEPTH_MAX + 1, wrong_float,
		wrong_back, wrong_shift, wrong_read, wrong_fixed);
	printf("fraction a card that multiplies by the reciprocal, on the word over the largest: %lu floats not the processor's, "
		"%lu words back wrong from a floating-point depth, %lu from a 24-bit one\n", card_float, card_float_back, card_fixed);
	check("a floating-point depth holds every word times 2 to the -24, and gives it back", !wrong_float && !wrong_back);
	check("the compute shader's shift gives every word back", !wrong_shift);
	check("the shader's read of a floating-point depth is the word", !wrong_read);
	check("a 24-bit depth's float from two products and a sum is the division's, for every word", !wrong_fixed);
	check("the division it replaces does go wrong on a card that multiplies by the reciprocal",
		card_float > 1000000 && card_float_back > 1000000 && card_fixed > 1000000);

	/* floats that are no word's fraction: the shift against the rounding
	   on the processor */
	{
		unsigned long tried = 0, wrong = 0;
		uint32_t bits;
		for (bits = 0; bits < 0x40000000u; bits += 977)
		{
			tried++;
			wrong += word_of_bits(bits) != port_vulkan_depth_word(float_of(bits));
		}
		wrong += word_of_bits(0x7fc00000u) != port_vulkan_depth_word(float_of(0x7fc00000u));
		wrong += word_of_bits(0x80000001u) != port_vulkan_depth_word(float_of(0x80000001u));
		wrong += word_of_bits(0xbf800000u) != port_vulkan_depth_word(-1.0f);
		printf("fraction other floats %lu, %lu wrong\n", tried, wrong);
		check("the shift and the processor agree on floats that are no word's fraction", !wrong);
	}

	/* the quotient in exact steps */
	{
		unsigned long tried = 0, wrong = 0, moved = 0;
		int i, k;
		for (i = 0; i < 4000000; i++)
		{
			uint32_t const pick = next();
			float a, b, q;
			/* numbers of all sizes; every eighth pair a depth's own: 1 over a
			   number between 2 to the -24 and 1; some with the same or a
			   neighbouring fraction, where the quotient lies at a power of two */
			a = float_of((next() & 0x007fffffu) | ((100 + next() % 56) << 23));
			b = float_of((next() & 0x007fffffu) | ((100 + next() % 56) << 23));
			if (pick % 8 == 0)
			{
				a = 1.0f;
				b = float_of((next() & 0x007fffffu) | ((103 + next() % 24) << 23));
			}
			else if (pick % 8 == 1)
				b = float_of(((bits_of(a) & 0x007fffffu) + (next() % 7) - 3) % 0x800000u | (bits_of(b) & 0x7f800000u));
			if (pick & 0x100)
				a = -a;
			if (pick & 0x200)
				b = -b;
			q = a / b;
			for (k = -3; k <= 6; k++)
			{
				/* the first quotient: some steps either way, and the dividend
				   times the reciprocal, as it is (5) and a step up where the
				   divisor's lowest bit is set (6) */
				float const over = 1.0f / b;
				float const first = k == 5 ? a * over : k == 6 ? a * float_of(bits_of(over) + (bits_of(b) & 1)) :
					float_of(bits_of(q) + (uint32_t)k);
				float const made = divided(a, b, first);
				tried++;
				moved += bits_of(first) != bits_of(q);
				if (bits_of(made) != bits_of(q))
				{
					if (wrong++ < 8)
						printf("  %a over %a from %a: %a, not %a\n", (double)a, (double)b, (double)first, (double)made, (double)q);
				}
			}
		}
		printf("fraction quotients %lu, of them %lu from a first quotient that was not the true one, %lu wrong\n", tried,
			moved, wrong);
		check("the quotient in exact steps is the processor's, whatever the first quotient from three steps below to four above", !wrong);
		/* numbers the steps leave to the first quotient */
		check("a quotient of nothing, by nothing or of no number is left as it came",
			divided(0.0f, 3.0f, 0.0f) == 0.0f && isinf(divided(1.0f, 0.0f, INFINITY)) &&
			isnan(divided(NAN, 1.0f, NAN)) && divided(1.0e-30f, 1.0e30f, 0.0f) == 0.0f);
	}
	/* whole numbers over a constant, times its inverse in two parts */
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
		check("a whole number times a constant's inverse in two parts is the division's own number, for each the shaders have",
			tried > 131000 && !wrong && !inexact);
	}
	printf("done %d failures\n", failures);
	return failures != 0;
}
