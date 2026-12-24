/* port/compat/xmmintrin.h: the SSE vector type and the SSE intrinsics the
   game uses, for GCC and clang. It stands in front of the compiler's own
   xmmintrin.h (port/compat is earlier on the include path) because the game
   reads a vector's elements through a member, v.m128_f32[i], which the
   compilers' own vector type does not have. It declares only the names the
   game uses: the type, its m128_f32 member, 32 intrinsics, two prefetch hints
   and the 4x4 transpose. One of them, the approximate reciprocal root, can
   come from a table (reciprocal.h) in place of the processor's instruction. */

#ifndef PORT_XMMINTRIN_H
#define PORT_XMMINTRIN_H

/* each call below is one instruction on the console, rounded by itself: not
   the arithmetic of the game's own lines (msvc.h, compat/float_unit.py) */
#if defined(__clang__) && defined(__i386__)
#pragma clang fp contract(off)
#endif

#include "reciprocal.h"

/* The compilers' own 16-byte vectors of four floats and four ints, which the
   intrinsics below compute on. */
typedef float port_v4sf __attribute__((vector_size(16)));
typedef int port_v4si __attribute__((vector_size(16)));

/* The vector type: 16 bytes, 16-byte aligned, its four floats readable and
   writable as m128_f32[0..3]. The float array comes first, so a brace list
   of four floats sets the four elements. The alignment comes from the vector
   in it and is not written out: the port's -fmax-type-align (port/probe.py)
   has clang read a vector through a pointer wherever it lies, and leaves out
   the types that state an alignment of their own. ARM's own rules give such a
   vector 8 bytes, with which some 60 files' structures come out too small, so
   there it has to be stated: that build must not use instructions that need
   an aligned address (probe.py's ARM_ELF_FLAGS). */
#if defined(__arm__)
#define PORT_M128_ALIGNED __attribute__((aligned(16)))
#else
#define PORT_M128_ALIGNED
#endif
union PORT_M128_ALIGNED __m128
{
	float m128_f32[4];
	port_v4sf v;
};
typedef union __m128 __m128;

/* Wrap and unwrap the compiler's vector. port_v takes an __m128 by value, so
   a game type that converts to __m128 (an operator __m128) is accepted
   wherever an __m128 is, as it is by Microsoft's intrinsics. */
static inline __m128 port_m128(port_v4sf v) { __m128 r; r.v = v; return r; }
static inline port_v4sf port_v(__m128 a) { return a.v; }
static inline port_v4si port_vi(__m128 a) { return (port_v4si)a.v; }
static inline __m128 port_m128i(port_v4si v) { return port_m128((port_v4sf)v); }

/* What the intrinsics below ask of the processor beyond plain arithmetic. On
   x86 these are the instructions themselves. On another processor they are
   written out, with the instructions' answers for every operand: where a
   comparison is not true, minps and maxps give the second operand, so a value
   that is not a number, or a zero of the other sign, comes from there; the
   and the root of a negative number is x86's own "not a number", whose sign is
   set. x86_in_c_test.cpp asks for the written out forms on x86
   (PORT_WRITTEN_OUT) and compares the two. */
#if (defined(__i386__) || defined(__x86_64__)) && !defined(PORT_WRITTEN_OUT)
#define PORT_X86_VECTORS 1
#define PORT_MINPS(a, b) __builtin_ia32_minps((a), (b))
#define PORT_MAXPS(a, b) __builtin_ia32_maxps((a), (b))
#define PORT_CMPLTPS(a, b) __builtin_ia32_cmpltps((a), (b))
#define PORT_CMPLEPS(a, b) __builtin_ia32_cmpleps((a), (b))
#define PORT_SQRTSS(a) __builtin_ia32_sqrtss(a)
#define PORT_MOVMSKPS(a) __builtin_ia32_movmskps(a)
#define PORT_SHUFPS(a, b, i) __builtin_ia32_shufps((a), (b), (i))
#else
#include "x86_in_c.h"
static inline port_v4sf port_pick(port_v4si mask, port_v4sf a, port_v4sf b)
{
	return (port_v4sf)((mask & (port_v4si)a) | (~mask & (port_v4si)b));
}
static inline port_v4sf port_minps(port_v4sf a, port_v4sf b) { return port_pick(a < b, a, b); }
static inline port_v4sf port_maxps(port_v4sf a, port_v4sf b) { return port_pick(a > b, a, b); }
static inline port_v4sf port_sqrtss(port_v4sf a) { a[0] = x86_sqrtss(a[0]); return a; }
static inline int port_movmskps(port_v4sf a)
{
	port_v4si bits = (port_v4si)a;
	return (bits[0] < 0) | (bits[1] < 0) << 1 | (bits[2] < 0) << 2 | (bits[3] < 0) << 3;
}
#define PORT_MINPS(a, b) port_minps((a), (b))
#define PORT_MAXPS(a, b) port_maxps((a), (b))
#define PORT_CMPLTPS(a, b) ((port_v4sf)((a) < (b)))
#define PORT_CMPLEPS(a, b) ((port_v4sf)((a) <= (b)))
#define PORT_SQRTSS(a) port_sqrtss(a)
#define PORT_MOVMSKPS(a) port_movmskps(a)
#define PORT_SHUFPS(a, b, i) \
	__builtin_shufflevector((a), (b), (i) & 3, (i) >> 2 & 3, 4 + ((i) >> 4 & 3), 4 + ((i) >> 6 & 3))
