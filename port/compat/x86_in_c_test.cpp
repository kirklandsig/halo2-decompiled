/* Compares the game's assembly blocks with their C++ replacements for x86_in_c_test.py.
   Start at subjects for the sampled tests. On x86, try_xmmintrin also checks the replacements in xmmintrin.h.
   The sampled tests accept two NaNs as equal. The exhaustive test in every compares every bit, including NaN bits.
   On ARM, the program reports checksums of the replacements for the driver to compare with the x86 run. */

#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "x86_test_words.h"

#define __forceinline inline __attribute__((always_inline))
#include "x86_in_c.h"
#define PORT_WRITTEN_OUT
#include "xmmintrin.h"

typedef float real;
typedef unsigned long dword;
typedef unsigned char byte;
#define BLOCK __attribute__((noinline)) static

/* ---- the blocks, and the calls that stand for them ---- */

#define TEXT_OF(x) #x
#define TEXT(x) TEXT_OF(x)
#define IN(name) TEXT(name.FORM)
/* On 32-bit x86, compile the assembly from .inc files in namespace block.
   Every build compiles the replacements from .call files in namespace call.
   BESIDE runs the assembly form of a call on 32-bit x86 and does nothing elsewhere. */
#if defined(__i386__)
#define ON_A_PC 1
#define BESIDE(what) block::what
namespace block
{
#define CALLED 0
#define FORM inc
#include "x86_in_c_test_blocks.h"
#undef CALLED
#undef FORM
}
#else
#define ON_A_PC 0
#define BESIDE(what) (void)0
#endif
namespace call
{
#define CALLED 1
#define FORM call
#include "x86_in_c_test_blocks.h"
}

/* ---- the inputs ---- */

static const uint32_t special[] = {
	0, 0x80000000, 1, 0x80000001,                    /* signed zeros and smallest subnormals */
	0x007fffff, 0x00800000, 0x80800000,              /* largest positive subnormal and smallest normals */
	0x3f800000, 0xbf800000, 0x3f000000, 0xbf000000,  /* +/-1 and +/-0.5 */
	0x3effffff,                                      /* just below 0.5 */
	0x3fc00000, 0x40200000, 0xbfc00000, 0xc0200000,  /* halfway between integers, +/-1.5 and +/-2.5 */
	0x4affffff, 0xcaffffff, 0x4b000001,              /* +/-(2^23 - 0.5) and 2^23 + 1 */
	0x4effffff, 0x4f000000, 0xcf000000, 0xcf000001,  /* either side of the signed 32-bit limits */
	0x4f7fffff,                                      /* just below 2^32 */
	0x7e7fffff, 0x7e800000,                          /* last nonzero reciprocal and first zero at 2^126 */
	0x7f7fffff, 0xff7fffff, 0x7f800000, 0xff800000,  /* largest finite magnitudes and infinities */
	0x7fc00000, 0xffc00000, 0x7f800001, 0xff812345   /* quiet and signaling NaNs of both signs */
};

/* Generates a floating-point test input, including cases halfway between integers.
   With wild set, it also draws arbitrary bit patterns and values from the special cases above. */
static real number(bool wild)
{
	const uint32_t kind = next_word() % 16;
	if (wild && kind < 6)
		return x86_float(next_word());
	if (wild && kind == 6)
		return x86_float(special[next_word() % (sizeof special / sizeof special[0])]);
	if (kind < 9)
		return (real)((int32_t)next_word() >> (next_word() % 31)) * 0.5f;
	if (kind < 12)
		return (real)(int32_t)next_word() * (1.0f / 2147483648.0f);
	return (real)(int32_t)next_word() * (1.0f / 2147483648.0f) * (real)(1 << next_word() % 12);
}
static void numbers(real *to, int count, bool wild)
{
	for (int i = 0; i < count; i++)
		to[i] = number(wild);
}

/* ---- the comparison ---- */

struct result
{
	const char *name;
	unsigned long inputs, wrong, nan_pairs;
	uint32_t sum; /* of the calls' answers: the same on every processor */
};
static bool failed;

