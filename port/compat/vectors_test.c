/* Compares portable vector operations with x86 instructions for x86_in_c_test.py.
   Start at every_call for the groups of operations and at compare for the comparison rules.
   Each input runs in one rounding mode. Cycle through the four modes in groups of 1,024 inputs.
   The Python driver compares checksums across processors.
   The four_floats and two_doubles comparisons accept any two NaNs because processors can propagate different operands.
   The exact_bits comparison checks every bit, even for floating-point results.
   The ordered operations use it to check which NaN the instruction returns. */

#include <fenv.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "x86_test_words.h"
/* written_NAME is the portable C form of _mm_NAME, from not_x86/emmintrin.h.
   REAL(NAME, ...) is the x86 instruction on x86 and the portable form elsewhere. */
#define PORT_VECTOR_NAME(name) written_##name
#if defined(__i386__) || defined(__x86_64__)
#include <tmmintrin.h>
#include "not_x86/emmintrin.h"
#define REAL(name, ...) _mm_##name(__VA_ARGS__)
#else /* no instruction to compare with: the answers' sums, which the caller holds against a PC's */
#include "not_x86/emmintrin.h"
#define REAL(name, ...) written_##name(__VA_ARGS__)
#endif
#define written_shuffle_ps(a, b, order) PORT_SHUFFLE_PS(a, b, order)
#define written_shuffle_epi32(a, order) PORT_SHUFFLE_EPI32(a, order)

/* Generates a word of vector test input from arbitrary bits, ordinary floats, multiples of 0.5,
   converted integers or special cases near conversion and rounding limits. */
static uint32_t word(void)
{
	static uint32_t const parts[] = {
		0, 0x80000000, 1, 0x80000001,                    /* signed zeros and smallest subnormals */
		0x007fffff, 0x00800000,                          /* either side of the normal boundary */
		0x7f7fffff, 0xff7fffff, 0x7f800000, 0xff800000,  /* largest finite magnitudes and infinities */
		0x7fc00000, 0xffc00000, 0x7f800001,              /* quiet and signaling NaNs */
		0x4effffff, 0x4f000000, 0xcf000000, 0xcf000001,  /* signed 32-bit conversion limits */
		0x3f000000, 0xbf000000, 0x3fc00000, 0x40200000,  /* +/-0.5, 1.5 and 2.5 */
		0x4b000001,                                      /* 2^23 + 1 */
		0x7fffffff, 0xffffffff, 0x00ff00ff, 0x80008000   /* integer limits and repeated 16-bit patterns */
	};
	uint32_t r = next_word(), bits;
	float f;
	switch (r & 7)
	{
	case 0: return parts[next_word() % (sizeof(parts) / sizeof(*parts))];
	case 1: case 2: return next_word();
	case 3: f = (float)((int)(next_word() & 0xffff) - 0x8000) * 0.5f; break;
	case 4: f = (float)(int)next_word(); break;
	default: f = (float)(int)next_word() / 65536.0f; break;
	}
	memcpy(&bits, &f, 4);
	return bits;
}

union block
{
	uint32_t w[4];
	float f[4];
	double d[2];
	__m128 ps;
	__m128d pd;
	__m128i si;
};

/* a and b are the inputs. x is the reference result and y is the C result.
   Off x86 both come from the C implementation. */
static union block a, b, x, y;

/* every_call repeats the same sequence for each input. at indexes the current
   call in that sequence. Keep its checksum, mismatch count and first mismatch. */
static struct { char const *name; unsigned long wrong; uint32_t sum; union block a, b, x, y; } calls[160];
static int call_count, at;

