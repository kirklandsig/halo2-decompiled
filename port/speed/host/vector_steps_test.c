/* port/speed/host/vector_steps_test.c: the vector steps of the software drawing
   that 64-bit ARM does in its own way (graphics_neon.h, and what
   graphics_halves.h makes of them). A host C test of port/speed/test.py's.

   It uses the same random sequence for every step in every rounding.
   Some inputs are rounded as they are made. The inputs include random numbers
   and those where processors differ (the ends of the whole numbers' range, very
   small numbers, infinities, NaN, all sixteen places of a byte). It
   prints a sum of each step's answers and one of them all at the end.
   port/speed/tests/drawing_pixels.py builds it for a PC and for ARM and compares
   the last line. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../../graphics/graphics_stages.h"
#include "test_random.h"

#define TEST_ROUNDS 200000

static uint64_t test_all;
static unsigned test_sums;

static uint32_t test_seed = 1;
static uint32_t test_random(void)
{
	test_seed ^= test_seed << 13;
	test_seed ^= test_seed >> 17;
	test_seed ^= test_seed << 5;
	return test_seed;
}

/* a word: any bits, a number of a picture's size, or one of the special ones */
static uint32_t test_vector_word(void)
{
	static uint32_t const special[] = {
		/* Signed zeros, subnormals, units and halfway rounding cases. */
		0x00000000, 0x80000000, 0x00000001, 0x807fffff, 0x3f800000, 0xbf800000,
		0x3f000000, 0x3fc00000, 0x40200000, 0xbf000000, 0xbfc00000,
		/* Just above 2^23, then the signed 32-bit conversion limits and their neighbours. */
		0x4b000001, 0x4effffff, 0x4f000000, 0x4f000001, 0xcf000000, 0xcf000001,
		/* Largest finite float, positive and negative infinity. */
		0x7f7fffff, 0x7f800000, 0xff800000,
		/* Quiet NaNs of both signs, a signalling NaN and maximal payloads. */
		0x7fc00000, 0xffc00000, 0x7fa05a5a, 0x7fffffff, 0xffffffff,
		/* Byte shuffle indices and the two signed byte limits. */
		0x0f0e0d0c, 0x80808080, 0x7f7f7f7f
	};
	uint32_t const kind = test_random();
	float number;
	uint32_t word;
	if (kind % 4 == 0)
		return special[test_random() % (sizeof(special) / sizeof(special[0]))];
	if (kind % 4 == 1)
		return test_random();
	number = (float)(int32_t)test_random() / 65536.0f;
	memcpy(&word, &number, sizeof(word));
	return word;
}

/* Fold a word or a whole checksum into SUM. XOR here so test_sum's 32-bit word cannot truncate VALUE. */
static inline __attribute__((always_inline)) uint64_t test_sum_value(uint64_t sum, uint64_t value)
{
	return test_sum(sum ^ value, 0);
}

/* SUM with one answer of a step added, BYTES long. Of FLOATS every NaN
   counts as the same one: its sign differs between processors, and the
   drawing does not look at it */
static uint64_t test_sum_answer(uint64_t sum, void const *answer, size_t bytes, int floats)
{
	uint32_t word[8];
	size_t i;
	memcpy(word, answer, bytes);
	for (i = 0; i < bytes / 4; i++)
	{
		if (floats && (word[i] & 0x7fffffff) > 0x7f800000)
			word[i] = 0x7fc00000;
		sum = test_sum_value(sum, word[i]);
	}
	return sum;
}

/* CALL on TEST_ROUNDS sets of random lanes, a, b and c as floats and ai, bi and
   ci as whole numbers, and the sum of its answers printed under NAME */
