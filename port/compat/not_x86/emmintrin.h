/* port/compat/not_x86/emmintrin.h: the four-wide vector calls that the port's
   own C files make, in plain C, for a processor that is not an x86.

   A folder of its own, so that only such a build has it on its include path: on
   a PC the compiler's header of this name is the one to take. It has the calls
   the port uses and no others, on the vector types of clang and GCC, so the
   compiler makes the processor's own vector instructions of them where it has
   any. The eight-wide calls are not here: the files that use them ask for an x86
   first.

   Each call answers as the PC's instruction does, for every operand:
   - min and max give the second operand when the two do not compare;
   - a float out of an integer's range becomes 0x80000000;
   - the conversions that round do so in the way the control word names.
   port/compat/vectors_test.c compares them with the instructions. It includes
   this file with PORT_VECTOR_NAME set, which gives the calls other names; on a
   PC the types are then the compiler's own.

   Not the same: an operation without a result gives a "not a number" with its
   sign set on x86 and clear on ARM. */

#ifndef PORT_NOT_X86_EMMINTRIN_H
#define PORT_NOT_X86_EMMINTRIN_H

#include <stdint.h>

#include "x86_names.h"

#if !defined(__i386__) && !defined(__x86_64__)
typedef float __m128 __attribute__((__vector_size__(16), __aligned__(16), __may_alias__));
typedef double __m128d __attribute__((__vector_size__(16), __aligned__(16), __may_alias__));
typedef long long __m128i __attribute__((__vector_size__(16), __aligned__(16), __may_alias__));
typedef long long __m64 __attribute__((__vector_size__(8), __aligned__(8), __may_alias__));
#endif

#ifndef PORT_VECTOR_NAME
#define PORT_VECTOR_NAME(name) _mm_##name

#define _MM_SHUFFLE(d, c, b, a) (((d) << 6) | ((c) << 4) | ((b) << 2) | (a))
#define _MM_EXCEPT_INVALID 0x0001
#define _MM_HINT_T0 3
#define _MM_TRANSPOSE4_PS(a, b, c, d) \
	do \
	{ \
		__m128 port_ab = _mm_unpacklo_ps(a, b), port_cd = _mm_unpacklo_ps(c, d); \
		__m128 port_ef = _mm_unpackhi_ps(a, b), port_gh = _mm_unpackhi_ps(c, d); \
		(a) = _mm_movelh_ps(port_ab, port_cd); \
		(b) = _mm_movehl_ps(port_cd, port_ab); \
		(c) = _mm_movelh_ps(port_ef, port_gh); \
		(d) = _mm_movehl_ps(port_gh, port_ef); \
	} while (0)
#define _mm_prefetch(address, hint) __builtin_prefetch((void const *)(address), 0, hint)
#define _mm_shuffle_ps(a, b, order) PORT_SHUFFLE_PS(a, b, order)
#define _mm_shuffle_epi32(a, order) PORT_SHUFFLE_EPI32(a, order)
#endif

typedef int32_t port_v4i __attribute__((__vector_size__(16)));
typedef uint32_t port_v4u __attribute__((__vector_size__(16)));
typedef int16_t port_v8i __attribute__((__vector_size__(16)));
typedef uint16_t port_v8u __attribute__((__vector_size__(16)));
typedef uint8_t port_v16u __attribute__((__vector_size__(16)));
typedef signed char port_v16i __attribute__((__vector_size__(16)));

#define PORT_VECTOR(type, name) static __inline__ __attribute__((__always_inline__, __unused__)) type PORT_VECTOR_NAME(name)

#define PORT_SHUFFLE_PS(a, b, order) ((__m128)__builtin_shufflevector((__m128)(a), (__m128)(b), \
	(order) & 3, ((order) >> 2) & 3, 4 + (((order) >> 4) & 3), 4 + (((order) >> 6) & 3)))
#define PORT_SHUFFLE_EPI32(a, order) ((__m128i)__builtin_shufflevector((port_v4i)(a), (port_v4i)(a), \
	(order) & 3, ((order) >> 2) & 3, ((order) >> 4) & 3, ((order) >> 6) & 3))