static int is_nan_bits(uint32_t v) { return (v & 0x7fffffff) > 0x7f800000; }
enum comparison { exact_bits, four_floats, two_doubles };
/* Compares the vector results, updates the C result's checksum and saves the first mismatch for each operation. */
static void compare(char const *name, enum comparison kind)
{
	int i, same = 1;
	if (!calls[at].name)
	{
		calls[at].name = name;
		call_count = at + 1;
	}
	if (kind == two_doubles)
		for (i = 0; i < 2; i++)
			same &= memcmp(&x.d[i], &y.d[i], 8) == 0 || (x.d[i] != x.d[i] && y.d[i] != y.d[i]);
	else
		for (i = 0; i < 4; i++)
			same &= x.w[i] == y.w[i] || (kind == four_floats && is_nan_bits(x.w[i]) && is_nan_bits(y.w[i]));

	/* Give equivalent NaNs the same checksum on every processor. */
	for (i = 0; i < 4; i++)
	{
		uint32_t v = y.w[i];
		if (kind == four_floats && is_nan_bits(v))
			v = 0x7fc00000;
		if (kind == two_doubles && y.d[i / 2] != y.d[i / 2])
			v = 0x7ff80000;
		calls[at].sum = checksum_word(calls[at].sum, v);
	}
	if (!same && !calls[at].wrong++)
	{
		calls[at].a = a;
		calls[at].b = b;
		calls[at].x = x;
		calls[at].y = y;
	}
	at++;
}

#define TELL(name, kind) compare(#name, kind)
#define PS_FLOATS(name, ...) (x.ps = REAL(name, __VA_ARGS__), y.ps = written_##name(__VA_ARGS__), TELL(name, four_floats))
#define PS_BITS(name, ...) (x.ps = REAL(name, __VA_ARGS__), y.ps = written_##name(__VA_ARGS__), TELL(name, exact_bits))
#define PD_DOUBLES(name, ...) (x.pd = REAL(name, __VA_ARGS__), y.pd = written_##name(__VA_ARGS__), TELL(name, two_doubles))
#define PD_BITS(name, ...) (x.pd = REAL(name, __VA_ARGS__), y.pd = written_##name(__VA_ARGS__), TELL(name, exact_bits))
#define SI(name, ...) (x.si = REAL(name, __VA_ARGS__), y.si = written_##name(__VA_ARGS__), TELL(name, exact_bits))
#define ONE(name, ...) (x.si = REAL(set1_epi32, REAL(name, __VA_ARGS__)), \
	y.si = REAL(set1_epi32, written_##name(__VA_ARGS__)), \
	TELL(name, exact_bits))
/* Store into a filled block so that extra writes within the block can show up. */
#define TO(name, type, value) (memset(&x, 0x5a, 16), memset(&y, 0x5a, 16), REAL(name, (type)(void *)&x, value), \
	written_##name((type)(void *)&y, value), TELL(name, exact_bits))

static void setting(void)
{
	PS_BITS(setzero_ps);
	PS_BITS(set1_ps, a.f[0]);
	PS_BITS(setr_ps, a.f[0], a.f[1], b.f[2], b.f[3]);
	PS_BITS(set_ss, a.f[1]);
	PD_BITS(setzero_pd);
	PD_BITS(set1_pd, a.d[0]);
	PD_BITS(setr_pd, a.d[1], b.d[0]);
	PD_BITS(set_sd, a.d[1]);
	SI(setzero_si128);
	SI(set1_epi32, (int)a.w[0]);
	SI(setr_epi32, (int)a.w[0], (int)a.w[1], (int)b.w[0], (int)b.w[1]);
	SI(set1_epi16, (short)a.w[0]);
	SI(setr_epi16, (short)a.w[0], (short)a.w[1], (short)a.w[2], (short)a.w[3], (short)b.w[0], (short)b.w[1], (short)b.w[2],
		(short)b.w[3]);
	SI(setr_epi8, (char)a.w[0], (char)a.w[1], (char)a.w[2], (char)a.w[3], (char)b.w[0], (char)b.w[1], (char)b.w[2],
		(char)b.w[3], (char)(a.w[0] >> 8), (char)(a.w[1] >> 8), (char)(a.w[2] >> 8), (char)(a.w[3] >> 8),
		(char)(b.w[0] >> 8), (char)(b.w[1] >> 8), (char)(b.w[2] >> 8), (char)(b.w[3] >> 8));
}

