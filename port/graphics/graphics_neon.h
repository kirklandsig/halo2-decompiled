/* port/graphics/graphics_neon.h: the four-lane steps of the software drawing
   on 64-bit ARM, in its own vector instructions (NEON).

   The software renderer uses x86 intrinsics. port/compat/not_x86/emmintrin.h
   supplies the common ones in C. This header supplies the SSE4.1 operations
   that graphics_halves.h needs and replaces some lane-by-lane operations
   with NEON instructions. The same code processes eight pixels in two
   groups of four on 64-bit ARM and on PCs with SSE4.1 but without AVX2.

   For the inputs the renderer uses, the results match x86 bit for bit
   except for the sign of a NaN produced by an operation. The renderer
   ignores that sign. port/speed/host/vector_steps_test.c computes the
   checksums that port/speed/tests/drawing_pixels.py compares.

   The 32-bit ARM vector unit treats very small numbers as zero, so
   graphics_stages.h enables this header only on 64-bit ARM. */

#ifndef PORT_GRAPHICS_NEON_H
#define PORT_GRAPHICS_NEON_H

#include <arm_neon.h>

/* Define the 256-bit vectors that graphics_halves.h splits into two
   128-bit halves. Each half holds four floats or two doubles. The
   integer operations determine the size of each integer lane.
   On a PC the compiler's own headers supply these types. */
typedef float __m256 __attribute__((__vector_size__(32), __aligned__(32), __may_alias__));
typedef double __m256d __attribute__((__vector_size__(32), __aligned__(32), __may_alias__));
typedef long long __m256i __attribute__((__vector_size__(32), __aligned__(32), __may_alias__));

#define PORT_NEON static inline __attribute__((always_inline))

/* ---- to whole numbers and back ----

   Corrects ARM's float-to-integer conversions to give the x86 result for
   out-of-range values and NaNs. ARM already gives the minimum signed integer
   below the range. NaNs and values above the range both fail the comparison. */
PORT_NEON __m128i port_neon_in_range(int32x4_t whole, float32x4_t v)
{
	uint32x4_t const fits = vcltq_f32(v, vdupq_n_f32(2147483648.0f));
	return (__m128i)vbslq_s32(fits, whole, vdupq_n_s32(-2147483647 - 1));
}
PORT_NEON __m128i port_neon_cvttps_epi32(__m128 v)
{
	return port_neon_in_range(vcvtq_s32_f32((float32x4_t)v), (float32x4_t)v);
}
/* Converts floats to signed integers using the current rounding mode. cvttps truncates instead. */
PORT_NEON __m128i port_neon_cvtps_epi32(__m128 v)
{
	return port_neon_in_range(vcvtq_s32_f32(vrndiq_f32((float32x4_t)v)), (float32x4_t)v);
}
PORT_NEON __m128 port_neon_cvtepi32_ps(__m128i v) { return (__m128)vcvtq_f32_s32((int32x4_t)v); }
PORT_NEON __m128 port_neon_floor_ps(__m128 v) { return (__m128)vrndmq_f32((float32x4_t)v); }
PORT_NEON __m128 port_neon_sqrt_ps(__m128 v) { return (__m128)vsqrtq_f32((float32x4_t)v); }

/* ---- whole numbers ---- */