/* ---- making, loading and storing ---- */

PORT_VECTOR(__m128, setzero_ps)(void) { return (__m128){0.0f, 0.0f, 0.0f, 0.0f}; }
PORT_VECTOR(__m128, set1_ps)(float a) { return (__m128){a, a, a, a}; }
PORT_VECTOR(__m128, setr_ps)(float a, float b, float c, float d) { return (__m128){a, b, c, d}; }
PORT_VECTOR(__m128, set_ss)(float a) { return (__m128){a, 0.0f, 0.0f, 0.0f}; }
PORT_VECTOR(__m128d, setzero_pd)(void) { return (__m128d){0.0, 0.0}; }
PORT_VECTOR(__m128d, set1_pd)(double a) { return (__m128d){a, a}; }
PORT_VECTOR(__m128d, setr_pd)(double a, double b) { return (__m128d){a, b}; }
PORT_VECTOR(__m128d, set_sd)(double a) { return (__m128d){a, 0.0}; }
PORT_VECTOR(__m128i, setzero_si128)(void) { return (__m128i){0, 0}; }
PORT_VECTOR(__m128i, set1_epi32)(int a) { return (__m128i)(port_v4i){a, a, a, a}; }
PORT_VECTOR(__m128i, setr_epi32)(int a, int b, int c, int d) { return (__m128i)(port_v4i){a, b, c, d}; }
PORT_VECTOR(__m128i, set1_epi16)(short a) { return (__m128i)(port_v8i){a, a, a, a, a, a, a, a}; }
PORT_VECTOR(__m128i, setr_epi16)(short a, short b, short c, short d, short e, short f, short g, short h)
{
	return (__m128i)(port_v8i){a, b, c, d, e, f, g, h};
}
PORT_VECTOR(__m128i, setr_epi8)(char a, char b, char c, char d, char e, char f, char g, char h, char i, char j,
	char k, char l, char m, char n, char o, char p)
{
	return (__m128i)(port_v16u){(uint8_t)a, (uint8_t)b, (uint8_t)c, (uint8_t)d, (uint8_t)e, (uint8_t)f, (uint8_t)g,
		(uint8_t)h, (uint8_t)i, (uint8_t)j, (uint8_t)k, (uint8_t)l, (uint8_t)m, (uint8_t)n, (uint8_t)o, (uint8_t)p};
}

/* From or to any address. The pointers of these calls have aligned types, by
   which a compiler would take the address for an aligned one; here it is an
   address alone. The other loads and stores are given 16 bytes' alignment. */
static __inline__ __attribute__((__always_inline__, __unused__)) void port_loose_copy(void *to, void const *from,
	unsigned int bytes)
{
	__builtin_memcpy(to, from, bytes);
}
PORT_VECTOR(__m128, loadu_ps)(float const *from) { __m128 r; port_loose_copy(&r, from, 16); return r; }
PORT_VECTOR(__m128, load_ss)(float const *from) { return (__m128){*from, 0.0f, 0.0f, 0.0f}; }
PORT_VECTOR(void, store_ps)(float *to, __m128 a) { *(__m128 *)(void *)to = a; }
PORT_VECTOR(void, storeu_ps)(float *to, __m128 a) { port_loose_copy(to, &a, 16); }
PORT_VECTOR(void, stream_ps)(float *to, __m128 a) { *(__m128 *)(void *)to = a; }
PORT_VECTOR(__m128, loadl_pi)(__m128 a, __m64 const *from) { port_loose_copy(&a, from, 8); return a; }
PORT_VECTOR(void, storel_pi)(__m64 *to, __m128 a) { port_loose_copy(to, &a, 8); }
PORT_VECTOR(__m128, loadh_pi)(__m128 a, __m64 const *from) { port_loose_copy((char *)&a + 8, from, 8); return a; }
PORT_VECTOR(__m128d, load_sd)(double const *from) { __m128d r = {0.0, 0.0}; port_loose_copy(&r, from, 8); return r; }
PORT_VECTOR(void, store_sd)(double *to, __m128d a) { port_loose_copy(to, &a, 8); }
PORT_VECTOR(__m128i, load_si128)(__m128i const *from) { return *from; }
PORT_VECTOR(__m128i, loadu_si128)(__m128i const *from) { __m128i r; port_loose_copy(&r, from, 16); return r; }
PORT_VECTOR(__m128i, loadl_epi64)(__m128i const *from) { __m128i r = {0, 0}; port_loose_copy(&r, from, 8); return r; }
PORT_VECTOR(void, store_si128)(__m128i *to, __m128i a) { *to = a; }
PORT_VECTOR(void, storeu_si128)(__m128i *to, __m128i a) { port_loose_copy(to, &a, 16); }
PORT_VECTOR(void, stream_si128)(__m128i *to, __m128i a) { *to = a; }

