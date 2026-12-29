/* port/graphics/graphics_lanes.h: defines the vector types and operations for
   a group of four or eight pixels, one pixel to a lane, in the form that is
   being built.

   The work on a group is written once, in graphics_raster_lanes.h and
   graphics_pixel_lanes.h. graphics_raster.c includes the first of them once
   for each form, and graphics_wide.c the second. Both headers include
   this file, which therefore has no guard. graphics_plan_levels.c
   includes it too, for the four-lane form alone. If that file comes
   first in the same translation unit, graphics_pixel_lanes.h skips
   the four-lane include. These settings choose the form:

     PORT_WIDE_LANES 4                       four pixels, any processor
     PORT_WIDE_LANES 8                       eight, AVX2, FMA and POPCNT with
                                             system support for AVX registers
     PORT_WIDE_LANES 8 and PORT_WIDE_HALVES  eight in two registers of four
                                             (graphics_halves.h)

   PORT_W(name) names a function or type specific to this form.
   PORT_M(name) selects an _mm_ or _mm256_ operation, or its
   port_halves_ implementation when PORT_WIDE_HALVES is set.

   port_w_select(take, a, b) selects a where the mask lane is all
   ones and b where it is zero. Callers must use these two masks.
   The four-lane form uses every bit of the mask. The eight-lane
   forms use only the sign bit. */

#undef PORT_W
#undef PORT_M
#undef PORT_W_FLOATS
#undef PORT_W_WHOLES
#undef PORT_W_ALL
#undef port_w_load
#undef port_w_store
#undef port_w_select

#if PORT_WIDE_LANES == 8
#ifdef PORT_WIDE_HALVES
#define PORT_W(name) port_wideh_##name
#define PORT_M(name) port_halves_##name
#else
#define PORT_W(name) port_wide8_##name
#define PORT_M(name) _mm256_##name
#endif
#define PORT_W_FLOATS __m256
#define PORT_W_WHOLES __m256i
#define PORT_W_ALL 255   /* a bit for each lane */
#define port_w_load(p) ((wide_ivec)PORT_M(loadu_si256)((__m256i const *)(void const *)(p)))
#define port_w_store(p, v) PORT_M(storeu_si256)((__m256i *)(void *)(p), (__m256i)(v))
#define port_w_select(take, a, b) ((wide_vec)PORT_M(blendv_ps)((__m256)(b), (__m256)(a), (__m256)(take)))
#else
#define PORT_W(name) port_wide4_##name
#define PORT_M(name) _mm_##name
#define PORT_W_FLOATS __m128
#define PORT_W_WHOLES __m128i
#define PORT_W_ALL 15
#define port_w_load(p) ((wide_ivec)_mm_loadu_si128((__m128i const *)(void const *)(p)))
#define port_w_store(p, v) _mm_storeu_si128((__m128i *)(void *)(p), (__m128i)(v))
#define port_w_select(take, a, b) ((wide_vec)(((take) & (wide_ivec)(a)) | (~(take) & (wide_ivec)(b))))
#endif

typedef float PORT_W(vec) __attribute__((vector_size(4 * PORT_WIDE_LANES)));
typedef int PORT_W(ivec) __attribute__((vector_size(4 * PORT_WIDE_LANES)));
typedef unsigned PORT_W(uvec) __attribute__((vector_size(4 * PORT_WIDE_LANES)));

/* what follows reads the same in every form */
#ifndef PORT_W_INLINE
#define PORT_W_INLINE static inline __attribute__((always_inline))
#define wide_vec PORT_W(vec)
#define wide_ivec PORT_W(ivec)
/* one number in every lane */
#define port_w_splat(x) ((wide_vec)PORT_M(set1_ps)(x))
#define port_w_splati(x) ((wide_ivec)PORT_M(set1_epi32)((int)(x)))
/* port_w_whole truncates toward zero. port_w_nearest uses the current
   rounding mode, normally to the nearest integer. */
#define port_w_whole(v) ((wide_ivec)PORT_M(cvttps_epi32)((PORT_W_FLOATS)(v)))
#define port_w_nearest(v) ((wide_ivec)PORT_M(cvtps_epi32)((PORT_W_FLOATS)(v)))
#define port_w_float(v) ((wide_vec)PORT_M(cvtepi32_ps)((PORT_W_WHOLES)(v)))
/* the lanes' top bits, a bit a lane */
#define port_w_bits(v) PORT_M(movemask_ps)((PORT_W_FLOATS)(v))
/* the least and the most of two: b where one of them is NaN */
#define port_w_least(a, b) ((wide_vec)PORT_M(min_ps)((PORT_W_FLOATS)(a), (PORT_W_FLOATS)(b)))
#define port_w_most(a, b) ((wide_vec)PORT_M(max_ps)((PORT_W_FLOATS)(a), (PORT_W_FLOATS)(b)))
/* the bits moved down or up, zeros after them */
#define port_w_down(v, n) ((wide_ivec)PORT_M(srli_epi32)((PORT_W_WHOLES)(v), (n)))
#define port_w_up(v, n) ((wide_ivec)PORT_M(slli_epi32)((PORT_W_WHOLES)(v), (n)))
#define port_w_root(v) ((wide_vec)PORT_M(sqrt_ps)((PORT_W_FLOATS)(v)))
#endif