PORT_NEON __m128i port_neon_min_epi32(__m128i a, __m128i b) { return (__m128i)vminq_s32((int32x4_t)a, (int32x4_t)b); }
PORT_NEON __m128i port_neon_max_epi32(__m128i a, __m128i b) { return (__m128i)vmaxq_s32((int32x4_t)a, (int32x4_t)b); }
PORT_NEON __m128i port_neon_set1_epi8(int x) { return (__m128i)vdupq_n_u8((unsigned char)x); }
PORT_NEON __m128i port_neon_add_epi8(__m128i a, __m128i b) { return (__m128i)vaddq_u8((uint8x16_t)a, (uint8x16_t)b); }
PORT_NEON __m128i port_neon_sub_epi8(__m128i a, __m128i b) { return (__m128i)vsubq_u8((uint8x16_t)a, (uint8x16_t)b); }
/* the products of two neighbours, added */
PORT_NEON __m128i port_neon_madd_epi16(__m128i a, __m128i b)
{
	return (__m128i)vpaddq_s32(vmull_s16(vget_low_s16((int16x8_t)a), vget_low_s16((int16x8_t)b)),
		vmull_high_s16((int16x8_t)a, (int16x8_t)b));
}
/* the upper halves of the products */
PORT_NEON __m128i port_neon_mulhi_epu16(__m128i a, __m128i b)
{
	return (__m128i)vuzp2q_u16((uint16x8_t)vmull_u16(vget_low_u16((uint16x8_t)a), vget_low_u16((uint16x8_t)b)),
		(uint16x8_t)vmull_high_u16((uint16x8_t)a, (uint16x8_t)b));
}
/* Shifts every 32-bit lane left by the amount in COUNT's first lane, here 0 to 31. */
PORT_NEON __m128i port_neon_sll_epi32(__m128i v, __m128i count)
{
	return (__m128i)vshlq_u32((uint32x4_t)v, vdupq_laneq_s32((int32x4_t)count, 0));
}
PORT_NEON __m128i port_neon_packus_epi16(__m128i a, __m128i b)
{
	return (__m128i)vqmovun_high_s16(vqmovun_s16((int16x8_t)a), (int16x8_t)b);
}
PORT_NEON __m128i port_neon_cvtepu8_epi32(__m128i v)
{
	return (__m128i)vmovl_u16(vget_low_u16(vmovl_u8(vget_low_u8((uint8x16_t)v))));
}

/* ---- choosing ---- */

/* Each byte of ORDER selects a byte of V with its low four bits.
   Keep bit 7 too, so a set bit gives an index above 15 and NEON returns 0. */
PORT_NEON __m128i port_neon_shuffle_epi8(__m128i v, __m128i order)
{
	return (__m128i)vqtbl1q_u8((uint8x16_t)v, vandq_u8((uint8x16_t)order, vdupq_n_u8(0x8f)));
}
/* B in the lanes whose top bit is set in TAKE, else A */
PORT_NEON __m128 port_neon_blendv_ps(__m128 a, __m128 b, __m128 take)
{
	return (__m128)vbslq_f32(vcltzq_s32((int32x4_t)take), (float32x4_t)b, (float32x4_t)a);
}
/* the lanes' top bits, a bit a lane */
PORT_NEON int port_neon_movemask_ps(__m128 v)
{
	int32x4_t const place = { 0, 1, 2, 3 };
	return (int)vaddvq_u32(vshlq_u32(vshrq_n_u32((uint32x4_t)v, 31), place));
}
PORT_NEON int port_neon_movemask_epi8(__m128i v)
{
	int8x16_t const place = { 0, 1, 2, 3, 4, 5, 6, 7, 0, 1, 2, 3, 4, 5, 6, 7 };
	uint8x16_t const bits = vshlq_u8(vshrq_n_u8((uint8x16_t)v, 7), place);
	return vaddv_u8(vget_low_u8(bits)) | vaddv_u8(vget_high_u8(bits)) << 8;
}
/* whether no bit is set in both */
PORT_NEON int port_neon_testz_si128(__m128i a, __m128i b)
{
	return vmaxvq_u32(vandq_u32((uint32x4_t)a, (uint32x4_t)b)) == 0;
}

#undef PORT_NEON

/* the names the drawing calls them by */
#define _mm_cvttps_epi32 port_neon_cvttps_epi32
#define _mm_cvtps_epi32 port_neon_cvtps_epi32
#define _mm_cvtepi32_ps port_neon_cvtepi32_ps
#define _mm_floor_ps port_neon_floor_ps
#define _mm_sqrt_ps port_neon_sqrt_ps
#define _mm_min_epi32 port_neon_min_epi32
#define _mm_max_epi32 port_neon_max_epi32
#define _mm_set1_epi8 port_neon_set1_epi8
#define _mm_add_epi8 port_neon_add_epi8
#define _mm_sub_epi8 port_neon_sub_epi8
#define _mm_madd_epi16 port_neon_madd_epi16
#define _mm_mulhi_epu16 port_neon_mulhi_epu16
#define _mm_sll_epi32 port_neon_sll_epi32
#define _mm_packus_epi16 port_neon_packus_epi16
#define _mm_cvtepu8_epi32 port_neon_cvtepu8_epi32
#define _mm_shuffle_epi8 port_neon_shuffle_epi8
#define _mm_blendv_ps port_neon_blendv_ps
#define _mm_movemask_ps port_neon_movemask_ps
#define _mm_movemask_epi8 port_neon_movemask_epi8
#define _mm_testz_si128 port_neon_testz_si128
#define _mm_load_ps(from) ((__m128)vld1q_f32(from))

#endif