/* ---- the same bits as another type, and single parts ---- */

PORT_VECTOR(__m128i, castps_si128)(__m128 a) { return (__m128i)a; }
PORT_VECTOR(__m128d, castps_pd)(__m128 a) { return (__m128d)a; }
PORT_VECTOR(__m128, castpd_ps)(__m128d a) { return (__m128)a; }
PORT_VECTOR(__m128, castsi128_ps)(__m128i a) { return (__m128)a; }
PORT_VECTOR(float, cvtss_f32)(__m128 a) { return a[0]; }
PORT_VECTOR(int, cvtsi128_si32)(__m128i a) { return ((port_v4i)a)[0]; }
PORT_VECTOR(__m128i, cvtsi32_si128)(int a) { return (__m128i)(port_v4i){a, 0, 0, 0}; }
PORT_VECTOR(__m128i, move_epi64)(__m128i a) { return (__m128i){a[0], 0}; }
PORT_VECTOR(__m128, move_ss)(__m128 a, __m128 b) { a[0] = b[0]; return a; }

/* ---- arithmetic ---- */

PORT_VECTOR(__m128, add_ps)(__m128 a, __m128 b) { return a + b; }
PORT_VECTOR(__m128, sub_ps)(__m128 a, __m128 b) { return a - b; }
PORT_VECTOR(__m128, mul_ps)(__m128 a, __m128 b) { return a * b; }
PORT_VECTOR(__m128, div_ps)(__m128 a, __m128 b) { return a / b; }
PORT_VECTOR(__m128, sub_ss)(__m128 a, __m128 b) { a[0] -= b[0]; return a; }
PORT_VECTOR(__m128, mul_ss)(__m128 a, __m128 b) { a[0] *= b[0]; return a; }
PORT_VECTOR(__m128, div_ss)(__m128 a, __m128 b) { a[0] /= b[0]; return a; }
PORT_VECTOR(__m128d, mul_pd)(__m128d a, __m128d b) { return a * b; }
PORT_VECTOR(__m128d, sub_sd)(__m128d a, __m128d b) { a[0] -= b[0]; return a; }
PORT_VECTOR(__m128, sqrt_ps)(__m128 a)
{
	return (__m128){__builtin_sqrtf(a[0]), __builtin_sqrtf(a[1]), __builtin_sqrtf(a[2]), __builtin_sqrtf(a[3])};
}
PORT_VECTOR(__m128i, add_epi16)(__m128i a, __m128i b) { return (__m128i)((port_v8u)a + (port_v8u)b); }
PORT_VECTOR(__m128i, mullo_epi16)(__m128i a, __m128i b) { return (__m128i)((port_v8u)a * (port_v8u)b); }
PORT_VECTOR(__m128i, mulhi_epu16)(__m128i a, __m128i b)
{
	port_v8u x = (port_v8u)a, y = (port_v8u)b;
	int i;
	for (i = 0; i < 8; i++)
		x[i] = (uint16_t)(((uint32_t)x[i] * y[i]) >> 16);
	return (__m128i)x;
}
PORT_VECTOR(__m128i, add_epi32)(__m128i a, __m128i b) { return (__m128i)((port_v4u)a + (port_v4u)b); }
PORT_VECTOR(__m128i, sub_epi32)(__m128i a, __m128i b) { return (__m128i)((port_v4u)a - (port_v4u)b); }
/* the products of two neighbours, added */
PORT_VECTOR(__m128i, madd_epi16)(__m128i a, __m128i b)
{
	port_v8i x = (port_v8i)a, y = (port_v8i)b;
	port_v4u sum = {0, 0, 0, 0};
	int i;
	for (i = 0; i < 8; i++)
		sum[i / 2] += (uint32_t)((int32_t)x[i] * y[i]);
	return (__m128i)sum;
}
/* the distances of eight bytes and eight, added */
PORT_VECTOR(__m128i, sad_epu8)(__m128i a, __m128i b)
{
	port_v16u x = (port_v16u)a, y = (port_v16u)b;
	__m128i sum = {0, 0};
	int i;
	for (i = 0; i < 16; i++)
		sum[i / 8] += x[i] > y[i] ? x[i] - y[i] : y[i] - x[i];
	return sum;
}

