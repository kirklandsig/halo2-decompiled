/* SSE intrinsics for game files. The union lets the game access
   m128_f32 directly while the compiler uses native vector operations.
   The portable versions preserve the lane and operand order of x86. */

#ifndef PORT_XMMINTRIN_H
#define PORT_XMMINTRIN_H

/* each arithmetic instruction below is rounded by itself on the console: not
   the arithmetic of the game's own lines (msvc.h, compat/float_unit.py) */
#ifdef PORT_CONSOLE_FLOATS
#pragma clang fp contract(off)
#endif

#include "reciprocal.h"

/* The compilers' own 16-byte vectors of four floats and four ints, which the
   intrinsics below compute on. */
typedef float port_v4sf __attribute__((vector_size(16)));
typedef int port_v4si __attribute__((vector_size(16)));

/* The array comes first for brace initializers. Let the vector supply
   alignment so -fmax-type-align still applies through pointers. Only
   32-bit ARM needs an explicit 16 to preserve the layout of game structures. */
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

/* On a tie or unordered comparison min and max take the second
   operand, even for signed zero and NaN. PORT_WRITTEN_OUT lets the
   test compare the portable implementation with x86 instructions. */
#if (defined(__i386__) || defined(__x86_64__)) && !defined(PORT_WRITTEN_OUT)
#define PORT_X86_VECTORS 1
#define PORT_MINPS(a, b) __builtin_ia32_minps((a), (b))
#define PORT_MAXPS(a, b) __builtin_ia32_maxps((a), (b))
#define PORT_CMPLTPS(a, b) __builtin_ia32_cmpltps((a), (b))
#define PORT_CMPLEPS(a, b) __builtin_ia32_cmpleps((a), (b))
#define PORT_MOVMSKPS(a) __builtin_ia32_movmskps(a)
#define PORT_SHUFPS(a, b, i) __builtin_ia32_shufps((a), (b), (i))
/* Take the square root of element 0 and leave elements 1 to 3 unchanged.
   Use the instruction directly because newer versions of clang have no built-in call for it. */
static inline port_v4sf port_sqrtss(port_v4sf a) { __asm__("sqrtss %0, %0" : "+x"(a)); return a; }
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
static inline __m128 _mm_sqrt_ss(__m128 a) { return port_m128(port_sqrtss(a.v)); }
/* _mm_rsqrt_ss approximates 1 / sqrt(x) for element 0 and leaves elements 1 to 3 unchanged.
   It uses the table in reciprocal.h on other processors, and on x86 when
   HALO2_PORT_RECIPROCAL=table sets port_reciprocal_by_table.
   Standalone ELF tests can omit the runtime and this selector, so the symbol is weak there. */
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
   needs i as a constant. _MM_SHUFFLE writes i as the four picks, the one of
   element 3 first. */
#define _MM_SHUFFLE(d, c, b, a) (((d) << 6) | ((c) << 4) | ((b) << 2) | (a))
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
static inline void _mm_store_ps(float *p, __m128 a) { *(port_v4sf *)p = a.v; }
static inline void _mm_store_ss(float *p, __m128 a) { *p = a.m128_f32[0]; }

/* Ask the processor to fetch data before the game reads it.
   T0 suggests keeping it in every cache level. NTA suggests little or no reuse.
   The locality argument to __builtin_prefetch is 3 for prefetcht0 and 0 for prefetchnta. */
#define _MM_HINT_T0 3
#define _MM_HINT_NTA 0
#define _mm_prefetch(p, h) __builtin_prefetch((p), 0, (h))

/* Clang provides the x86 register calls. Elsewhere the game only
   needs to read back the mask it sets. */
#if !defined(__i386__) && !defined(__x86_64__)
enum { port_sse_mask_all_exceptions = 0x1f80 };
static unsigned int port_csr = port_sse_mask_all_exceptions;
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

#ifdef PORT_CONSOLE_FLOATS
#pragma clang fp contract(fast)
#endif

#endif /* PORT_XMMINTRIN_H */
