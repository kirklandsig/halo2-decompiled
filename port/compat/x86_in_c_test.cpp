/* port/compat/x86_in_c_test.cpp: the game's assembly blocks beside the calls
   of plain C bodies (x86_in_c.h) that not_x86/source.py puts in their place.
   x86_in_c_test.py writes each block, as the game's source has it, and its
   call to files that the functions of x86_in_c_test_blocks.h include, then
   builds and runs this. Each body gets a million inputs or more: numbers of every size,
   numbers half way between two integers, and the special ones. Two answers are
   the same when every bit is, or when both are not a number. */

#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define __forceinline inline __attribute__((always_inline))
#include "x86_in_c.h"
#define PORT_WRITTEN_OUT
#include "xmmintrin.h"

typedef float real;
typedef unsigned long dword;
typedef unsigned char byte;
#define BLOCK __attribute__((noinline)) static

/* ---- what the blocks name ---- */

struct color4f { real alpha, red, green, blue; };
struct color3f { real red, green, blue; };
struct quaternionf { real n[4]; };
struct row_matrix { real n[13]; };
extern "C" {
real g_math_real_zero = 0.0f;
real g_math_real_one = 1.0f;
real g_tag_function_color_blend_scale = 16384.0f;
__attribute__((aligned(16))) dword g_matrix4x3_quaternion_sign_mask[4] = {0x80000000, 0, 0, 0x80000000};
__attribute__((aligned(16))) dword g_animation_quaternion_sign_mask[4] = {0x80000000, 0, 0, 0};
}

/* ---- the blocks, and the calls that stand for them ---- */

struct point3f { real x, y, z; };
struct transform4x3f { real scale; real rows[12]; };
struct rigid_transform_scaled { quaternionf rotation; real place[3]; real scale; };

#define TEXT_OF(x) #x
#define TEXT(x) TEXT_OF(x)
#define IN(name) TEXT(name.FORM)
/* (another processor has the calls alone) */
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
#undef RECIPROCAL
#undef QUANTIZED_ROTATION_LOAD
#undef QUANTIZED_ROTATION_BLEND
namespace call
{
#define CALLED 1
#define FORM call
#include "x86_in_c_test_blocks.h"
}

/* ---- the inputs ---- */

static uint64_t state = 0x9e3779b97f4a7c15u;
static uint32_t any(void)
{
	state ^= state << 13;
	state ^= state >> 7;
	state ^= state << 17;
	return (uint32_t)(state >> 16);
}
static const uint32_t special[] = {
	0, 0x80000000, 1, 0x80000001, 0x7fffff, 0x800000, 0x80800000, 0x3f800000, 0xbf800000, 0x3f000000, 0xbf000000,
	0x3effffff, 0x3fc00000, 0x40200000, 0xbfc00000, 0xc0200000, 0x4affffff, 0xcaffffff, 0x4b000001, 0x4effffff,
	0x4f000000, 0xcf000000, 0xcf000001, 0x4f7fffff, 0x7e7fffff, 0x7e800000, 0x7f7fffff, 0xff7fffff, 0x7f800000,
	0xff800000, 0x7fc00000, 0xffc00000, 0x7f800001, 0xff812345};
/* a number: any bits at all, or one of the size the game has, or half way
   between two integers, or a special one */
static real number(bool wild)
{
	const uint32_t kind = any() % 16;
	if (wild && kind < 6)
		return x86_float(any());
	if (wild && kind == 6)
		return x86_float(special[any() % (sizeof special / sizeof special[0])]);
	if (kind < 9)
		return (real)((int32_t)any() >> (any() % 31)) * 0.5f;
	if (kind < 12)
		return (real)(int32_t)any() * (1.0f / 2147483648.0f);
	return (real)(int32_t)any() * (1.0f / 2147483648.0f) * (real)(1 << any() % 12);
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
	unsigned long inputs, wrong, none;
	uint32_t sum; /* of the calls' answers: the same on every processor */
};
static result results[32];
static int result_count;
static bool failed;