/* ---- bits ---- */

PORT_VECTOR(__m128, and_ps)(__m128 a, __m128 b) { return (__m128)((port_v4u)a & (port_v4u)b); }
PORT_VECTOR(__m128, andnot_ps)(__m128 a, __m128 b) { return (__m128)(~(port_v4u)a & (port_v4u)b); }
PORT_VECTOR(__m128, or_ps)(__m128 a, __m128 b) { return (__m128)((port_v4u)a | (port_v4u)b); }
PORT_VECTOR(__m128, xor_ps)(__m128 a, __m128 b) { return (__m128)((port_v4u)a ^ (port_v4u)b); }
PORT_VECTOR(__m128d, andnot_pd)(__m128d a, __m128d b) { return (__m128d)(~(port_v4u)a & (port_v4u)b); }
PORT_VECTOR(__m128i, and_si128)(__m128i a, __m128i b) { return a & b; }
PORT_VECTOR(__m128i, andnot_si128)(__m128i a, __m128i b) { return ~a & b; }
PORT_VECTOR(__m128i, or_si128)(__m128i a, __m128i b) { return a | b; }
PORT_VECTOR(__m128i, xor_si128)(__m128i a, __m128i b) { return a ^ b; }
PORT_VECTOR(int, movemask_ps)(__m128 a)
{
	port_v4u bits = (port_v4u)a >> 31;
#if defined(__APPLE__) && defined(__aarch64__)
	/* one sum across the lanes, not four moves to the integer registers */
	return (int)__builtin_reduce_add(bits * (port_v4u){1, 2, 4, 8});
#else
	return (int)(bits[0] | bits[1] << 1 | bits[2] << 2 | bits[3] << 3);
#endif
}
PORT_VECTOR(int, movemask_epi8)(__m128i a)
{
	port_v16u bits = (port_v16u)a >> 7;
	int i, mask = 0;
	for (i = 0; i < 16; i++)
		mask |= bits[i] << i;
	return mask;
}
/* (a count as large as the part or larger leaves zeros, or the sign) */
PORT_VECTOR(__m128i, slli_epi16)(__m128i a, int count)
{
	return (unsigned)count > 15 ? (__m128i){0, 0} : (__m128i)((port_v8u)a << (uint16_t)count);
}
PORT_VECTOR(__m128i, srli_epi16)(__m128i a, int count)
{
	return (unsigned)count > 15 ? (__m128i){0, 0} : (__m128i)((port_v8u)a >> (uint16_t)count);
}
PORT_VECTOR(__m128i, slli_epi32)(__m128i a, int count)
{
	return (unsigned)count > 31 ? (__m128i){0, 0} : (__m128i)((port_v4u)a << (uint32_t)count);
}
PORT_VECTOR(__m128i, srli_epi32)(__m128i a, int count)
{
	return (unsigned)count > 31 ? (__m128i){0, 0} : (__m128i)((port_v4u)a >> (uint32_t)count);
}
/* the whole vector, by bytes */
PORT_VECTOR(__m128i, srli_si128)(__m128i a, int count)
{
	port_v16u x = (port_v16u)a, y = (port_v16u){0};
	int i;
	for (i = 0; i + (count & 0xff) < 16; i++)
		y[i] = x[i + (count & 0xff)];
	return (__m128i)y;
}
PORT_VECTOR(__m128i, srai_epi32)(__m128i a, int count)
{
	return (__m128i)((port_v4i)a >> ((unsigned)count > 31 ? 31 : count));
}