static void loading(int count)
{
	char room[64] __attribute__((aligned(16))); /* Offset the unaligned loads from a 16-byte boundary. */
	int k = 4 * (1 + (count & 1));
	memcpy(room + k, &a, 16);
	PS_BITS(loadu_ps, (float const *)(void *)(room + k));
	PS_BITS(load_ss, (float const *)(void *)(room + k));
	PS_BITS(loadl_pi, b.ps, (__m64 const *)(void *)(room + k));
	PS_BITS(loadh_pi, b.ps, (__m64 const *)(void *)(room + k));
	PD_BITS(load_sd, (double const *)(void *)(room + k));
	SI(loadu_si128, (__m128i const *)(void *)(room + k));
	SI(loadl_epi64, (__m128i const *)(void *)(room + k));
	SI(load_si128, &a.si);
}

static void storing(void)
{
	TO(store_ps, float *, a.ps);
	TO(storeu_ps, float *, a.ps);
	TO(stream_ps, float *, a.ps);
	TO(store_sd, double *, a.pd);
	TO(storel_pi, __m64 *, a.ps);
	TO(store_si128, __m128i *, a.si);
	TO(storeu_si128, __m128i *, a.si);
	TO(stream_si128, __m128i *, a.si);
	REAL(sfence);
	written_sfence();
	written_pause();
}

static void casts_and_moves(void)
{
	float g;
	SI(castps_si128, a.ps);
	PD_BITS(castps_pd, a.ps);
	PS_BITS(castpd_ps, a.pd);
	PS_BITS(castsi128_ps, a.si);
	x.si = y.si = REAL(setzero_si128);
	g = REAL(cvtss_f32, a.ps);
	memcpy(&x, &g, 4);
	g = written_cvtss_f32(a.ps);
	memcpy(&y, &g, 4);
	TELL(cvtss_f32, four_floats);
	ONE(cvtsi128_si32, a.si);
	SI(cvtsi32_si128, (int)a.w[0]);
	SI(move_epi64, a.si);
	PS_BITS(move_ss, a.ps, b.ps);
}

static void arithmetic(void)
{
	PS_FLOATS(add_ps, a.ps, b.ps);
	PS_FLOATS(sub_ps, a.ps, b.ps);
	PS_FLOATS(mul_ps, a.ps, b.ps);
	PS_FLOATS(div_ps, a.ps, b.ps);
	PS_FLOATS(sub_ss, a.ps, b.ps);
	PS_FLOATS(mul_ss, a.ps, b.ps);
	PS_FLOATS(div_ss, a.ps, b.ps);
	PD_DOUBLES(mul_pd, a.pd, b.pd);
	PD_DOUBLES(sub_sd, a.pd, b.pd);
	PS_FLOATS(sqrt_ps, a.ps);
	SI(add_epi16, a.si, b.si);
	SI(mullo_epi16, a.si, b.si);
	SI(mulhi_epu16, a.si, b.si);
	SI(sub_epi32, a.si, b.si);
	SI(add_epi32, a.si, b.si);
	SI(madd_epi16, a.si, b.si);
	SI(sad_epu8, a.si, b.si);
}