#endif

/* Four-wide arithmetic. */
static inline __m128 _mm_add_ps(__m128 a, __m128 b) { return port_m128(a.v + b.v); }
static inline __m128 _mm_sub_ps(__m128 a, __m128 b) { return port_m128(a.v - b.v); }
static inline __m128 _mm_mul_ps(__m128 a, __m128 b) { return port_m128(a.v * b.v); }
static inline __m128 _mm_min_ps(__m128 a, __m128 b) { return port_m128(PORT_MINPS(a.v, b.v)); }
static inline __m128 _mm_max_ps(__m128 a, __m128 b) { return port_m128(PORT_MAXPS(a.v, b.v)); }

/* Arithmetic on element 0; elements 1 to 3 come from the first operand. */
static inline __m128 _mm_add_ss(__m128 a, __m128 b) { a.m128_f32[0] += b.m128_f32[0]; return a; }
static inline __m128 _mm_sub_ss(__m128 a, __m128 b) { a.m128_f32[0] -= b.m128_f32[0]; return a; }
static inline __m128 _mm_mul_ss(__m128 a, __m128 b) { a.m128_f32[0] *= b.m128_f32[0]; return a; }
static inline __m128 _mm_div_ss(__m128 a, __m128 b) { a.m128_f32[0] /= b.m128_f32[0]; return a; }
static inline __m128 _mm_sqrt_ss(__m128 a) { return port_m128(PORT_SQRTSS(a.v)); }
/* the hardware's approximate reciprocal square root, as the game's code
   expects (not an exact 1 / sqrt). Processors of different makers give
   different words for it. With HALO2_PORT_RECIPROCAL=table the word comes
   from compat/reciprocal.h's table, the same on every processor; the flag is
   compat/msvc_runtime.c's, and a program without that file (a test of one
   game file) runs the instruction. A processor that is not an x86 has no such
   instruction, and its own estimate is another: there it is always the
   table. */
#ifdef PORT_X86_VECTORS
#ifdef __cplusplus
extern "C" {
#endif
#ifdef __ELF__
extern int port_reciprocal_by_table __attribute__((weak));
#define PORT_RECIPROCAL_TABLE (&port_reciprocal_by_table != 0 && port_reciprocal_by_table)
#else
extern int port_reciprocal_by_table;
#define PORT_RECIPROCAL_TABLE port_reciprocal_by_table
#endif
#ifdef __cplusplus
}
#endif
#endif
static inline __m128 _mm_rsqrt_ss(__m128 a)
{
#ifdef PORT_X86_VECTORS
	if (__builtin_expect(!PORT_RECIPROCAL_TABLE, 1))
		return port_m128(__builtin_ia32_rsqrtss(a.v));
#endif
	a.m128_f32[0] = port_reciprocal_root(a.m128_f32[0]);
	return a;
}

/* Comparisons: all ones in an element where the comparison holds. */
static inline __m128 _mm_cmplt_ps(__m128 a, __m128 b) { return port_m128(PORT_CMPLTPS(a.v, b.v)); }
static inline __m128 _mm_cmple_ps(__m128 a, __m128 b) { return port_m128(PORT_CMPLEPS(a.v, b.v)); }
static inline __m128 _mm_cmpgt_ps(__m128 a, __m128 b) { return port_m128(PORT_CMPLTPS(b.v, a.v)); }
/* the sign bits of the four elements, element 0 in bit 0 */
static inline int _mm_movemask_ps(__m128 a) { return PORT_MOVMSKPS(a.v); }