/* ---- comparisons: all bits set where they hold ---- */

PORT_VECTOR(__m128, cmpeq_ps)(__m128 a, __m128 b) { return (__m128)(a == b); }
PORT_VECTOR(__m128, cmplt_ps)(__m128 a, __m128 b) { return (__m128)(a < b); }
PORT_VECTOR(__m128, cmple_ps)(__m128 a, __m128 b) { return (__m128)(a <= b); }
PORT_VECTOR(__m128, cmpgt_ps)(__m128 a, __m128 b) { return (__m128)(a > b); }
PORT_VECTOR(__m128, cmpge_ps)(__m128 a, __m128 b) { return (__m128)(a >= b); }
PORT_VECTOR(__m128, cmpunord_ps)(__m128 a, __m128 b) { return (__m128)~((a == a) & (b == b)); }
PORT_VECTOR(__m128i, cmpeq_epi32)(__m128i a, __m128i b) { return (__m128i)((port_v4i)a == (port_v4i)b); }
PORT_VECTOR(__m128i, cmpgt_epi32)(__m128i a, __m128i b) { return (__m128i)((port_v4i)a > (port_v4i)b); }
PORT_VECTOR(__m128i, cmpgt_epi8)(__m128i a, __m128i b) { return (__m128i)((port_v16i)a > (port_v16i)b); }
PORT_VECTOR(int, comige_ss)(__m128 a, __m128 b) { return a[0] >= b[0]; }
PORT_VECTOR(int, comineq_ss)(__m128 a, __m128 b) { return a[0] != b[0]; }
PORT_VECTOR(int, comilt_sd)(__m128d a, __m128d b) { return a[0] < b[0]; }
PORT_VECTOR(__m128, min_ps)(__m128 a, __m128 b)
{
	port_v4i first = a < b;
	return (__m128)((first & (port_v4i)a) | (~first & (port_v4i)b));
}
PORT_VECTOR(__m128, max_ps)(__m128 a, __m128 b)
{
	port_v4i first = a > b;
	return (__m128)((first & (port_v4i)a) | (~first & (port_v4i)b));
}
PORT_VECTOR(__m128, max_ss)(__m128 a, __m128 b) { a[0] = a[0] > b[0] ? a[0] : b[0]; return a; }

/* ---- parts put elsewhere ---- */