static void single_bits(int count)
{
	SI(srli_si128, a.si, 4);
	SI(srli_si128, a.si, 8);
	SI(srli_si128, a.si, 15);
	SI(srli_si128, a.si, 16);
	PS_BITS(and_ps, a.ps, b.ps);
	PS_BITS(andnot_ps, a.ps, b.ps);
	PS_BITS(or_ps, a.ps, b.ps);
	PS_BITS(xor_ps, a.ps, b.ps);
	PD_BITS(andnot_pd, a.pd, b.pd);
	SI(and_si128, a.si, b.si);
	SI(andnot_si128, a.si, b.si);
	SI(or_si128, a.si, b.si);
	SI(xor_si128, a.si, b.si);
	ONE(movemask_ps, a.ps);
	ONE(movemask_epi8, a.si);
	SI(slli_epi16, a.si, count);
	SI(srli_epi16, a.si, count);
	SI(slli_epi32, a.si, count);
	SI(srli_epi32, a.si, count);
	SI(srai_epi32, a.si, count);
}

static void comparing(void)
{
	PS_BITS(cmpeq_ps, a.ps, b.ps);
	PS_BITS(cmplt_ps, a.ps, b.ps);
	PS_BITS(cmple_ps, a.ps, b.ps);
	PS_BITS(cmpgt_ps, a.ps, b.ps);
	PS_BITS(cmpge_ps, a.ps, b.ps);
	PS_BITS(cmpunord_ps, a.ps, b.ps);
	SI(cmpeq_epi32, a.si, b.si);
	SI(cmpgt_epi32, a.si, b.si);
	SI(cmpgt_epi8, a.si, b.si);
	ONE(comige_ss, a.ps, b.ps);
	ONE(comineq_ss, a.ps, b.ps);
	ONE(comilt_sd, a.pd, b.pd);
	PS_BITS(min_ps, a.ps, b.ps);
	PS_BITS(max_ps, a.ps, b.ps);
	PS_BITS(max_ss, a.ps, b.ps);
}

static void packing_and_shuffling(void)
{
	PS_BITS(movelh_ps, a.ps, b.ps);
	PS_BITS(movehl_ps, a.ps, b.ps);
	PS_BITS(unpacklo_ps, a.ps, b.ps);
	PS_BITS(unpackhi_ps, a.ps, b.ps);
	PD_BITS(unpackhi_pd, a.pd, b.pd);
	SI(unpacklo_epi64, a.si, b.si);
	SI(unpackhi_epi64, a.si, b.si);
	SI(unpacklo_epi32, a.si, b.si);
	SI(unpackhi_epi32, a.si, b.si);
	SI(unpacklo_epi8, a.si, b.si);
	SI(unpacklo_epi16, a.si, b.si);
	SI(unpackhi_epi8, a.si, b.si);
	SI(unpackhi_epi16, a.si, b.si);
	SI(packus_epi16, a.si, b.si);
	SI(shuffle_epi8, a.si, b.si);
	PS_BITS(shuffle_ps, a.ps, b.ps, 0x1b);
	PS_BITS(shuffle_ps, a.ps, b.ps, 0xd8);
	PS_BITS(shuffle_ps, a.ps, b.ps, 0x4e);
	SI(shuffle_epi32, a.si, 0x4e);
	SI(shuffle_epi32, a.si, 0xb1);
	SI(shuffle_epi32, a.si, 0xf6);
}

/* Convert integers to floats and doubles, and doubles to floats. */
static void conversions_to_float_and_double(void)
{
	PS_FLOATS(cvtepi32_ps, a.si);
	PD_DOUBLES(cvtepi32_pd, a.si);
	PS_FLOATS(cvtpd_ps, a.pd);
	PS_FLOATS(cvtsd_ss, a.ps, b.pd);
}

/* Tests ordered vector multiplication and addition bit for bit, including the sign and payload of a propagated NaN.
   Explicit x86 instructions fix the operand order. */
static void ordered_steps(void)
{
	__m128 product = a.ps, sum = a.ps;
#if defined(__i386__) || defined(__x86_64__)
	__asm__("mulps %1, %0" : "+x"(product) : "x"(b.ps));
	__asm__("addps %1, %0" : "+x"(sum) : "x"(b.ps));
#else
	product = port_mul4_ordered(a.ps, b.ps);
	sum = port_add4_ordered(a.ps, b.ps);
#endif
	x.ps = product;
	y.ps = port_mul4_ordered(a.ps, b.ps);
	TELL(mul4_ordered, exact_bits);
	x.ps = sum;
	y.ps = port_add4_ordered(a.ps, b.ps);
	TELL(add4_ordered, exact_bits);
}