static void same_bits(result *r, uint32_t block, uint32_t body)
{
	r->inputs++;
	r->sum = checksum_word(r->sum, body);
	if (ON_A_PC && block != body && r->wrong++ < 3)
		printf("  %s: the block gives %08x, the body %08x\n", r->name, block, body);
}
static bool is_not_nan(real v)
{
	return (x86_bits(v) & 0x7fffffff) <= 0x7f800000;
}
static void same_reals(result *r, real const *block, real const *body, int count)
{
	r->inputs++;
	for (int i = 0; i < count; i++)
		r->sum = checksum_word(r->sum, is_not_nan(body[i]) ? x86_bits(body[i]) : 0x7fc00000);
	if (!ON_A_PC)
		return;
	for (int i = 0; i < count; i++)
	{
		if (!is_not_nan(block[i]) && !is_not_nan(body[i]))
			r->nan_pairs++;
		else if (x86_bits(block[i]) != x86_bits(body[i]))
		{
			if (r->wrong++ < 3)
				printf("  %s: number %d: the block gives %08lx, the body %08lx\n", r->name, i, x86_bits(block[i]),
					x86_bits(body[i]));
			return;
		}
	}
}
#if ON_A_PC
#define SAME_BITS(name, arguments) same_bits(r, block::name arguments, call::name arguments)
#define SAME_REAL(name, arguments) \
	do { \
		const real one = block::name arguments, other = call::name arguments; \
		same_reals(r, &one, &other, 1); \
	} while (0)
#else
#define SAME_BITS(name, arguments) same_bits(r, 0, call::name arguments)
#define SAME_REAL(name, arguments) \
	do { \
		const real other = call::name arguments; \
		same_reals(r, &other, &other, 1); \
	} while (0)
#endif
/* Report one subject and remember any failure, including an empty trial. */
static void report_result(const result *r)
{
	printf("  %-24s %10lu inputs, %lu differ", r->name, r->inputs, r->wrong);
	if (r->nan_pairs)
		printf(" (%lu answers that are not a number on either side)", r->nan_pairs);
	printf("\n  sum %s %08lx\n", r->name, (unsigned long)r->sum);
	failed |= r->wrong != 0 || r->inputs == 0;
}

/* ---- Each try generates the inputs of one trial. On 32-bit x86 it compares both forms.
   The zero-based trial number i selects special cases. ---- */

#define ALIGNED __attribute__((aligned(16)))

static void try_real_to_long(result *r, long i)
{
	const real v = number(true);
	SAME_BITS(real_to_long, (v));
}

static void try_real_truncate(result *r, long i)
{
	const real v = number(true);
	SAME_BITS(real_truncate, (v));
}

static void try_floor_to_long(result *r, long i)
{
	const real v = number(true);
	SAME_BITS(floor_to_long, (v));
}

static void try_rsqrtss(result *r, long i)
{
	const real v = number(true);
	SAME_REAL(inverse_sqrt, (v));
}

static void try_rcpss(result *r, long i)
{
	const real v = number(true);
	SAME_REAL(reciprocal, (v));
}

static void try_bsf_bsr(result *r, long i)
{
	const dword mask = i ? next_word() << next_word() % 32 >> next_word() % 32 : 0;
	if (mask)
		SAME_BITS(first_bit, (mask));
	SAME_BITS(first_bit_or_none, (mask));
	SAME_BITS(highest_bit, (mask));
}

static void try_colours(result *r, long i)
{
	ALIGNED real a[16];
	numbers(a, 4, i % 2);
	SAME_BITS(pack_color4f, (a));
	SAME_BITS(pack_color3f, (a));
	SAME_BITS(pack_alpha3f, (a[3], a));
	SAME_BITS(pack_alpha, (a[0]));
}

static void try_pixel32_interpolate(result *r, long i)
{
	const real t = number(i % 4 == 0);
	const dword first = next_word(), second = next_word();
	SAME_BITS(pixel32, (t, second, first));
}

/* Keeps its buffer from one trial to the next and changes up to four bytes of it each time. */
static void try_checksum(result *r, long i)
{
	static byte buffer[512];
	for (int k = 0; k < 4; k++)
		buffer[next_word() % sizeof buffer] = (byte)next_word();
	const dword at = next_word() % 8, size = next_word() % (sizeof buffer - 8);
	SAME_BITS(checksum, (buffer + at, size));
}

/* Allow arbitrary float bits every eighth trial, starting with trial zero. */
static bool use_wild_inputs(long i)
{
	return i % 8 == 0;
}

static void try_dot9(result *r, long i)
{
	ALIGNED real a[16], b[16];
	numbers(a, 9, use_wild_inputs(i));
	numbers(b, 9, use_wild_inputs(i));
	SAME_REAL(dot9, (a, b));
}

static void try_squared_distance(result *r, long i)
{
	ALIGNED real a[16];
	numbers(a, 6, use_wild_inputs(i));
	SAME_REAL(squared_distance, (a, a + 3));
}

/* Only the first part of each aligned buffer belongs to the transform. */
enum
{
	k_matrix_floats = 1 + 9 + 3,       /* scale, three rows, translation */
	k_orientation_floats = 4 + 3 + 1,  /* quaternion, translation, scale */
	k_points_per_trial = 4,
	k_point_coordinates = 3 * k_points_per_trial
};