PORT_VECTOR(__m128, movelh_ps)(__m128 a, __m128 b) { return __builtin_shufflevector(a, b, 0, 1, 4, 5); }
PORT_VECTOR(__m128, movehl_ps)(__m128 a, __m128 b) { return __builtin_shufflevector(a, b, 6, 7, 2, 3); }
PORT_VECTOR(__m128, unpacklo_ps)(__m128 a, __m128 b) { return __builtin_shufflevector(a, b, 0, 4, 1, 5); }
PORT_VECTOR(__m128, unpackhi_ps)(__m128 a, __m128 b) { return __builtin_shufflevector(a, b, 2, 6, 3, 7); }
PORT_VECTOR(__m128d, unpackhi_pd)(__m128d a, __m128d b) { return __builtin_shufflevector(a, b, 1, 3); }
PORT_VECTOR(__m128i, unpacklo_epi64)(__m128i a, __m128i b) { return (__m128i){a[0], b[0]}; }
PORT_VECTOR(__m128i, unpackhi_epi64)(__m128i a, __m128i b) { return (__m128i){a[1], b[1]}; }
PORT_VECTOR(__m128i, unpacklo_epi32)(__m128i a, __m128i b)
{
	return (__m128i)__builtin_shufflevector((port_v4i)a, (port_v4i)b, 0, 4, 1, 5);
}
PORT_VECTOR(__m128i, unpackhi_epi32)(__m128i a, __m128i b)
{
	return (__m128i)__builtin_shufflevector((port_v4i)a, (port_v4i)b, 2, 6, 3, 7);
}
PORT_VECTOR(__m128i, unpacklo_epi8)(__m128i a, __m128i b)
{
	return (__m128i)__builtin_shufflevector((port_v16u)a, (port_v16u)b, 0, 16, 1, 17, 2, 18, 3, 19, 4, 20, 5, 21, 6, 22,
		7, 23);
}
PORT_VECTOR(__m128i, unpackhi_epi8)(__m128i a, __m128i b)
{
	return (__m128i)__builtin_shufflevector((port_v16u)a, (port_v16u)b, 8, 24, 9, 25, 10, 26, 11, 27, 12, 28, 13, 29, 14, 30,
		15, 31);
}
PORT_VECTOR(__m128i, unpacklo_epi16)(__m128i a, __m128i b)
{
	return (__m128i)__builtin_shufflevector((port_v8u)a, (port_v8u)b, 0, 8, 1, 9, 2, 10, 3, 11);
}
PORT_VECTOR(__m128i, unpackhi_epi16)(__m128i a, __m128i b)
{
	return (__m128i)__builtin_shufflevector((port_v8u)a, (port_v8u)b, 4, 12, 5, 13, 6, 14, 7, 15);
}
PORT_VECTOR(__m128i, packus_epi16)(__m128i a, __m128i b)
{
	port_v8i x = (port_v8i)a, y = (port_v8i)b;
	port_v16u r;
	int i;
	for (i = 0; i < 8; i++)
	{
		r[i] = (uint8_t)(x[i] < 0 ? 0 : x[i] > 255 ? 255 : x[i]);
		r[i + 8] = (uint8_t)(y[i] < 0 ? 0 : y[i] > 255 ? 255 : y[i]);
	}
	return (__m128i)r;
}
PORT_VECTOR(__m128i, shuffle_epi8)(__m128i a, __m128i order)
{
	port_v16u x = (port_v16u)a, k = (port_v16u)order, r;
	int i;
	for (i = 0; i < 16; i++)
		r[i] = k[i] & 0x80 ? 0 : x[k[i] & 15];
	return (__m128i)r;
}

/* ---- numbers to other kinds of numbers ---- */

static __inline__ __attribute__((__always_inline__, __unused__)) int port_float_rounded(float value)
{
	if (!(value >= -2147483648.0f && value < 2147483648.0f))
		return -2147483647 - 1;
#if defined(__arm__)
	{
		int result;
		__asm__("vcvtr.s32.f32 %0, %1" : "=t"(value) : "t"(value));
		__builtin_memcpy(&result, &value, 4);
		return result;
	}
#else
	return (int)__builtin_rintf(value);
#endif
}
static __inline__ __attribute__((__always_inline__, __unused__)) int port_float_cut(float value)
{
	return value >= -2147483648.0f && value < 2147483648.0f ? (int)value : -2147483647 - 1;
}
PORT_VECTOR(__m128, cvtepi32_ps)(__m128i a)
{
	port_v4i v = (port_v4i)a;
	return (__m128){(float)v[0], (float)v[1], (float)v[2], (float)v[3]};
}
PORT_VECTOR(__m128d, cvtepi32_pd)(__m128i a) { port_v4i v = (port_v4i)a; return (__m128d){v[0], v[1]}; }
PORT_VECTOR(__m128, cvtpd_ps)(__m128d a) { return (__m128){(float)a[0], (float)a[1], 0.0f, 0.0f}; }
PORT_VECTOR(__m128, cvtsd_ss)(__m128 a, __m128d b) { a[0] = (float)b[0]; return a; }
PORT_VECTOR(int, cvtss_si32)(__m128 a) { return port_float_rounded(a[0]); }
PORT_VECTOR(__m128i, cvtps_epi32)(__m128 a)
{
	return (__m128i)(port_v4i){port_float_rounded(a[0]), port_float_rounded(a[1]), port_float_rounded(a[2]),
		port_float_rounded(a[3])};
}
PORT_VECTOR(__m128i, cvttps_epi32)(__m128 a)
{
	return (__m128i)(port_v4i){port_float_cut(a[0]), port_float_cut(a[1]), port_float_cut(a[2]), port_float_cut(a[3])};
}