/* Convert floats to integers with the current rounding mode and with truncation. */
static void conversions_to_integer(void)
{
	ONE(cvtss_si32, a.ps);
	SI(cvtps_epi32, a.ps);
	SI(cvttps_epi32, a.ps);
}

/* Test conversion, multiplication and comparison with doubles in the range of floats,
   which random double bits seldom give. */
static void ordinary_double_cases(void)
{
	union block usual;
	usual.pd = REAL(setr_pd, a.f[0], (double)b.f[0] / 3.0);
	PS_FLOATS(cvtpd_ps, usual.pd);
	PS_FLOATS(cvtsd_ss, a.ps, REAL(unpackhi_pd, usual.pd, usual.pd));
	PD_DOUBLES(mul_pd, usual.pd, b.pd);
	ONE(comilt_sd, usual.pd, REAL(set1_pd, b.f[0]));
}

/* Runs every comparison once on the inputs a and b. count, from 0 to 39, is the shift count for single_bits,
   so it also goes past the width of a lane. loading uses its lowest bit to choose an offset. */
static void every_call(int count)
{
	at = 0;
	setting();
	loading(count);
	storing();
	casts_and_moves();
	arithmetic();
	single_bits(count);
	comparing();
	packing_and_shuffling();
	conversions_to_float_and_double();
	ordered_steps();
	conversions_to_integer();
	ordinary_double_cases();
}

/* Print the four words of a vector in memory order. */
static void print_block(const union block *value)
{
	printf("%08x %08x %08x %08x", value->w[0], value->w[1], value->w[2], value->w[3]);
}

int main(int argc, char **argv)
{
	enum { inputs_per_mode = 1024 };
	static int const modes[] = {FE_TONEAREST, FE_DOWNWARD, FE_UPWARD, FE_TOWARDZERO};
	const int mode_count = sizeof(modes) / sizeof(modes[0]);
	unsigned long inputs = argc > 1 ? strtoul(argv[1], NULL, 0) : 1000000, i, wrong = 0;
	int k;
	if (!inputs || (argc > 1 && argv[1][0] == '-'))
	{
		fprintf(stderr, "The number of vector inputs must be positive.\n");
		return 1;
	}
	for (i = 0; i < inputs; i++)
	{
		if (i % inputs_per_mode == 0 && fesetround(modes[i / inputs_per_mode % mode_count]))
		{
			fprintf(stderr, "Cannot set the vector test rounding mode.\n");
			return 1;
		}
		for (k = 0; k < 4; k++)
		{
			a.w[k] = word();
			b.w[k] = next_word() & 7 ? word() : a.w[k];
		}
		every_call((int)(next_word() % 40));
	}
	if (fesetround(FE_TONEAREST))
		return 1;
	for (k = 0; k < call_count; k++)
		if (calls[k].wrong)
		{
			printf("vectors: %s: %lu of %lu differ; first ", calls[k].name, calls[k].wrong, inputs);
			print_block(&calls[k].a);
			printf(" and ");
			print_block(&calls[k].b);
			printf(": ");
			print_block(&calls[k].x);
			printf(", written out ");
			print_block(&calls[k].y);
			printf("\n");
			wrong++;
		}
	if (argc > 2)
		for (k = 0; k < call_count; k++)
			printf("  sum %d-%s %08x\n", k, calls[k].name, calls[k].sum);
	printf("vectors: %d comparisons for each of %lu inputs in four rounding modes, %lu of them differ\n", call_count, inputs,
		wrong);
	return fflush(stdout) || ferror(stdout) || wrong != 0;
}