static void try_transform_points(result *r, long i)
{
	ALIGNED real a[16], left[16], right[16];
	numbers(a, k_matrix_floats, use_wild_inputs(i));
	numbers(left, k_point_coordinates, use_wild_inputs(i));
	memcpy(right, left, sizeof right);
	const long count = next_word() % (k_points_per_trial + 1);
	/* Transform up to four points in place. Compare all four so a write
	   beyond count also shows up. */
	BESIDE(points(a, count, left, left));
	call::points(a, count, right, right);
	same_reals(r, left, right, k_point_coordinates);
}

static void try_transform_product(result *r, long i)
{
	ALIGNED real a[16], b[16], left[16], right[16];
	const long destination = i % 3;  /* Zero writes to a separate buffer. */
	const bool overwrite_first = destination == 1;
	const bool overwrite_second = destination == 2;
	numbers(a, k_matrix_floats, use_wild_inputs(i));
	numbers(b, k_matrix_floats, use_wild_inputs(i));
	memcpy(left, overwrite_first ? a : b, sizeof left);
	memcpy(right, left, sizeof right);
	BESIDE(product(overwrite_first ? left : a, overwrite_second ? left : b, left));
	call::product(overwrite_first ? right : a, overwrite_second ? right : b, right);
	same_reals(r, left, right, k_matrix_floats);
}

static void try_orientation_to_matrix(result *r, long i)
{
	ALIGNED real a[16], left[16], right[16];
	numbers(a, k_orientation_floats, use_wild_inputs(i));
	/* Small quaternions exercise the identity rotation case near zero length. */
	if (i % 5 == 0)
		for (int k = 0; k < 4; k++)
			a[k] *= 0.01f;
	BESIDE(to_matrix(left, a));
	call::to_matrix(right, a);
	same_reals(r, left, right, k_matrix_floats);
}

static void try_rotation_between(result *r, long i)
{
	ALIGNED real a[16], b[16], left[16], right[16];
	numbers(a, 4, use_wild_inputs(i));
	numbers(b, 4, use_wild_inputs(i));
	const real t = number(use_wild_inputs(i));
	BESIDE(between(a, b, t, left));
	call::between(a, b, t, right);
	same_reals(r, left, right, 4);
}

static void try_rotation_load(result *r, long i)
{
	ALIGNED real left[16], right[16];
	uint32_t packed[2] = {next_word(), next_word()};
	if (i % 16 == 0)
		packed[next_word() % 2] = 0;
	if (i % 256 == 0)
		packed[0] = packed[1] = 0;
	BESIDE(load(packed, left));
	call::load(packed, right);
	same_reals(r, left, right, 4);
}

static void try_rotation_blend(result *r, long i)
{
	ALIGNED real left[16], right[16];
	uint32_t from[2] = {next_word(), next_word()}, to[2] = {next_word(), next_word()};
	const real t0 = number(use_wild_inputs(i)), t1 = number(use_wild_inputs(i));
	BESIDE(blend_macro(from, to, t0, t1, left));
	call::blend_macro(from, to, t0, t1, right);
	same_reals(r, left, right, 4);
}

static void try_rotation_blend_shorter(result *r, long i)
{
	ALIGNED real b[16], left[16], right[16];
	numbers(left, 4, use_wild_inputs(i));
	numbers(b, 4, use_wild_inputs(i));
	memcpy(right, left, sizeof right);
	const real t = number(use_wild_inputs(i));
	BESIDE(shorter(left, b, t));
	call::shorter(right, b, t);
	same_reals(r, left, right, 4);
}

static void try_rotation_product(result *r, long i)
{
	ALIGNED real a[16], b[16], left[16], right[16];
	numbers(a, 4, use_wild_inputs(i));
	numbers(b, 4, use_wild_inputs(i));
	BESIDE(multiply(a, b, left));
	call::multiply(a, b, right);
	same_reals(r, left, right, 4);
}