/* ---- steps that keep their order ---- */

/* What mulss and addss do in the port's own code where it writes them as
   instructions, because a compiler may turn a product or a sum round: of two
   operands that are not numbers the first one comes through, and of two numbers
   without a result (nothing times infinity) one with its sign set. ARM's own
   answers to both are others, so the rare case is worked out here. The
   four-wide ones take the parts one after another: ARM's own four-wide
   instructions know neither very small numbers nor more than one "not a
   number". */
static __inline__ __attribute__((__always_inline__, __unused__)) float port_not_a_number(float a, float b)
{
	uint32_t bits;
	float part = a != a ? a : b;
	__builtin_memcpy(&bits, &part, 4);
	bits = part != part ? bits | 0x00400000u : 0xffc00000u;
	__builtin_memcpy(&part, &bits, 4);
	return part;
}
static __inline__ __attribute__((__always_inline__, __unused__)) float port_mul_ordered(float a, float b)
{
	const float product = a * b;
	return __builtin_expect(product != product, 0) ? port_not_a_number(a, b) : product;
}
static __inline__ __attribute__((__always_inline__, __unused__)) float port_add_ordered(float a, float b)
{
	const float sum = a + b;
	return __builtin_expect(sum != sum, 0) ? port_not_a_number(a, b) : sum;
}
static __inline__ __attribute__((__always_inline__, __unused__)) __m128 port_mul4_ordered(__m128 a, __m128 b)
{
#if defined(__APPLE__) && defined(__aarch64__)
	/* 64-bit ARM's four-wide instructions give the same bits as the
	   one-wide ones wherever the result is a number, very small ones
	   too: only a result that is none is looked at part by part */
	const __m128 all = a * b;
	if (__builtin_expect(__builtin_reduce_and((port_v4i)(all == all)) != 0, 1))
		return all;
#endif
	return (__m128){port_mul_ordered(a[0], b[0]), port_mul_ordered(a[1], b[1]), port_mul_ordered(a[2], b[2]),
		port_mul_ordered(a[3], b[3])};
}
static __inline__ __attribute__((__always_inline__, __unused__)) __m128 port_add4_ordered(__m128 a, __m128 b)
{
#if defined(__APPLE__) && defined(__aarch64__)
	/* 64-bit ARM's four-wide instructions give the same bits as the
	   one-wide ones wherever the result is a number, very small ones
	   too: only a result that is none is looked at part by part */
	const __m128 all = a + b;
	if (__builtin_expect(__builtin_reduce_and((port_v4i)(all == all)) != 0, 1))
		return all;
#endif
	return (__m128){port_add_ordered(a[0], b[0]), port_add_ordered(a[1], b[1]), port_add_ordered(a[2], b[2]),
		port_add_ordered(a[3], b[3])};
}

/* ---- the processor ---- */

PORT_VECTOR(void, sfence)(void) { __atomic_thread_fence(__ATOMIC_SEQ_CST); }
PORT_VECTOR(void, pause)(void)
{
#if defined(__arm__) || defined(__aarch64__)
	__asm__ __volatile__("yield");
#endif
}

/* the control word, as a PC has it (x86_names.h) */
#if !defined(__i386__) && !defined(__x86_64__)
PORT_VECTOR(unsigned int, getcsr)(void) { return port_control_word(); }
PORT_VECTOR(void, setcsr)(unsigned int word) { port_control_word_set(word); }
#endif

/* The control word of the PC's older float unit, as fnstcw stores it. No other
   processor has that unit: the numbers it would have rounded are rounded as all
   others, so the word is the one a program starts with and the rounding in bits
   10 and 11 is the control word's above. */
#if !defined(__i386__) && !defined(__x86_64__)
static __inline__ __attribute__((__always_inline__, __unused__)) unsigned short port_x87_control_word(void)
{
	return (unsigned short)(0x037f | (PORT_VECTOR_NAME(getcsr)() & 0x6000) >> 3);
}
#endif

#endif