static result *begin(const char *name)
{
	result *r = &results[result_count++];
	r->name = name;
	r->sum = 2166136261u;
	return r;
}
static void add(result *r, uint32_t answer)
{
	r->sum = (r->sum ^ answer) * 16777619u;
	r->sum ^= r->sum >> 15;
}
static void same_bits(result *r, uint32_t block, uint32_t body)
{
	r->inputs++;
	add(r, body);
	if (ON_A_PC && block != body && r->wrong++ < 3)
		printf("  %s: the block gives %08x, the body %08x\n", r->name, block, body);
}
static bool is_number(real v)
{
	return (x86_bits(v) & 0x7fffffff) <= 0x7f800000;
}
static void same_reals(result *r, real const *block, real const *body, int count)
{
	r->inputs++;
	for (int i = 0; i < count; i++)
		add(r, is_number(body[i]) ? x86_bits(body[i]) : 0x7fc00000);
	if (!ON_A_PC)
		return;
	for (int i = 0; i < count; i++)
	{
		if (!is_number(block[i]) && !is_number(body[i]))
			r->none++;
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
	do { const real one = block::name arguments, other = call::name arguments; same_reals(r, &one, &other, 1); } while (0)
#else
#define SAME_BITS(name, arguments) same_bits(r, 0, call::name arguments)
#define SAME_REAL(name, arguments) do { const real other = call::name arguments; same_reals(r, &other, &other, 1); } while (0)
#endif
static void end(result *r)
{
	printf("  %-24s %10lu inputs, %lu differ", r->name, r->inputs, r->wrong);
	if (r->none)
		printf(" (%lu answers that are not a number on either side)", r->none);
	printf("\n  sum %s %08lx\n", r->name, (unsigned long)r->sum);
	failed |= r->wrong != 0 || r->inputs == 0;
}

#if ON_A_PC
/* ---- every float there is ---- */

enum { k_parts = 6, k_kinds = 5 };
static const char *const kind_names[k_kinds] = {"real_to_long", "real_truncate", "floor_to_long", "rsqrtss", "rcpss"};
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
		pthread_create(&threads[i], NULL, every_part, (void *)i);
	for (int i = 0; i < k_parts; i++)
		pthread_join(threads[i], NULL);
	for (int k = 0; k < k_kinds; k++)
	{
		unsigned long long wrong = 0;
		for (int i = 0; i < k_parts; i++)
			wrong += every_wrong[i][k];
		printf("  %-24s every one of the 4,294,967,296 floats, %llu differ\n", kind_names[k], wrong);
		failed |= wrong != 0;
	}
}
#endif

int main(int argc, char **argv)
{
	const long inputs = argc > 1 ? atol(argv[1]) : 1000000;
	result *r;
	__attribute__((aligned(16))) real a[16], b[16], left[16], right[16];
	long i;

	r = begin("real_to_long");
	for (i = 0; i < inputs; i++)
	{
		const real v = number(true);
		SAME_BITS(real_to_long, (v));
	}
	end(r);
	r = begin("real_truncate");
	for (i = 0; i < inputs; i++)
	{
		const real v = number(true);
		SAME_BITS(real_truncate, (v));
	}
	end(r);
	r = begin("floor_to_long");
	for (i = 0; i < inputs; i++)
	{
		const real v = number(true);
		SAME_BITS(floor_to_long, (v));
		SAME_BITS(floor_016ae0, (v));
		SAME_BITS(floor_texture, (v));
		SAME_BITS(floor_180b60, (v));
	}
	end(r);
	r = begin("rsqrtss");
	for (i = 0; i < inputs; i++)
	{
		const real v = number(true);
		SAME_REAL(inverse_sqrt, (v));
		SAME_REAL(inverse_sqrt_02b400, (v));
		SAME_REAL(inverse_sqrt_249170, (v));
		SAME_REAL(inverse_sqrt_13b390, (v));
	}
	end(r);
	r = begin("rcpss");
	for (i = 0; i < inputs; i++)
	{
		const real v = number(true);
		SAME_REAL(reciprocal, (v));
	}
	end(r);
	r = begin("bsf, bsr");
	for (i = 0; i < inputs; i++)
	{
		const dword mask = i ? any() << any() % 32 >> any() % 32 : 0;
		SAME_BITS(first_bit, (mask));
		SAME_BITS(highest_bit, (mask));
	}
	end(r);
	r = begin("colours");
	for (i = 0; i < inputs; i++)
	{
		numbers(a, 4, i % 2);
		SAME_BITS(pack_color4f, ((color4f *)a));
		SAME_BITS(ribbon_pixel, ((color4f *)a));
		SAME_BITS(pack_color3f, ((color3f *)a));
		SAME_BITS(pack_alpha3f, (a[3], (color3f *)a));
		SAME_BITS(pack_alpha, (a[0]));
	}
	end(r);
	r = begin("pixel32_interpolate");
	for (i = 0; i < inputs; i++)
	{
		const real t = number(i % 4 == 0);
		const dword first = any(), second = any();
		SAME_BITS(pixel32, (t, second, first));
	}
	end(r);
	r = begin("checksum");
	{
		static byte buffer[512];
		for (i = 0; i < inputs; i++)
		{
			for (int k = 0; k < 4; k++)
				buffer[any() % sizeof buffer] = (byte)any();
			const dword at = any() % 8, size = any() % (sizeof buffer - 8);
			SAME_BITS(checksum, (buffer + at, size));
		}
	}
	end(r);
	r = begin("dot9");
	for (i = 0; i < inputs; i++)
	{
		numbers(a, 9, i % 8 == 0);
		numbers(b, 9, i % 8 == 0);
		SAME_REAL(dot9, (a, b));
	}
	end(r);
	r = begin("distance");
	for (i = 0; i < inputs; i++)
	{
		numbers(a, 6, i % 8 == 0);
		SAME_REAL(distance, ((point3f *)a, (point3f *)(a + 3)));
	}
	end(r);
	r = begin("transform_points");
	for (i = 0; i < inputs; i++)
	{
		numbers(a, 13, i % 8 == 0);
		numbers(left, 12, i % 8 == 0);
		memcpy(right, left, sizeof right);
		const long count = any() % 5;
		BESIDE(points((transform4x3f *)a, count, (point3f *)left, (point3f *)left));
		call::points((transform4x3f *)a, count, (point3f *)right, (point3f *)right);
		same_reals(r, left, right, 12);
	}
	end(r);
	r = begin("transform_product");
	for (i = 0; i < inputs; i++)
	{
		/* the result is a matrix of its own, or the first one, or the second */
		numbers(a, 13, i % 8 == 0);
		numbers(b, 13, i % 8 == 0);
		memcpy(left, i % 3 == 1 ? a : b, sizeof left);
		memcpy(right, left, sizeof right);
		BESIDE(product((transform4x3f *)(i % 3 == 1 ? left : a), (transform4x3f *)(i % 3 == 2 ? left : b), (transform4x3f *)left));
		call::product((transform4x3f *)(i % 3 == 1 ? right : a), (transform4x3f *)(i % 3 == 2 ? right : b),
			(transform4x3f *)right);
		same_reals(r, left, right, 13);
	}
	end(r);
	r = begin("orientation_to_matrix");
	for (i = 0; i < inputs; i++)
	{
		numbers(a, 8, i % 8 == 0);
		if (i % 5 == 0)
			for (int k = 0; k < 4; k++)
				a[k] *= 0.01f;
		BESIDE(to_matrix((transform4x3f *)left, (rigid_transform_scaled *)a));
		call::to_matrix((transform4x3f *)right, (rigid_transform_scaled *)a);
		same_reals(r, left, right, 13);
	}
	end(r);
	r = begin("rotation_between");
	for (i = 0; i < inputs; i++)
	{
		numbers(a, 4, i % 8 == 0);
		numbers(b, 4, i % 8 == 0);
		const real t = number(i % 8 == 0);
		BESIDE(between((quaternionf *)a, (quaternionf *)b, t, (quaternionf *)left));
		call::between((quaternionf *)a, (quaternionf *)b, t, (quaternionf *)right);
		same_reals(r, left, right, 4);
	}
	end(r);
	r = begin("rotation_load");
	for (i = 0; i < inputs; i++)
	{
		uint32_t packed[2] = {any(), any()};
		if (i % 16 == 0)
			packed[any() % 2] = 0;
		if (i % 256 == 0)
			packed[0] = packed[1] = 0;
		BESIDE(load_first(packed, (quaternionf *)left));
		call::load_first(packed, (quaternionf *)right);
		same_reals(r, left, right, 4);
		BESIDE(load_node(packed, (quaternionf *)left));
		call::load_node(packed, (quaternionf *)right);
		same_reals(r, left, right, 4);
		BESIDE(load_macro(packed, (quaternionf *)left));
		call::load_macro(packed, (quaternionf *)right);
		same_reals(r, left, right, 4);
	}
	end(r);
	r = begin("rotation_blend");
	for (i = 0; i < inputs; i++)
	{
		uint32_t from[2] = {any(), any()}, to[2] = {any(), any()};
		const real t0 = number(i % 8 == 0), t1 = number(i % 8 == 0);
		BESIDE(blend_macro(from, to, t0, t1, (quaternionf *)left));
		call::blend_macro(from, to, t0, t1, (quaternionf *)right);
		same_reals(r, left, right, 4);
	}
	end(r);
	r = begin("rotation_blend_shorter");
	for (i = 0; i < inputs; i++)
	{
		numbers(left, 4, i % 8 == 0);
		numbers(b, 4, i % 8 == 0);
		memcpy(right, left, sizeof right);
		const real t = number(i % 8 == 0);
		BESIDE(shorter((quaternionf *)left, (quaternionf *)b, t));
		call::shorter((quaternionf *)right, (quaternionf *)b, t);
		same_reals(r, left, right, 4);
	}
	end(r);
	r = begin("rotation_product");
	for (i = 0; i < inputs; i++)
	{
		numbers(a, 4, i % 8 == 0);
		numbers(b, 4, i % 8 == 0);
		BESIDE(multiply((quaternionf *)a, (quaternionf *)b, (quaternionf *)left));
		call::multiply((quaternionf *)a, (quaternionf *)b, (quaternionf *)right);
		same_reals(r, left, right, 4);
	}
	end(r);
#if ON_A_PC
	r = begin("xmmintrin.h");
	for (i = 0; i < inputs; i++)
	{
		__m128 p, q, x, y;
		numbers(p.m128_f32, 4, i % 2);
		numbers(q.m128_f32, 4, i % 2);
		if (i % 3 == 0)
			q.m128_f32[any() % 4] = p.m128_f32[any() % 4];
#define BOTH(instruction, written_out) \
	x.v = instruction, y.v = written_out, same_reals(r, x.m128_f32, y.m128_f32, 4)
		BOTH(__builtin_ia32_minps(p.v, q.v), PORT_MINPS(p.v, q.v));
		BOTH(__builtin_ia32_maxps(p.v, q.v), PORT_MAXPS(p.v, q.v));
		BOTH(__builtin_ia32_sqrtss(p.v), PORT_SQRTSS(p.v));
		BOTH(__builtin_ia32_rsqrtss(p.v), _mm_rsqrt_ss(p).v);
		BOTH(__builtin_ia32_shufps(p.v, q.v, 0x1b), PORT_SHUFPS(p.v, q.v, 0x1b));
		BOTH(__builtin_ia32_shufps(p.v, q.v, 0xc6), PORT_SHUFPS(p.v, q.v, 0xc6));
#undef BOTH
		same_bits(r, __builtin_ia32_movmskps(p.v), PORT_MOVMSKPS(p.v));
		same_bits(r, __builtin_ia32_movmskps(__builtin_ia32_cmpltps(p.v, q.v)), PORT_MOVMSKPS(PORT_CMPLTPS(p.v, q.v)));
		same_bits(r, __builtin_ia32_movmskps(__builtin_ia32_cmpleps(p.v, q.v)), PORT_MOVMSKPS(PORT_CMPLEPS(p.v, q.v)));
	}
	end(r);
#endif
#if ON_A_PC
	if (argc > 2)
		every();
#endif
	return failed;
}