#if ON_A_PC
static void try_xmmintrin(result *r, long i)
{
	__m128 p, q, x, y;
	numbers(p.m128_f32, 4, i % 2);
	numbers(q.m128_f32, 4, i % 2);
	if (i % 3 == 0)
		q.m128_f32[next_word() % 4] = p.m128_f32[next_word() % 4];
#define BOTH(instruction, written_out) \
	x.v = instruction, y.v = written_out, same_reals(r, x.m128_f32, y.m128_f32, 4)
	BOTH(__builtin_ia32_minps(p.v, q.v), PORT_MINPS(p.v, q.v));
	BOTH(__builtin_ia32_maxps(p.v, q.v), PORT_MAXPS(p.v, q.v));
	x = p;
	/* Newer versions of clang have no built-in function for this instruction. */
	__asm__("sqrtss %0, %0" : "+x"(x.v));
	BOTH(x.v, _mm_sqrt_ss(p).v);
	BOTH(__builtin_ia32_rsqrtss(p.v), _mm_rsqrt_ss(p).v);
	BOTH(__builtin_ia32_shufps(p.v, q.v, 0x1b), PORT_SHUFPS(p.v, q.v, 0x1b));
	BOTH(__builtin_ia32_shufps(p.v, q.v, 0xc6), PORT_SHUFPS(p.v, q.v, 0xc6));
#undef BOTH
	same_bits(r, __builtin_ia32_movmskps(p.v), PORT_MOVMSKPS(p.v));
	same_bits(r, __builtin_ia32_movmskps(__builtin_ia32_cmpltps(p.v, q.v)), PORT_MOVMSKPS(PORT_CMPLTPS(p.v, q.v)));
	same_bits(r, __builtin_ia32_movmskps(__builtin_ia32_cmpleps(p.v, q.v)), PORT_MOVMSKPS(PORT_CMPLEPS(p.v, q.v)));
}
#endif

/* The first five subjects also run in every_part, in this order. */
static const struct { const char *name; void (*try_one)(result *r, long i); } subjects[] =
{
	{"real_to_long", try_real_to_long},
	{"real_truncate", try_real_truncate},
	{"floor_to_long", try_floor_to_long},
	{"rsqrtss", try_rsqrtss},
	{"rcpss", try_rcpss},
	{"bsf, bsr", try_bsf_bsr},
	{"colours", try_colours},
	{"pixel32_interpolate", try_pixel32_interpolate},
	{"checksum", try_checksum},
	{"dot9", try_dot9},
	{"squared_distance", try_squared_distance},
	{"transform_points", try_transform_points},
	{"transform_product", try_transform_product},
	{"orientation_to_matrix", try_orientation_to_matrix},
	{"rotation_between", try_rotation_between},
	{"rotation_load", try_rotation_load},
	{"rotation_blend", try_rotation_blend},
	{"rotation_blend_shorter", try_rotation_blend_shorter},
	{"rotation_product", try_rotation_product},
#if ON_A_PC
	{"xmmintrin.h", try_xmmintrin},
#endif
};

#if ON_A_PC
/* ---- every float there is ---- */

enum { k_parts = 6, k_kinds = 5 };
static unsigned long long every_wrong[k_parts][k_kinds];
static void *every_part(void *argument)
{
	const long part = (long)argument;
	for (uint64_t u = part; u < 0x100000000ull; u += k_parts)
	{
		const real v = x86_float((uint32_t)u);
		every_wrong[part][0] += block::real_to_long(v) != call::real_to_long(v);
		every_wrong[part][1] += block::real_truncate(v) != call::real_truncate(v);
		every_wrong[part][2] += block::floor_to_long(v) != call::floor_to_long(v);
		every_wrong[part][3] += x86_bits(block::inverse_sqrt(v)) != x86_bits(call::inverse_sqrt(v));
		every_wrong[part][4] += x86_bits(block::reciprocal(v)) != x86_bits(call::reciprocal(v));
	}
	return NULL;
}
static void every(void)
{
	pthread_t threads[k_parts];
	for (long i = 0; i < k_parts; i++)
	{
		int error = pthread_create(&threads[i], NULL, every_part, (void *)i);
		if (error)
		{
			fprintf(stderr, "Cannot start float test worker %ld (%s)\n", i, strerror(error));
			exit(1);
		}
	}
	for (int i = 0; i < k_parts; i++)
	{
		int error = pthread_join(threads[i], NULL);
		if (error)
		{
			fprintf(stderr, "Cannot join float test worker %d (%s)\n", i, strerror(error));
			exit(1);
		}
	}
	for (int k = 0; k < k_kinds; k++)
	{
		unsigned long long wrong = 0;
		for (int i = 0; i < k_parts; i++)
			wrong += every_wrong[i][k];
		printf("  %-24s every one of the 4,294,967,296 floats, %llu differ\n", subjects[k].name, wrong);
		failed |= wrong != 0;
	}
}
#endif

int main(int argc, char **argv)
{
	const long inputs = argc > 1 ? atol(argv[1]) : 1000000;
	for (const auto &subject : subjects)
	{
		result r = {};
		r.name = subject.name;
		r.sum = 2166136261u;
		for (long i = 0; i < inputs; i++)
			subject.try_one(&r, i);
		report_result(&r);
	}
#if ON_A_PC
	if (argc > 2)
		every();
#endif
	return fflush(stdout) || ferror(stdout) || failed;
}