#define TEST_FLOATS(name, call) TEST_STEP(name, call, 1)
#define TEST_WHOLES(name, call) TEST_STEP(name, call, 0)
#define TEST_STEP(name, call, floats) do { \
	uint64_t sum = TEST_SUM; \
	unsigned n; \
	test_seed = 1; \
	for (n = 0; n < TEST_ROUNDS; n++) \
	{ \
		uint32_t __attribute__((aligned(32))) words[3][8]; \
		__m256i ai, bi, ci; \
		int i; \
		for (i = 0; i < 24; i++) \
			words[i / 8][i % 8] = test_vector_word(); \
		memcpy(&ai, words[0], 32); \
		memcpy(&bi, words[1], 32); \
		memcpy(&ci, words[2], 32); \
		{ \
			__m256 const a = (__m256)ai, b = (__m256)bi, c = (__m256)ci; \
			__typeof__(call) const answer = (call); \
			(void)a; (void)b; (void)c; \
			sum = test_sum_answer(sum, &answer, sizeof(answer), floats); \
		} \
	} \
	printf("vector_steps: %-16s %016llx\n", name, (unsigned long long)sum); \
	test_all = test_sum_value(test_all, sum); \
	test_sums++; \
	} while (0)

#define LOW(v) port_halves_lowi(v)

PORT_BUILT_FOR("sse4.1")
static void test_steps(void)
{
	TEST_FLOATS("to floats", port_halves_cvtepi32_ps(ai));
	TEST_WHOLES("current rounding", port_halves_cvtps_epi32(a));
	TEST_WHOLES("cut", port_halves_cvttps_epi32(a));
	TEST_FLOATS("down", port_halves_round_ps(a, 1));
	TEST_FLOATS("root", port_halves_sqrt_ps(a));
	TEST_FLOATS("least", port_halves_min_ps(a, b));
	TEST_FLOATS("most", port_halves_max_ps(a, b));
	TEST_WHOLES("least whole", port_halves_min_epi32(ai, bi));
	TEST_WHOLES("most whole", port_halves_max_epi32(ai, bi));
	TEST_WHOLES("chosen", (__m256i)port_halves_blendv_ps(a, b, c));
	TEST_WHOLES("bytes chosen", port_halves_shuffle_epi8(ai, bi));
	TEST_WHOLES("words chosen", port_halves_permutevar8x32_epi32(ai, bi));
	TEST_WHOLES("neighbours", port_halves_madd_epi16(ai, bi));
	TEST_WHOLES("low products", port_halves_mullo_epi16(ai, bi));
	TEST_WHOLES("high products", _mm_mulhi_epu16(LOW(ai), LOW(bi)));
	TEST_WHOLES("bytes made", _mm_packus_epi16(LOW(ai), LOW(bi)));
	TEST_WHOLES("bytes widened", port_halves_cvtepu8_epi32(LOW(ai)));
	TEST_WHOLES("bytes added", _mm_add_epi8(LOW(ai), LOW(bi)));
	TEST_WHOLES("bytes less", _mm_sub_epi8(LOW(ai), _mm_set1_epi8((int)words[1][0] & 0x7f)));
	TEST_WHOLES("moved up", port_halves_sll_epi32(ai, _mm_cvtsi32_si128((int)(words[1][0] & 31))));
	TEST_WHOLES("a bit a lane", port_halves_bit(_mm_and_si128(LOW(ai), _mm_set1_epi32(31))));
	TEST_WHOLES("top bits", port_halves_movemask_ps(a));
	TEST_WHOLES("bytes' top bits", _mm_movemask_epi8(LOW(ai)));
	TEST_WHOLES("none in both", port_halves_testz_si256(ai, bi) | port_halves_testz_si256(ai, port_halves_andnot_si256(ai, bi)) << 1);
	TEST_FLOATS("product and sum", port_halves_fmadd_ps(a, b, c));
}
PORT_BUILT_END

int main(void)
{
	/* to the nearest, down, up, to 0: the control word's bits 13 and 14 */
	static unsigned const rounding[4] = { 0x0000, 0x2000, 0x4000, 0x6000 };
	unsigned const control = _mm_getcsr();
	int k;
	for (k = 0; k < 4; k++)
	{
		printf("vector_steps: rounding %d\n", k);
		_mm_setcsr((control & ~0x6000u) | rounding[k]);
		test_steps();
	}
	_mm_setcsr(control);
	printf("vector_steps: %u sums, together %016llx\n", test_sums, (unsigned long long)test_all);
	return 0;
}