/* Bitwise operations on the elements' bits. */
static inline __m128 _mm_and_ps(__m128 a, __m128 b) { return port_m128i(port_vi(a) & port_vi(b)); }
static inline __m128 _mm_or_ps(__m128 a, __m128 b) { return port_m128i(port_vi(a) | port_vi(b)); }
static inline __m128 _mm_xor_ps(__m128 a, __m128 b) { return port_m128i(port_vi(a) ^ port_vi(b)); }
static inline __m128 _mm_andnot_ps(__m128 a, __m128 b) { return port_m128i(~port_vi(a) & port_vi(b)); }

/* Element shuffle: result elements 0 and 1 from a, 2 and 3 from b, each
   picked by two bits of the constant i. A macro, because the instruction
   needs i as a constant. */
#define _mm_shuffle_ps(a, b, i) port_m128(PORT_SHUFPS(port_v(a), port_v(b), (i)))

/* Setting elements. _mm_set_ps lists them from element 3 down to 0. */
static inline __m128 _mm_setzero_ps(void) { __m128 r = {{0.0f, 0.0f, 0.0f, 0.0f}}; return r; }
static inline __m128 _mm_set_ss(float x) { __m128 r = {{x, 0.0f, 0.0f, 0.0f}}; return r; }
static inline __m128 _mm_set1_ps(float x) { __m128 r = {{x, x, x, x}}; return r; }
static inline __m128 _mm_set_ps1(float x) { return _mm_set1_ps(x); }
static inline __m128 _mm_set_ps(float e3, float e2, float e1, float e0) { __m128 r = {{e0, e1, e2, e3}}; return r; }

/* Loads and stores. _mm_load_ps and _mm_store_ps need 16-byte aligned
   addresses, as the instructions do. */
static inline __m128 _mm_load_ps(float const *p) { return port_m128(*(port_v4sf const *)p); }
static inline __m128 _mm_load1_ps(float const *p) { return _mm_set1_ps(*p); }
static inline void _mm_store_ps(float *p, __m128 a) { *(port_v4sf *)p = a.v; }
static inline void _mm_store_ss(float *p, __m128 a) { *p = a.m128_f32[0]; }

/* Prefetch into every cache level (T0) or without polluting the caches
   (NTA). The values are what the compilers' __builtin_prefetch takes as its
   locality: 3 for prefetcht0, 0 for prefetchnta. */
#define _MM_HINT_T0 3
#define _MM_HINT_NTA 0
#define _mm_prefetch(p, h) __builtin_prefetch((p), 0, (h))

/* The SSE control and status register (rounding, exception masks). clang
   with -fms-extensions already knows these two as built-in functions on x86.
   Another processor has no such register: the game only masks the
   exceptions, which are masked there from the start, and clears the flags
   that say one happened, which it never reads. So the value written is kept
   and read back, one for each file. */
#if !defined(__i386__) && !defined(__x86_64__)
static unsigned int port_csr = 0x1f80;
static inline unsigned int _mm_getcsr(void) { return port_csr; }
static inline void _mm_setcsr(unsigned int x) { port_csr = x; }
#elif !defined(__clang__)
static inline unsigned int _mm_getcsr(void) { return __builtin_ia32_stmxcsr(); }
static inline void _mm_setcsr(unsigned int x) { __builtin_ia32_ldmxcsr(x); }
#endif

/* Transpose the 4x4 matrix held in four vectors, in place. */
#define _MM_TRANSPOSE4_PS(r0, r1, r2, r3) do { \
	__m128 port_t[4] = {(r0), (r1), (r2), (r3)}; \
	for (int port_i = 0; port_i < 4; port_i++) { \
		(r0).m128_f32[port_i] = port_t[port_i].m128_f32[0]; \
		(r1).m128_f32[port_i] = port_t[port_i].m128_f32[1]; \
		(r2).m128_f32[port_i] = port_t[port_i].m128_f32[2]; \
		(r3).m128_f32[port_i] = port_t[port_i].m128_f32[3]; \
	} } while (0)

#if defined(__clang__) && defined(__i386__)
#pragma clang fp contract(fast)
#endif

#endif /* PORT_XMMINTRIN_H */
