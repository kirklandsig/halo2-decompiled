/* port/graphics/graphics_pixel.c: the pixel stage of the software
   rasteriser (no game name of its own): the textures set on the four
   stages read at a pixel's texture coordinates, the game's pixel program
   (the register combiners its D3DDevice_SetPixelShaderProgram words
   describe), the alpha test, the depth test's state and compare (the
   rasteriser weighs the depth, graphics_raster.c) and the blend with the
   target's pixel. The
   headless device draws every pixel through here when the draw needs it;
   the drawing backend hands such draws to this path as well, until it has
   its own (graphics_target.c).

   What the game's code shows:
   - The loading text (text_draw_characters through interface_quad_set_material) sets its font
     on stage 0: the 256 x 256 bitmap font_render_cache_initialize makes (bitmap format 9,
     flags 0x810: linear), which g_texture_hardware_format_table makes device format 0x1d, 16 bits
     a pixel (g_bitmap_bits_per_pixel_table). font_render_cache_add_character writes each glyph into it through
     the lock, row after row at the pitch the lock gives, with a border of
     0x0fff words around it: a transparent white, so the top four bits are
     the alpha and the other three groups of four the colour.
   - A linear texture's coordinates are in texels and a swizzled one's in
     fractions of its size: interface_quad_set_material scales the vertex program's
     texture coordinates by 1 when the bitmap's flags have 0x10 (linear)
     and by one over the width and height when not (text_draw_characters's
     material +0x40 and +0x44; the program's register 85).
   - A swizzled texture's texels are in the order bitmap_get_swizzled_offsets gives: the
     column's bits on the even bits of the offset, the row's on the odd
     ones, as far as the shorter side's bits go, then the longer side's
     remaining bits above them.
   - The stage states the game sets (interface_quad_set_material): the address modes
     1 (wrap) or 3 (clamp), the filters 1 (point) or 2 (linear).
   - The pixel program: interface_quad_set_material's words for the text (two stages:
     the texture times a constant, then times the vertex colour; the final
     combiner takes the result), with its constants packed by
     pack_color4f (alpha in the top byte, then red, green, blue).
     PSTextureModes holds 5 bits a stage (interface_quad_set_material builds it), 1 for
     a stage that reads a 2D texture.
   - Blending: render_state_set_blend_mode's tables give the source factor (g_render_blend_source_factor_table),
     the destination factor (g_render_blend_destination_factor_table) and the operation (g_render_blend_operation_table) of
     each blend mode; mode 0, the text's, is the source alpha, one minus
     the source alpha, added. The values are the public OpenGL
     specification's numbers for those factors and operations, which the
     graphics unit takes as they are.

   - The texture modes: light_transfer_set_section_offsets's own program (PSTextureModes
     0x2621, PSDotMapping 0x11) reads a flat texture on stage 0, takes a
     dot product on stage 1 (mode 17) and reads stage 2 at two dot
     products (mode 9), both mapping the texel as signed values (mapping
     1: the flat normal the game clears a normal map's target to,
     0x8080ff, is then 0, 0, 1). So the modes are 5 bits a stage and the
     mappings 4 bits a stage from stage 1. The game's map programs use
     the cube map mode (3) and the reflection modes (11 and 12) with it.
   - A cube map's header has bit 2 of the format word set
     (texture_cache_bitmap_build_texture: 0xd for bitmap type 2); the
     game makes its own cube maps with texture_build_cubemap and locks a face
     and a level (function_1d7d0). In the whole game a few draws have a
     cube map on a stage whose mode reads a flat texture, with a program
     that takes the stage's texel: read as the first face (a choice,
     port_sampler_setup).
   - The stencil test: render_state_set_stencil_mode's modes (always or equal or not
     equal to a reference through a mask, keep or replace, a write mask)
     and render_queue.cpp's (always, replace).
   - The mip levels: texture_cache_bitmap_build_texture gives a map's
     texture one level more than bitmap_get_mipmap_count's number, over
     the map's pixel data, where the levels follow one another with
     nothing between (bitmap_locate_pixel finds a level's pixel by adding up
     the levels before it, each half the size of the one before and never
     below one texel, or one block of four for a compressed bitmap).
     texture_stage_set_sampler_flags sets the mip filter with the other two (1 point or 2
     linear), render_filter_depth_of_field and light_transfer_set_section_offsets's draws set it to 0 (no
     levels), and the level bias and the largest level are 0 wherever the
     code gives a value (shader_state_apply_samplers passes a material's own).

   The meaning of the format codes (which channels a texel holds), the
   pixel program's words (inputs, mappings, outputs, the final combiner,
   the texture modes and dot mappings), the register combiners'
   arithmetic, a cube map's faces and the reflection modes' arithmetic
   follow the public, open-source descriptions of the graphics unit and
   the public register combiner, texture shader and cube map
   specifications, said here in the port's own words; every value above
   agrees with them. */

#define _GNU_SOURCE
/* this file includes itself three times at its end, with PORT_WIDE_LANES
   the width of the part after the #else there (a span's steps on that many
   pixels side by side: 4, 8, and 8 by halves); this is the file itself.
   With PORT_WIDE_STEPS it is the steps of the last of these alone, which
   graphics_raster.c takes too */
#ifdef PORT_WIDE_STEPS
#undef PORT_WIDE_STEPS

/* ---- eight lanes by halves ----

   The eight-lane part of the two stages is written in the steps of a
   processor with AVX2. Built a third time it takes these in their place:
   each does the same to two registers of four, for a processor that has
   SSE4.1 and no AVX2 (most made before 2013, and many cheap ones since).
   Every one gives the bits the wide step gives for what the two stages ask
   of it; the lanes and all that is decided once for eight of them stay as
   they are, and that is most of the gain. PORT_M(name) below is one form's
   or the other's.

   port_halves_fmadd_ps rounds twice where the wide step rounds once: it is
   asked for products that a float holds whole alone (a power of two times a
   whole number, or a byte times two bits), so there is one rounding here
   too. */
#ifndef PORT_WIDE_STEPS_HERE
#define PORT_WIDE_STEPS_HERE
#pragma clang attribute push(__attribute__((target("sse4.1"))), apply_to = function)
#define PORT_HALVES static inline __attribute__((always_inline))
PORT_HALVES __m128 port_halves_low(__m256 v) { return __builtin_shufflevector(v, v, 0, 1, 2, 3); }
PORT_HALVES __m128 port_halves_high(__m256 v) { return __builtin_shufflevector(v, v, 4, 5, 6, 7); }
PORT_HALVES __m256 port_halves_both(__m128 a, __m128 b) { return __builtin_shufflevector(a, b, 0, 1, 2, 3, 4, 5, 6, 7); }
PORT_HALVES __m128i port_halves_lowi(__m256i v) { return __builtin_shufflevector(v, v, 0, 1); }
PORT_HALVES __m128i port_halves_highi(__m256i v) { return __builtin_shufflevector(v, v, 2, 3); }
PORT_HALVES __m256i port_halves_bothi(__m128i a, __m128i b) { return __builtin_shufflevector(a, b, 0, 1, 2, 3); }
/* a step of one or two registers, done to each half */
#define PORT_HALVES_ONE(name, type, from, both, low, high) \
	PORT_HALVES type port_halves_##name(from v) { return both(_mm_##name(low(v)), _mm_##name(high(v))); }
#define PORT_HALVES_TWO(name, step, type, both, low, high) \
	PORT_HALVES type port_halves_##name(type a, type b) { return both(step(low(a), low(b)), step(high(a), high(b))); }
#define PORT_HALVES_WHOLE(name, step) PORT_HALVES_TWO(name, step, __m256i, port_halves_bothi, port_halves_lowi, port_halves_highi)
#define PORT_HALVES_FLOAT(name, step) PORT_HALVES_TWO(name, step, __m256, port_halves_both, port_halves_low, port_halves_high)
PORT_HALVES_WHOLE(and_si256, _mm_and_si128)
PORT_HALVES_WHOLE(andnot_si256, _mm_andnot_si128)
PORT_HALVES_WHOLE(or_si256, _mm_or_si128)
PORT_HALVES_WHOLE(xor_si256, _mm_xor_si128)
PORT_HALVES_WHOLE(add_epi32, _mm_add_epi32)
PORT_HALVES_WHOLE(sub_epi32, _mm_sub_epi32)
PORT_HALVES_WHOLE(min_epi32, _mm_min_epi32)
PORT_HALVES_WHOLE(max_epi32, _mm_max_epi32)
PORT_HALVES_WHOLE(madd_epi16, _mm_madd_epi16)
PORT_HALVES_WHOLE(mullo_epi16, _mm_mullo_epi16)
PORT_HALVES_WHOLE(cmpeq_epi32, _mm_cmpeq_epi32)
PORT_HALVES_WHOLE(shuffle_epi8, _mm_shuffle_epi8)
PORT_HALVES_WHOLE(unpacklo_epi32, _mm_unpacklo_epi32)
PORT_HALVES_WHOLE(unpackhi_epi32, _mm_unpackhi_epi32)
PORT_HALVES_WHOLE(unpacklo_epi64, _mm_unpacklo_epi64)
PORT_HALVES_WHOLE(unpackhi_epi64, _mm_unpackhi_epi64)
PORT_HALVES_FLOAT(and_ps, _mm_and_ps)
PORT_HALVES_FLOAT(min_ps, _mm_min_ps)
PORT_HALVES_FLOAT(max_ps, _mm_max_ps)
PORT_HALVES_FLOAT(unpacklo_ps, _mm_unpacklo_ps)
PORT_HALVES_FLOAT(unpackhi_ps, _mm_unpackhi_ps)
PORT_HALVES_ONE(cvtepi32_ps, __m256, __m256i, port_halves_both, port_halves_lowi, port_halves_highi)
PORT_HALVES_ONE(cvtps_epi32, __m256i, __m256, port_halves_bothi, port_halves_low, port_halves_high)
PORT_HALVES_ONE(cvttps_epi32, __m256i, __m256, port_halves_bothi, port_halves_low, port_halves_high)
PORT_HALVES_ONE(sqrt_ps, __m256, __m256, port_halves_both, port_halves_low, port_halves_high)
#undef PORT_HALVES_ONE
#undef PORT_HALVES_TWO
#undef PORT_HALVES_WHOLE
#undef PORT_HALVES_FLOAT
PORT_HALVES __m256 port_halves_set1_ps(float x) { return port_halves_both(_mm_set1_ps(x), _mm_set1_ps(x)); }
PORT_HALVES __m256i port_halves_set1_epi32(int x) { return port_halves_bothi(_mm_set1_epi32(x), _mm_set1_epi32(x)); }
PORT_HALVES __m256i port_halves_setzero_si256(void) { return port_halves_bothi(_mm_setzero_si128(), _mm_setzero_si128()); }
PORT_HALVES __m256i port_halves_setr_epi32(int a, int b, int c, int d, int e, int f, int g, int h)
{
	return port_halves_bothi(_mm_setr_epi32(a, b, c, d), _mm_setr_epi32(e, f, g, h));
}
#define port_halves_setr_epi8(a, b, c, d, e, f, g, h, i, j, k, l, m, n, o, p, ...) \
	port_halves_bothi(_mm_setr_epi8(a, b, c, d, e, f, g, h, i, j, k, l, m, n, o, p), _mm_setr_epi8(__VA_ARGS__))
PORT_HALVES __m256 port_halves_loadu_ps(float const *p) { return port_halves_both(_mm_loadu_ps(p), _mm_loadu_ps(p + 4)); }
PORT_HALVES __m256 port_halves_load_ps(float const *p) { return port_halves_both(_mm_load_ps(p), _mm_load_ps(p + 4)); }
PORT_HALVES __m256i port_halves_loadu_si256(__m256i const *p)
{
	__m128i const *q = (__m128i const *)(void const *)p;
	return port_halves_bothi(_mm_loadu_si128(q), _mm_loadu_si128(q + 1));
}
PORT_HALVES __m256i port_halves_load_si256(__m256i const *p)
{
	__m128i const *q = (__m128i const *)(void const *)p;
	return port_halves_bothi(_mm_load_si128(q), _mm_load_si128(q + 1));
}
PORT_HALVES void port_halves_storeu_ps(float *p, __m256 v)
{
	_mm_storeu_ps(p, port_halves_low(v));
	_mm_storeu_ps(p + 4, port_halves_high(v));
}
PORT_HALVES void port_halves_store_ps(float *p, __m256 v)
{
	_mm_store_ps(p, port_halves_low(v));
	_mm_store_ps(p + 4, port_halves_high(v));
}
PORT_HALVES void port_halves_storeu_si256(__m256i *p, __m256i v)
{
	_mm_storeu_si128((__m128i *)(void *)p, port_halves_lowi(v));
	_mm_storeu_si128((__m128i *)(void *)p + 1, port_halves_highi(v));
}
PORT_HALVES void port_halves_store_si256(__m256i *p, __m256i v)
{
	_mm_store_si128((__m128i *)(void *)p, port_halves_lowi(v));
	_mm_store_si128((__m128i *)(void *)p + 1, port_halves_highi(v));
}
#define port_halves_castps_si256(v) ((__m256i)(v))
#define port_halves_castsi256_ps(v) ((__m256)(v))
#define port_halves_castsi256_si128(v) port_halves_lowi(v)
/* (the upper half of what a cast widens is always given next) */
#define port_halves_castps128_ps256(v) port_halves_both((v), (v))
#define port_halves_castsi128_si256(v) port_halves_bothi((v), (v))
/* WHICH is 1, the upper half, wherever it is asked for */
#define port_halves_insertf128_ps(v, half, which) port_halves_both(port_halves_low(v), (half))
#define port_halves_inserti128_si256(v, half, which) port_halves_bothi(port_halves_lowi(v), (half))
#define port_halves_extracti128_si256(v, which) port_halves_highi(v)
/* the halves the other way round (the one order asked for, 1, of one register twice) */
#define port_halves_permute2x128_si256(v, same, order) port_halves_bothi(port_halves_highi(v), port_halves_lowi(v))
PORT_HALVES __m256i port_halves_broadcastsi128_si256(__m128i v) { return port_halves_bothi(v, v); }
PORT_HALVES __m256i port_halves_broadcastd_epi32(__m128i v)
{
	__m128i all = _mm_shuffle_epi32(v, 0);
	return port_halves_bothi(all, all);
}
PORT_HALVES __m256i port_halves_srli_epi32(__m256i v, int n)
{
	return port_halves_bothi(_mm_srli_epi32(port_halves_lowi(v), n), _mm_srli_epi32(port_halves_highi(v), n));
}
PORT_HALVES __m256i port_halves_srai_epi32(__m256i v, int n)
{
	return port_halves_bothi(_mm_srai_epi32(port_halves_lowi(v), n), _mm_srai_epi32(port_halves_highi(v), n));
}
PORT_HALVES __m256i port_halves_slli_epi32(__m256i v, int n)
{
	return port_halves_bothi(_mm_slli_epi32(port_halves_lowi(v), n), _mm_slli_epi32(port_halves_highi(v), n));
}
PORT_HALVES __m256i port_halves_sll_epi32(__m256i v, __m128i n)
{
	return port_halves_bothi(_mm_sll_epi32(port_halves_lowi(v), n), _mm_sll_epi32(port_halves_highi(v), n));
}
/* 1 in the place each lane says (0 to 31): the power of two as a float, made whole */
PORT_HALVES __m128i port_halves_bit(__m128i n)
{
	return _mm_cvttps_epi32(_mm_castsi128_ps(_mm_add_epi32(_mm_slli_epi32(n, 23), _mm_set1_epi32(0x3f800000))));
}
PORT_HALVES int port_halves_movemask_ps(__m256 v)
{
	return _mm_movemask_ps(port_halves_low(v)) | _mm_movemask_ps(port_halves_high(v)) << 4;
}
/* whether no bit is set in both */
PORT_HALVES int port_halves_testz_si256(__m256i a, __m256i b)
{
	__m128i both = _mm_or_si128(_mm_and_si128(port_halves_lowi(a), port_halves_lowi(b)),
		_mm_and_si128(port_halves_highi(a), port_halves_highi(b)));
	return _mm_testz_si128(both, both);
}
PORT_HALVES __m256 port_halves_blendv_ps(__m256 a, __m256 b, __m256 take)
{
	return port_halves_both(_mm_blendv_ps(port_halves_low(a), port_halves_low(b), port_halves_low(take)),
		_mm_blendv_ps(port_halves_high(a), port_halves_high(b), port_halves_high(take)));
}
PORT_HALVES __m256 port_halves_fmadd_ps(__m256 a, __m256 b, __m256 c)
{
	return port_halves_both(_mm_add_ps(_mm_mul_ps(port_halves_low(a), port_halves_low(b)), port_halves_low(c)),
		_mm_add_ps(_mm_mul_ps(port_halves_high(a), port_halves_high(b)), port_halves_high(c)));
}
/* down, the one way asked for */
#define port_halves_round_ps(v, way) port_halves_both(_mm_floor_ps(port_halves_low(v)), _mm_floor_ps(port_halves_high(v)))
#define port_halves_shuffle_ps(a, b, order) port_halves_both(_mm_shuffle_ps(port_halves_low(a), port_halves_low(b), order), \
	_mm_shuffle_ps(port_halves_high(a), port_halves_high(b), order))
/* each lane one of eight words, by its number's low three bits: a word's
   four bytes picked from the half that has them, 0 from the other */
PORT_HALVES __m128i port_halves_picks(__m128i at)
{
	at = _mm_shuffle_epi8(_mm_slli_epi32(_mm_and_si128(at, _mm_set1_epi32(7)), 2),
		_mm_setr_epi8(0, 0, 0, 0, 4, 4, 4, 4, 8, 8, 8, 8, 12, 12, 12, 12));
	return _mm_add_epi8(at, _mm_set1_epi32(0x03020100));
}
PORT_HALVES __m128i port_halves_pick(__m256i v, __m128i picks)
{
	return _mm_or_si128(_mm_shuffle_epi8(port_halves_lowi(v), _mm_add_epi8(picks, _mm_set1_epi8(0x70))),
		_mm_shuffle_epi8(port_halves_highi(v), _mm_sub_epi8(picks, _mm_set1_epi8(0x10))));
}
PORT_HALVES __m256i port_halves_permutevar8x32_epi32(__m256i v, __m256i at)
{
	return port_halves_bothi(port_halves_pick(v, port_halves_picks(port_halves_lowi(at))),
		port_halves_pick(v, port_halves_picks(port_halves_highi(at))));
}
#define port_halves_permutevar8x32_ps(v, at) ((__m256)port_halves_permutevar8x32_epi32((__m256i)(v), (at)))
PORT_HALVES __m256i port_halves_cvtepu8_epi32(__m128i v)
{
	return port_halves_bothi(_mm_cvtepu8_epi32(v), _mm_cvtepu8_epi32(_mm_srli_si128(v, 4)));
}
#define port_halves_setr_pd(a, b, c, d) ((__m256d){ (a), (b), (c), (d) })
#define port_halves_set1_pd(x) ((__m256d){ (x), (x), (x), (x) })
PORT_HALVES __m128 port_halves_cvtpd_ps(__m256d v)
{
	return _mm_movelh_ps(_mm_cvtpd_ps(__builtin_shufflevector(v, v, 0, 1)), _mm_cvtpd_ps(__builtin_shufflevector(v, v, 2, 3)));
}
#undef PORT_HALVES
#pragma clang attribute pop
#endif

#elif !defined(PORT_WIDE_LANES)

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <emmintrin.h>   /* the 8888 texels' four parts at once */
#if defined(__i386__) || defined(__x86_64__)
#include <cpuid.h>       /* whether the processor has AVX2 */
#include <immintrin.h>
#include <tmmintrin.h>   /* (on Windows clang's immintrin.h leaves these five out) */
#include <smmintrin.h>
#include <avxintrin.h>
#include <avx2intrin.h>
#include <fmaintrin.h>
#define PORT_WIDE_EIGHT 1
#else
#define PORT_WIDE_EIGHT 0
#endif

#include "graphics.h"

/* a check's last counts at the end of a run. The port's end of a run
   (port/link/start.cpp) ends the process before the image's destructors
   run, but a function given to atexit once the game has started does run,
   so each check gives its own when its switch is first read; TOLD keeps
   two threads that read it at once from giving it twice */
static void port_pixel_at_end(void (*report)(void), int *told)
{
	if (!__atomic_exchange_n(told, 1, __ATOMIC_RELAXED))
		atexit(report);
}

struct port_pixel_counts port_pixel_counts;
struct port_pixel_unread port_pixel_unread;

/* ---- the same numbers in fewer steps ---- */

/* (the largest whole number not above x is graphics.h's port_floorf) */

/* a channel of n + 1 steps to its value: the division by n, once for
   each step (the same single-precision division, so the same values) */
static float port_over_255[256], port_over_63[64], port_over_31[32], port_over_15[16];

/* 1 when a byte as a float divided by 255 in the SSE unit's four-lane
   division gives port_over_255's value for every byte, checked once below
   (the table is made at start-up in the start's rounding to the nearest,
   and one division of the same two numbers in that rounding gives the same
   quotient). The 8888 texels' four parts are then worked out at once
   (port_plan_bytes_four) in a draw whose SSE unit rounds to the nearest
   too */
static int port_bytes_four_exact;

__attribute__((constructor)) static void port_pixel_tables(void)
{
	int i;
	for (i = 0; i < 256; i++)
		port_over_255[i] = (float)i / 255.0f;
	for (i = 0; i < 64; i++)
		port_over_63[i] = (float)i / 63.0f;
	for (i = 0; i < 32; i++)
		port_over_31[i] = (float)i / 31.0f;
	for (i = 0; i < 16; i++)
		port_over_15[i] = (float)i / 15.0f;
	port_bytes_four_exact = !(_mm_getcsr() & 0x6000);
	for (i = 0; i < 256; i += 4)
	{
		float q[4];
		_mm_storeu_ps(q, _mm_div_ps(_mm_cvtepi32_ps(_mm_setr_epi32(i, i + 1, i + 2, i + 3)), _mm_set1_ps(255.0f)));
		if (memcmp(q, &port_over_255[i], sizeof(q)) != 0)
			port_bytes_four_exact = 0;
	}
}

/* ---- texture formats ---- */

/* how a format's texel is read: the bytes it takes (or the block kind) and
   its channels */
enum port_texel_kind
{
	PORT_TEXEL_NONE,
	PORT_TEXEL_ARGB8888,   /* 0x06, 0x12: a word, alpha on top */
	PORT_TEXEL_XRGB8888,   /* 0x07, 0x1e: the same, alpha 1 */
	PORT_TEXEL_ARGB4444,   /* 0x04, 0x1d (the font) */
	PORT_TEXEL_ARGB1555,   /* 0x02, 0x10 */
	PORT_TEXEL_XRGB1555,   /* 0x03, 0x1c */
	PORT_TEXEL_RGB565,     /* 0x05, 0x11 */
	PORT_TEXEL_Y8,         /* 0x00, 0x13: a grey, alpha 1 */
	PORT_TEXEL_AY8,        /* 0x01, 0x1b: a grey that is the alpha too */
	PORT_TEXEL_A8,         /* 0x19, 0x1f: an alpha alone (white) */
	PORT_TEXEL_A8Y8,       /* 0x1a, 0x20: alpha above a grey */
	PORT_TEXEL_P8,         /* 0x0b: an index into the stage's palette */
	PORT_TEXEL_DEPTH24,    /* 0x2e: a 24-bit depth above the stencil byte, read through the
	                          shadow compare (port_shadow_test) */
	PORT_TEXEL_PAIR,       /* 0x28, 0x17: two bytes, the low one the red and the blue, the high one the
	                          green and the alpha; and the 15 kinds after it: some of the parts signed numbers
	                          (D3DTSS_COLORSIGN's top four bits, the alpha's the lowest, then the red's, the
	                          green's and the blue's) */
	PORT_TEXEL_DXT1 = PORT_TEXEL_PAIR + 16,   /* 0x0c: 4 x 4 blocks of 8 bytes */
	PORT_TEXEL_DXT3,       /* 0x0e: 4 x 4 blocks of 16 bytes, explicit alpha */
	PORT_TEXEL_DXT5        /* 0x0f: 4 x 4 blocks of 16 bytes, interpolated alpha */
};

static enum port_texel_kind port_texel_kind(DWORD format)
{
	switch (format)
	{
	case 0x06: case 0x12: return PORT_TEXEL_ARGB8888;
	case 0x07: case 0x1e: return PORT_TEXEL_XRGB8888;
	case 0x04: case 0x1d: return PORT_TEXEL_ARGB4444;
	case 0x02: case 0x10: return PORT_TEXEL_ARGB1555;
	case 0x03: case 0x1c: return PORT_TEXEL_XRGB1555;
	case 0x05: case 0x11: return PORT_TEXEL_RGB565;
	case 0x00: case 0x13: return PORT_TEXEL_Y8;
	case 0x01: case 0x1b: return PORT_TEXEL_AY8;
	case 0x19: case 0x1f: return PORT_TEXEL_A8;
	case 0x1a: case 0x20: return PORT_TEXEL_A8Y8;
	case 0x0b: return PORT_TEXEL_P8;
	case PORT_SHADOW_FORMAT: return PORT_TEXEL_DEPTH24;
	case 0x28: case 0x17: return PORT_TEXEL_PAIR;
	case 0x0c: return PORT_TEXEL_DXT1;
	case 0x0e: return PORT_TEXEL_DXT3;
	case 0x0f: return PORT_TEXEL_DXT5;
	}
	return PORT_TEXEL_NONE;
}

/* how a format is read, for a sampler made by hand (a test's) */
int port_sampler_kind_of(DWORD format)
{
	return port_texel_kind(format);
}

/* the offset of a texel in a swizzled level (bitmap_get_swizzled_offsets's order;
   graphics_target.c's swizzled targets use it too) */
/* a number's low 16 bits spread to the even bits */
static inline DWORD port_spread_bits(DWORD v)
{
	v &= 0xffffu;
	v = (v | (v << 8)) & 0x00ff00ffu;
	v = (v | (v << 4)) & 0x0f0f0f0fu;
	v = (v | (v << 2)) & 0x33333333u;
	v = (v | (v << 1)) & 0x55555555u;
	return v;
}

/* the bits a size needs: the smallest b with 1 << b at or above it */
static inline DWORD port_size_bits(DWORD size)
{
	return size <= 1 ? 0 : 32 - (DWORD)__builtin_clz(size - 1);
}

DWORD port_swizzle(DWORD x, DWORD y, DWORD width, DWORD height)
{
	DWORD offset, out;
	DWORD wbits = port_size_bits(width), hbits = port_size_bits(height), common;
	common = wbits < hbits ? wbits : hbits;
	/* the shorter side's bits from each, x on the even bits and y on the
	   odd ones, spread at once rather than bit by bit */
	if (common <= 16)
	{
		DWORD mask = (1u << common) - 1u;
		offset = port_spread_bits(x & mask) | (port_spread_bits(y & mask) << 1);
		out = 2 * common;
	}
	else
	{
		DWORD bit;
		offset = 0;
		out = 0;
		for (bit = 0; bit < common; bit++)
		{
			offset |= ((x >> bit) & 1u) << out++;
			offset |= ((y >> bit) & 1u) << out++;
		}
	}
	if (wbits > common)
		offset |= (x >> common) << out;
	else if (hbits > common)
		offset |= (y >> common) << out;
	return offset;
}

/* the offset of a texel in a swizzled volume level, as the public
   descriptions of the graphics unit's texture layout give it: the bits of
   x, y and z dealt in turn from the lowest, each dimension dropping out
   when its bits run out (so a volume one slice deep is port_swizzle's
   order). The game's own volumes are swizzled in its maps' data; the one
   it makes itself (placeholder_textures_create's 4 x 4 x 4) it fills word by word with
   two colours in turn. */
static DWORD port_swizzle3(DWORD x, DWORD y, DWORD z, DWORD width, DWORD height, DWORD depth)
{
	DWORD offset = 0, bit, out = 0, wbits = 0, hbits = 0, dbits = 0;
	while ((1u << wbits) < width)
		wbits++;
	while ((1u << hbits) < height)
		hbits++;
	while ((1u << dbits) < depth)
		dbits++;
	for (bit = 0; bit < wbits || bit < hbits || bit < dbits; bit++)
	{
		if (bit < wbits)
			offset |= ((x >> bit) & 1u) << out++;
		if (bit < hbits)
			offset |= ((y >> bit) & 1u) << out++;
		if (bit < dbits)
			offset |= ((z >> bit) & 1u) << out++;
	}
	return offset;
}

/* a colour word (alpha, red, green, blue from the top byte) to the four
   parts, red first */
static inline __attribute__((always_inline)) void port_word_color(DWORD word, float out[4])
{
	out[0] = port_over_255[(word >> 16) & 0xff];
	out[1] = port_over_255[(word >> 8) & 0xff];
	out[2] = port_over_255[word & 0xff];
	out[3] = port_over_255[word >> 24];
}

/* a 16-bit 5-6-5 colour to 8-bit parts (the top bits repeated below) */
static void port_565(unsigned value, unsigned rgb[3])
{
	unsigned r = (value >> 11) & 31, g = (value >> 5) & 63, b = value & 31;
	rgb[0] = (r << 3) | (r >> 2);
	rgb[1] = (g << 2) | (g >> 4);
	rgb[2] = (b << 3) | (b >> 2);
}

/* a texel of a compressed level: the 4 x 4 block holding it, decoded as the
   public block formats give it */
static void port_block_texel(struct port_sampler const *s, DWORD x, DWORD y, float out[4])
{
	DWORD blocks_across = (s->width + 3) / 4;
	DWORD block_bytes = s->kind == PORT_TEXEL_DXT1 ? 8 : 16;
	BYTE const *block = s->bits + (y / 4) * s->pitch + (x / 4) * block_bytes;
	BYTE const *colors = s->kind == PORT_TEXEL_DXT1 ? block : block + 8;
	unsigned c0 = colors[0] | (colors[1] << 8), c1 = colors[2] | (colors[3] << 8);
	unsigned index = (colors[4 + (y & 3)] >> (2 * (x & 3))) & 3;
	unsigned a[3], b[3], rgb[3], alpha = 255, i;
	(void)blocks_across;
	port_565(c0, a);
	port_565(c1, b);
	for (i = 0; i < 3; i++)
	{
		if (index == 0)
			rgb[i] = a[i];
		else if (index == 1)
			rgb[i] = b[i];
		else if (s->kind != PORT_TEXEL_DXT1 || c0 > c1)
			rgb[i] = index == 2 ? (2 * a[i] + b[i]) / 3 : (a[i] + 2 * b[i]) / 3;
		else
			rgb[i] = index == 2 ? (a[i] + b[i]) / 2 : 0;
	}
	if (s->kind == PORT_TEXEL_DXT1 && c0 <= c1 && index == 3)
		alpha = 0;
	else if (s->kind == PORT_TEXEL_DXT3)
	{
		unsigned nibble = (block[(y & 3) * 2 + (x & 3) / 2] >> (4 * (x & 1))) & 15;
		alpha = nibble * 17;
	}
	else if (s->kind == PORT_TEXEL_DXT5)
	{
		unsigned a0 = block[0], a1 = block[1], bitpos = 3 * ((y & 3) * 4 + (x & 3));
		unsigned long long bits = 0;
		unsigned code;
		for (i = 0; i < 6; i++)
			bits |= (unsigned long long)block[2 + i] << (8 * i);
		code = (unsigned)(bits >> bitpos) & 7;
		if (code == 0)
			alpha = a0;
		else if (code == 1)
			alpha = a1;
		else if (a0 > a1)
			alpha = ((8 - code) * a0 + (code - 1) * a1) / 7;
		else if (code == 6)
			alpha = 0;
		else if (code == 7)
			alpha = 255;
		else
			alpha = ((6 - code) * a0 + (code - 1) * a1) / 5;
	}
	out[0] = port_over_255[rgb[0] & 255];
	out[1] = port_over_255[rgb[1] & 255];
	out[2] = port_over_255[rgb[2] & 255];
	out[3] = port_over_255[alpha & 255];
}

/* the shadow compare of a depth texel: the texel's 24-bit depth against
   the read's reference, under D3DRS_SHADOWFUNC's function (the public
   OpenGL numbers, as the game's other compare states: 0x200 never to 0x207
   always; any other value never), 1 where it holds. The texel's depth is
   on the left: the game draws its shadow map with the depth cleared to
   1.0, the largest depth, and a depth offset of 550 and a slope of 2
   (shadow_map_states_begin), and reads it in the light's pass (render mode 11,
   which adds the light) under 0x204, greater: so a place nothing stands in
   front of, where the texel holds the clear or the offset depth of the
   place itself, gives 1, lit (a choice the game's own passes support; see
   the README) */
static int port_shadow_test(DWORD function, DWORD depth, float reference)
{
	float d = (float)depth;
	switch (function)
	{
	case 0x201: return d < reference;
	case 0x202: return d == reference;
	case 0x203: return d <= reference;
	case 0x204: return d > reference;
	case 0x205: return d != reference;
	case 0x206: return d >= reference;
	case 0x207: return 1;
	}
	return 0;
}

/* one texel's bytes at p (a format that is not compressed) */
/* a byte as a signed number: two's complement, and twice the value over 255
   (public tests on the console's hardware read 2, 128 and 254 of 255 for
   the bytes 1, 0x40 and 0x7f), so 0x7f is a little short of 1 and 0x80 a
   little below -1 */
static inline float port_pair_part(BYTE byte)
{
	int value = byte >= 128 ? (int)byte - 256 : (int)byte;
	return (float)(2 * value) / 255.0f;
}

static void port_texel_bytes(struct port_sampler const *s, BYTE const *p, float out[4])
{
	unsigned v;
	switch (s->kind)
	{
	case PORT_TEXEL_ARGB8888:
	case PORT_TEXEL_XRGB8888:
		v = p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned)p[3] << 24);
		port_word_color(v, out);
		if (s->kind == PORT_TEXEL_XRGB8888)
			out[3] = 1.0f;
		break;
	case PORT_TEXEL_ARGB4444:
		v = p[0] | (p[1] << 8);
		out[0] = port_over_15[(v >> 8) & 15];
		out[1] = port_over_15[(v >> 4) & 15];
		out[2] = port_over_15[v & 15];
		out[3] = port_over_15[(v >> 12) & 15];
		break;
	case PORT_TEXEL_ARGB1555:
	case PORT_TEXEL_XRGB1555:
		v = p[0] | (p[1] << 8);
		out[0] = port_over_31[(v >> 10) & 31];
		out[1] = port_over_31[(v >> 5) & 31];
		out[2] = port_over_31[v & 31];
		out[3] = s->kind == PORT_TEXEL_XRGB1555 || (v & 0x8000) ? 1.0f : 0.0f;
		break;
	case PORT_TEXEL_RGB565:
		v = p[0] | (p[1] << 8);
		out[0] = port_over_31[(v >> 11) & 31];
		out[1] = port_over_63[(v >> 5) & 63];
		out[2] = port_over_31[v & 31];
		out[3] = 1.0f;
		break;
	case PORT_TEXEL_Y8:
		out[0] = out[1] = out[2] = port_over_255[p[0]];
		out[3] = 1.0f;
		break;
	case PORT_TEXEL_AY8:
		out[0] = out[1] = out[2] = out[3] = port_over_255[p[0]];
		break;
	case PORT_TEXEL_A8:
		out[0] = out[1] = out[2] = 1.0f;
		out[3] = port_over_255[p[0]];
		break;
	case PORT_TEXEL_A8Y8:
		out[0] = out[1] = out[2] = port_over_255[p[0]];
		out[3] = port_over_255[p[1]];
		break;
	case PORT_TEXEL_DEPTH24:
		v = p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned)p[3] << 24);
		/* the drawing backend's image: the depth itself (24 bits: a float
		   holds it whole), which its shaders compare */
		if (s->shadow_function == PORT_SHADOW_RAW)
			out[0] = out[1] = out[2] = out[3] = (float)(v >> 8);
		else
			out[0] = out[1] = out[2] = out[3] = port_shadow_test(s->shadow_function, v >> 8, s->shadow_reference) ?
				1.0f : 0.0f;
		break;
	case PORT_TEXEL_P8:
		if (s->palette)
			port_word_color(s->palette[p[0]], out);
		else
			out[0] = out[1] = out[2] = out[3] = 0.0f;
		break;
	default:
		if (s->kind >= PORT_TEXEL_PAIR && s->kind < PORT_TEXEL_DXT1)
		{
			unsigned is_signed = (unsigned)s->kind - PORT_TEXEL_PAIR;
			out[0] = is_signed & 2 ? port_pair_part(p[0]) : port_over_255[p[0]];
			out[1] = is_signed & 4 ? port_pair_part(p[1]) : port_over_255[p[1]];
			out[2] = is_signed & 8 ? port_pair_part(p[0]) : port_over_255[p[0]];
			out[3] = is_signed & 1 ? port_pair_part(p[1]) : port_over_255[p[1]];
			break;
		}
		out[0] = out[1] = out[2] = out[3] = 0.0f;
		break;
	}
}

/* the colour sign of a texture that is not a pair (D3DTSS_COLORSIGN's top
   four bits, the alpha's the lowest, then the red's, the green's and the
   blue's): which parts of its texel are signed numbers. Public tests on the
   console's hardware, for each kind of format the game has, the compressed
   ones too: each bit changes its own part alone, after the format is
   decoded and before the filter; and a part the format does not hold (an
   alpha that is always 1, the white of an alpha alone) is the byte 255 and
   so read as -1 over 127.5. A depth stays as it is (not tested there, and
   the game sets no sign for one). A map's material asks for it: the water's
   sets the sign for its ripples, which are a pair, and draws a few times
   under it with a compressed texture in their place while the level is new */
static unsigned port_sampler_signs(int kind, DWORD sign)
{
	return kind == PORT_TEXEL_DEPTH24 ? 0 : sign >> 28;
}

/* those parts of a texel read as signed numbers, each by its byte as a
   pair's are (a part of fewer bits by the byte it stands for) */
static __attribute__((noinline)) void port_texel_signs(unsigned signs, float out[4])
{
	int c;
	for (c = 0; c < 4; c++)
		if (signs & (c == 3 ? 1u : 2u << c))
			out[c] = port_pair_part((BYTE)lrintf(out[c] * 255.0f));
}

/* one texel, at whole texel x and y (already inside the level) */
static inline __attribute__((always_inline)) void port_texel(struct port_sampler const *s, DWORD x, DWORD y,
	float out[4])
{
	/* a swizzled volume read as a flat texture: its first slice, in the
	   volume's order */
	if (s->kind >= PORT_TEXEL_DXT1)
		port_block_texel(s, x, y, out);
	else
		port_texel_bytes(s, s->bits + (s->swizzled ? (s->depth > 1 ? port_swizzle3(x, y, 0, s->width, s->height,
			s->depth) : port_swizzle(x, y, s->width, s->height)) * s->bytes : y * s->pitch + x * s->bytes), out);
	if (s->signs)
		port_texel_signs(s->signs, out);
}

/* one texel of a volume, at whole texel x, y and slice z (already inside
   the level): a swizzled level in port_swizzle3's order, a compressed one
   as slices of blocks one after the other (graphics_memory.c's shape) */
static void port_texel3(struct port_sampler const *s, DWORD x, DWORD y, DWORD z, float out[4])
{
	if (s->kind >= PORT_TEXEL_DXT1 || !s->swizzled)
	{
		struct port_sampler slice;
		memcpy(&slice, s, offsetof(struct port_sampler, mips));
		slice.bits += (size_t)z * s->slice;
		port_texel(&slice, x, y, out);
		return;
	}
	port_texel_bytes(s, s->bits + port_swizzle3(x, y, z, s->width, s->height, s->depth) * s->bytes, out);
	if (s->signs)
		port_texel_signs(s->signs, out);
}

/* a whole texel coordinate through the stage's address mode; 0 when it
   lands on the border */
static int port_address(DWORD mode, long i, DWORD size, DWORD *out)
{
	long n = (long)size;
	/* a coordinate inside the level is itself in every mode below (wrap's
	   remainder, mirror's, the border's and the clamp's all leave it); wrap
	   on a size that is a power of two keeps the low bits (the same as the
	   remainder made positive) */
	if (i >= 0 && i < n)
	{
		*out = (DWORD)i;
		return 1;
	}
	if (mode == 1 && n > 0 && (n & (n - 1)) == 0)
	{
		*out = (DWORD)(i & (n - 1));
		return 1;
	}
	switch (mode)
	{
	case 1: /* wrap */
		i %= n;
		if (i < 0)
			i += n;
		break;
	case 2: /* mirror */
	{
		long period = 2 * n;
		i %= period;
		if (i < 0)
			i += period;
		if (i >= n)
			i = period - 1 - i;
		break;
	}
	case 4: /* border */
		if (i < 0 || i >= n)
			return 0;
		break;
	default: /* clamp (3), and any other */
		if (i < 0)
			i = 0;
		if (i >= n)
			i = n - 1;
		break;
	}
	*out = (DWORD)i;
	return 1;
}

static inline __attribute__((always_inline)) void port_texel_at(struct port_sampler const *s, long i, long j,
	float out[4])
{
	DWORD x, y;
	if (!port_address(s->address_u, i, s->width, &x) || !port_address(s->address_v, j, s->height, &y))
	{
		port_word_color(s->border, out);
		return;
	}
	port_texel(s, x, y, out);
}

/* four floats as one vector (the colour's parts, or the colour's three and
   a fourth worked out and never kept); each part goes through the same
   single-precision steps as one float would */
typedef float port_vec __attribute__((vector_size(16)));
typedef int port_ivec __attribute__((vector_size(16)));

static inline __attribute__((always_inline)) port_vec port_vsplat(float x)
{
	port_vec v = { x, x, x, x };
	return v;
}

static inline __attribute__((always_inline)) port_vec port_vload(float const *p)
{
	port_vec v;
	memcpy(&v, p, sizeof(v));
	return v;
}

/* a float's whole number as a long; for one a long cannot hold (no number or
   an infinity, which a vertex program's coordinate can be) the lowest long,
   as the processor's own conversion gives it: the address mode then brings
   it into the level */
static inline __attribute__((always_inline)) long port_texel_whole(float value)
{
	return value >= -2147483648.0f && value < 2147483648.0f ? (long)value : -2147483647L - 1;
}

/* the texture at a coordinate in texels (u, v): the nearest texel (point)
   or the four around it weighed (linear), texel centres at the half */
static void port_sample(struct port_sampler const *s, float u, float v, int linear, float out[4])
{
	if (!linear)
	{
		port_texel_at(s, port_texel_whole(port_floorf(u)), port_texel_whole(port_floorf(v)), out);
		return;
	}
	{
		float fu = u - 0.5f, fv = v - 0.5f;
		float iu = port_floorf(fu), iv = port_floorf(fv);
		float a = fu - iu, b = fv - iv;
		float t00[4], t10[4], t01[4], t11[4];
		long i = port_texel_whole(iu), j = port_texel_whole(iv);
		port_vec top, bottom, weighed;
		port_texel_at(s, i, j, t00);
		port_texel_at(s, i + 1, j, t10);
		port_texel_at(s, i, j + 1, t01);
		port_texel_at(s, i + 1, j + 1, t11);
		/* the four parts at once: top = t00 + (t10 - t00) * a, bottom the same
		   below, then top + (bottom - top) * b */
		top = port_vload(t00) + (port_vload(t10) - port_vload(t00)) * port_vsplat(a);
		bottom = port_vload(t01) + (port_vload(t11) - port_vload(t01)) * port_vsplat(a);
		weighed = top + (bottom - top) * port_vsplat(b);
		memcpy(out, &weighed, sizeof(weighed));
	}
}

static void port_texel3_at(struct port_sampler const *s, long i, long j, long k, float out[4])
{
	DWORD x, y, z;
	if (!port_address(s->address_u, i, s->width, &x) || !port_address(s->address_v, j, s->height, &y) ||
		!port_address(s->address_w, k, s->depth, &z))
	{
		port_word_color(s->border, out);
		return;
	}
	port_texel3(s, x, y, z, out);
}

/* a volume at a coordinate in texels (u, v, w): the nearest texel
   (point), or the eight around it weighed (linear): in each of the two
   slices as port_sample weighs four, then the two slices by the third
   part */
static void port_sample3(struct port_sampler const *s, float u, float v, float w, int linear, float out[4])
{
	if (!linear)
	{
		port_texel3_at(s, port_texel_whole(port_floorf(u)), port_texel_whole(port_floorf(v)), port_texel_whole(port_floorf(w)), out);
		return;
	}
	{
		float fu = u - 0.5f, fv = v - 0.5f, fw = w - 0.5f;
		float iu = port_floorf(fu), iv = port_floorf(fv), iw = port_floorf(fw);
		float a = fu - iu, b = fv - iv, d = fw - iw;
		float slices[2][4];
		long i = port_texel_whole(iu), j = port_texel_whole(iv), k = port_texel_whole(iw);
		int c, n;
		for (n = 0; n < 2; n++)
		{
			float t00[4], t10[4], t01[4], t11[4];
			port_texel3_at(s, i, j, k + n, t00);
			port_texel3_at(s, i + 1, j, k + n, t10);
			port_texel3_at(s, i, j + 1, k + n, t01);
			port_texel3_at(s, i + 1, j + 1, k + n, t11);
			for (c = 0; c < 4; c++)
			{
				float top = t00[c] + (t10[c] - t00[c]) * a;
				float bottom = t01[c] + (t11[c] - t01[c]) * a;
				slices[n][c] = top + (bottom - top) * b;
			}
		}
		for (c = 0; c < 4; c++)
			out[c] = slices[0][c] + (slices[1][c] - slices[0][c]) * d;
	}
}

/* from one face of a cube map to the next. A cube map the device made
   has the device's own layout (graphics_memory.c). One the game made over
   its map's pixel data (texture_cache_bitmap_build_texture) has the
   graphics unit's, as the public descriptions of it give it: a face's
   levels one after the other with nothing between, the face rounded up
   to 128 bytes. */
static DWORD port_face_bytes(struct D3DPixelContainer const *texture)
{
	struct port_level level;
	DWORD levels = (texture->Format >> 16) & 0xf, bytes = 0, i;
	if (port_resource_lookup(texture))
		return port_container_level(texture, 1, 0, &level) ? level.offset : 0;
	if (levels == 0)
		levels = 1;
	for (i = 0; i < levels; i++)
		if (port_container_level(texture, 0, i, &level))
			bytes += level.size;
	return (bytes + 127u) & ~127u;
}

/* ---- a texture's levels, worked out once a shape ----

   Each draw's state asks for the shape and the place of every level of
   every stage's texture (port_sampler_setup below), and each of those is
   a walk over the levels before it (graphics_memory.c), on the device's
   thread. For a texture with no size word (swizzled or compressed) all of
   it follows from the header's format word, whether the device made the
   texture and whether the mode reads a cube map; only the test against the
   memory's end reads the texture's place. So the levels are worked out the
   first time such a shape is met, by the same calls, and copied after
   that. The furthest byte the levels reach, kept with them, tells whether
   the memory ends inside them; then, and for a linear texture, they are
   worked out anew.

   HALO2_PORT_PIXEL_LEVELS: unset or 1, this; 0, worked out at every draw;
   check, both, compared byte for byte, the counts on the error output. */
struct port_level_chain
{
	DWORD format;                 /* the header's format word */
	int key;                      /* 0 empty; else 1 with 2 for a cube map read, 4 for a texture the device made */
	DWORD face_bytes;             /* port_face_bytes, for a cube map read as one */
	DWORD mip_levels;
	unsigned long long reach;     /* the bytes from the texture's place to the furthest end of a level after level 0 */
	struct port_level first;      /* level 0 */
	struct port_sampler_level mips[PORT_SAMPLER_LEVELS];   /* from level 1 (level 0's are the sampler's own) */
};

#define PORT_LEVEL_CHAINS 128
static struct port_level_chain port_level_chains[PORT_LEVEL_CHAINS];
static int port_level_chain_mode = -1;
/* the check's: samplers compared, and those that differed */
static unsigned long port_level_chain_checked, port_level_chain_different;

static __attribute__((noinline)) int port_level_chain_read(void)
{
	char const *asked = getenv("HALO2_PORT_PIXEL_LEVELS");
	port_level_chain_mode = asked && !strcmp(asked, "0") ? 0 : asked && !strcmp(asked, "check") ? 2 : 1;
	return port_level_chain_mode;
}

/* the chain of a texture with no size word, made the first time its shape
   is met (the device's thread alone asks); NULL when it has no level 0 */
static struct port_level_chain const *port_level_chain_of(struct D3DPixelContainer const *texture, int cube, int own)
{
	int key = 1 | (cube ? 2 : 0) | (own ? 4 : 0);
	DWORD format = texture->Format;
	DWORD hash = (format ^ (DWORD)key << 4) * 0x9e3779b1u;
	struct port_level_chain *c = &port_level_chains[(hash >> 16) % PORT_LEVEL_CHAINS];
	int volume_texture = ((format >> 4) & 0xf) == 3, faces_apart = cube && !volume_texture &&
		(format & PORT_FORMAT_CUBEMAP) != 0;
	DWORD levels = (format >> 16) & 0xf, after, i, before = cube ? 5 : 0;
	if (c->key == key && c->format == format)
		return c;
	c->key = 0;
	if (!port_container_level(texture, 0, 0, &c->first) || !c->first.width || !c->first.height)
		return NULL;
	c->format = format;
	c->face_bytes = faces_apart ? port_face_bytes(texture) : 0;
	c->mip_levels = 1;
	c->reach = 0;
	memset(c->mips, 0, sizeof(c->mips));
	c->mips[0].width = c->first.width;
	c->mips[0].height = c->first.height;
	c->mips[0].depth = volume_texture ? c->first.depth : 1;
	/* (port_sampler_setup's own steps, without its test of the memory's
	   end: REACH stands for it. A volume read whole or not, level 0's
	   bytes are the container's here: a flat texture read as a volume is
	   left to the old way) */
	after = c->first.size;
	for (i = 1; i < levels && i < PORT_SAMPLER_LEVELS; i++)
	{
		struct port_level next;
		unsigned long long end;
		DWORD at;
		if (c->mips[i - 1].width == 1 && c->mips[i - 1].height == 1 && c->mips[i - 1].depth <= 1)
			break;
		if (!port_container_level(texture, 0, i, &next) || !next.width || !next.height)
			break;
		at = own ? next.offset - c->first.offset : after;
		after += next.size;
		if (faces_apart && (unsigned long long)at + next.size > c->face_bytes)
			break;
		end = c->first.offset + (unsigned long long)before * c->face_bytes + at + next.size;
		if (end > c->reach)
			c->reach = end;
		c->mips[i].offset = at;
		c->mips[i].width = next.width;
		c->mips[i].height = next.height;
		c->mips[i].pitch = next.pitch;
		c->mips[i].size = next.size;
		c->mips[i].depth = volume_texture ? next.depth : 1;
		c->mips[i].slice = next.slice;
		c->mip_levels = i + 1;
	}
	c->key = key;
	return c;
}

/* ---- the anisotropic filter ----

   A pixel that sees a texture at a slant covers a long, narrow strip of
   its texels. The linear filter goes by the longer side alone: it takes a
   level so small that the strip is one texel long, and what lies across it
   is blurred away. A material's stage can ask for more (shader_state_apply_samplers
   passes its record's numbers on): the filter 3 with a largest count of
   reads, 4 in every map. (No stage record of any map has a filter value of
   4.) The device then reads several times along the longer side, at the
   level the shorter one asks for, and takes the mean.

   How many and where follows the public description of anisotropic
   filtering. With A and B the texels a pixel's step across and its step
   down go, the longer and the shorter of the two:
     - reads: longer over shorter, rounded up, the largest count at most;
       one where the longer is no more than a texel;
     - the level: that of the shorter, or of the longer over the largest
       count where that is more, by the stage's rule (port_stage_lod);
     - the places: along the longer step, read I of N at I / (N + 1) less a
       half of it (I from 1).
   What the console's own unit does beyond that is not described anywhere
   public; the numbers here are the port's choice where that says nothing.

   The mean is the first read plus the others' differences from it over the
   count, so reads of one colour give that colour's own bits. Every way
   here takes the same steps: one pixel (port_spread_of: port_pixel_shade
   and the plan's reads), and four or eight side by side (PORT_W(lods),
   PORT_W(spread)). port/speed/host/spread_test.c holds them against the
   rule in double. HALO2_PORT_PIXEL_SPREAD=0: one read (for a comparison).

   graphics.h's sampler has no field for the count: it goes in the word of
   the shadow compare, which nothing reads for a texture that is no depth
   texture (port_sampler_most is the one place that knows). */
#define PORT_FILTER_SPREAD 3
#define PORT_SPREAD_MOST 4

/* read I's place along the step for a count of N ([I][N]), and one over it */
static float const __attribute__((aligned(32))) port_spread_at[PORT_SPREAD_MOST][8] = {
	{ 0.0f, 0.0f, -1.0f / 6.0f, -0.25f, -0.3f, 0.0f, 0.0f, 0.0f },
	{ 0.0f, 0.0f, 1.0f / 6.0f, 0.0f, -0.1f, 0.0f, 0.0f, 0.0f },
	{ 0.0f, 0.0f, 0.0f, 0.25f, 0.1f, 0.0f, 0.0f, 0.0f },
	{ 0.0f, 0.0f, 0.0f, 0.0f, 0.3f, 0.0f, 0.0f, 0.0f }
};
static float const __attribute__((aligned(32))) port_spread_over[8] = {
	1.0f, 1.0f, 0.5f, 1.0f / 3.0f, 0.25f, 1.0f, 1.0f, 1.0f
};

static int port_pixel_spread_value = -1;

/* whether eight pixels' several reads of a flat stage are taken together:
   the level and its filters worked out once, for they are the same in each
   read, and the sums kept in the texels' larger scale (port_wide8_flat_spread).
   HALO2_PORT_PIXEL_SPREAD_TOGETHER: unset or 1, so; 0, a read at a time.
   The bits are the same */
static int port_pixel_together_value = -1;

static int port_pixel_spread_together(void)
{
	if (port_pixel_together_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_SPREAD_TOGETHER");
		port_pixel_together_value = !(asked && strcmp(asked, "0") == 0);
	}
	return port_pixel_together_value;
}

static void port_sampler_most_set(struct port_sampler *s, DWORD most)
{
	if (port_pixel_spread_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_SPREAD");
		port_pixel_spread_value = !(asked && strcmp(asked, "0") == 0);
	}
	if (s->kind != PORT_TEXEL_DEPTH24 && port_pixel_spread_value)
		s->shadow_function = most < PORT_SPREAD_MOST ? most : PORT_SPREAD_MOST;
}

/* the reads a pixel of the sampler's takes at most: 1 for any other filter */
static inline DWORD port_sampler_most(struct port_sampler const *s)
{
	return s->kind != PORT_TEXEL_DEPTH24 && s->shadow_function > 1 ? s->shadow_function : 1;
}

/* the stages (a bit each) whose pixels may take several reads: flat
   textures at their own coordinates. Their level, count and step are
   always worked out at the pixel (graphics_raster.c asks for their planes) */
unsigned port_pixel_spreads(struct port_pixel_state const *state)
{
	unsigned stage, spreads = 0;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_sampler const *s = &state->samplers[stage];
		if (state->texture_modes[stage] == 1 && s->on && !s->cube && !s->volume && port_sampler_most(s) > 1)
			spreads |= 1u << stage;
	}
	return spreads;
}

/* a state gathered ahead of its draw (port_pixel_begin_ahead): it may
   never be drawn, so it says nothing */
static int port_pixel_ahead;

static void port_pixel_note(char const *message)
{
	if (!port_pixel_ahead)
		port_graphics_note(message);
}

/* the sampler of a stage: the texture set on it, its levels, the
   stage's address modes and filters; kind: what the mode reads, 0 a flat
   texture, 1 a cube map, 2 a volume. MODE 0 works the levels out itself,
   1 takes them from the shape's chain (above), -1 does as 0 and counts
   nothing (the check's: the drawing threads add to the same counts
   meanwhile, so they can't be put back after it) */
static void port_sampler_setup_by(DWORD stage, struct port_sampler *s, int kind, int mode)
{
	struct D3DPixelContainer const *texture = (struct D3DPixelContainer const *)port_graphics.textures[stage];
	struct port_level level;
	int cube = kind == 1, volume_texture, flat_as_cube = 0, own = 0;
	DWORD format, faces = cube ? 6 : 1;
	struct port_level_chain const *chain = NULL;
	unsigned long counted = mode >= 0;
	memset(s, 0, sizeof(*s));
	if (!texture || !texture->Data)
		return;
	format = (texture->Format >> 8) & 0xff;
	s->kind = port_texel_kind(format);
	if (s->kind == PORT_TEXEL_NONE)
	{
		port_pixel_counts.formats_unknown += counted;
		port_pixel_unread.formats[format] += counted;
		port_pixel_note("graphics: a texture format the pixel stage does not read yet: counted, read as 0");
		return;
	}
	/* the header's dimensions: 3 a volume (graphics_resources.c's
	   creation, the game's bitmaps of type 1) */
	volume_texture = ((texture->Format >> 4) & 0xf) == 3;
	/* a texture of another kind than the stage's mode reads. A cube map
	   on a stage whose mode reads a flat texture (the whole game draws so,
	   with a program whose combiners take the stage's texel) is read as the
	   flat texture its header describes without the cube bit, which is its
	   first face and that face's levels. A choice: the game's code shows no
	   value for it. The other ways round are choices by the same rule: a
	   flat texture where the mode reads a cube map is every face of it (the
	   faces no bytes apart); a volume where the mode reads a flat texture is
	   its first slice, with each level's first slice; a flat texture where
	   the mode reads a volume is a volume one slice deep (a cube map there:
	   its first face so); a volume where the mode reads a cube map is its
	   first slice on every face (each level's first slice). */
	if (kind != 1 && (texture->Format & PORT_FORMAT_CUBEMAP))
		port_pixel_counts.cube_faces_flat += counted;
	if (cube && volume_texture)
	{
		flat_as_cube = 1;
		port_pixel_counts.volume_as_cube += counted;
	}
	else if (cube && !(texture->Format & PORT_FORMAT_CUBEMAP))
	{
		flat_as_cube = 1;
		port_pixel_counts.flat_as_cube += counted;
	}
	if (kind == 0 && volume_texture)
		port_pixel_counts.volume_as_flat += counted;
	if (kind == 2 && !volume_texture && ((texture->Format >> 8) & 0xff) != PORT_SHADOW_FORMAT)
		port_pixel_counts.flat_as_volume += counted;
	/* the levels of a texture with no size word from its shape's chain (a
	   flat texture read as a volume aside, whose level 0 is cut to one
	   slice below) */
	if (!texture->Size)
	{
		own = port_resource_lookup(texture) != NULL;
		if (mode > 0 && kind != 2)
			chain = port_level_chain_of(texture, cube, own);
	}
	if (chain)
		level = chain->first;
	else if (!port_container_level(texture, 0, 0, &level) || !level.width || !level.height)
		return;
	/* a volume's depth, also where its first slice is read as a flat
	   texture: a swizzled volume's slices are interleaved in its order
	   (port_texel reads slice 0 in it), so its whole bytes are read */
	s->depth = volume_texture ? level.depth : 1;
	s->slice = level.slice;
	/* a depth texture under mode 2 is the shadow compare's flat read, not a
	   volume (port_sample_shadow) */
	if (kind == 2 && format != PORT_SHADOW_FORMAT)
	{
		s->volume = 1;
		s->address_w = D3D__TextureState[stage][D3DTSS_ADDRESSW];
		if (!volume_texture)
			level.size = level.slice;
	}
	if (cube)
	{
		s->cube = 1;
		s->face_bytes = flat_as_cube ? 0 : chain ? chain->face_bytes : port_face_bytes(texture);
		if (!flat_as_cube && s->face_bytes < level.size)
			return;
	}
	/* the data word is a physical address: the device's own memory or
	   the game's (0x61000 up, physical_memory_reserve_game_range), both read at | 0x80000000
	   (the end worked out in 64 bits, so a stray word cannot wrap round) */
	if (texture->Data < 0x61000u || (unsigned long long)texture->Data + level.offset +
		(unsigned long long)(faces - 1) * s->face_bytes + level.size > PORT_VIDEO_PHYSICAL_END)
		return;
	/* a texture the device draws into as well (a render target the game
	   reads back as a texture): with the drawing backend on, its image
	   holds the pixels; the backend reads that image as it is, and the
	   software path brings it to the memory first (graphics_target.c) */
	s->physical = texture->Data + level.offset;
	s->bits = (BYTE const *)port_video_pointer(texture->Data + level.offset);
	s->format = format;
	/* a pair's parts are signed where the stage's colour sign says so (one
	   device format serves the game's bitmap formats 22 and 23,
	   port_format_table) */
	if (s->kind == PORT_TEXEL_PAIR)
		s->kind += (int)(D3D__TextureState[stage][D3DTSS_COLORSIGN] >> 28);
	else
		s->signs = port_sampler_signs(s->kind, D3D__TextureState[stage][D3DTSS_COLORSIGN]);
	s->width = level.width;
	s->height = level.height;
	s->pitch = level.pitch;
	s->bytes = (DWORD)port_format_bits(format) / 8;
	s->size = level.size;
	s->levels = (texture->Format >> 16) & 0xf;
	s->linear = port_format_linear(format);
	/* a depth texture: linear where its header has a size word, as entry
	   9's (render_target_create sets it for a linear surface alone; texture_pack_format
	   gives the format to both kinds); its coordinates are then in texels
	   (the light's vertex constants scale them by the map's 512,
	   shadow_map_fit_window). One level, and the shadow function the stage reads
	   it under */
	if (s->kind == PORT_TEXEL_DEPTH24)
	{
		s->linear = texture->Size != 0;
		s->levels = 1;
		s->shadow_function = D3D__RenderState[D3DRS_SHADOWFUNC];
		port_pixel_counts.shadow_draws += counted;
	}
	s->swizzled = !s->linear && s->kind < PORT_TEXEL_DXT1;
	s->address_u = D3D__TextureState[stage][D3DTSS_ADDRESSU];
	s->address_v = D3D__TextureState[stage][D3DTSS_ADDRESSV];
	/* the map data gives 3 (the anisotropic filter) with an anisotropy of
	   4: each of its reads is the linear one's, and how many a pixel takes
	   at most goes with the sampler (the part headed "the anisotropic
	   filter") */
	s->mag_filter = D3D__TextureState[stage][D3DTSS_MAGFILTER];
	if (s->mag_filter > D3DTEXF_LINEAR)
		s->mag_filter = D3DTEXF_LINEAR;
	s->min_filter = D3D__TextureState[stage][D3DTSS_MINFILTER];
	if (s->min_filter > D3DTEXF_LINEAR)
	{
		if (s->min_filter == PORT_FILTER_SPREAD)
			port_sampler_most_set(s, D3D__TextureState[stage][D3DTSS_MAXANISOTROPY]);
		s->min_filter = D3DTEXF_LINEAR;
	}
	s->border = D3D__TextureState[stage][D3DTSS_BORDERCOLOR];
	if (s->kind == PORT_TEXEL_P8)
	{
		struct D3DPalette const *palette = port_graphics.palettes[stage];
		if (palette && palette->Data >= 0x61000u && (unsigned long long)palette->Data + 1024 <= PORT_VIDEO_PHYSICAL_END)
			s->palette = (DWORD const *)port_video_pointer(palette->Data);
	}
	/* the levels after level 0, for a texture whose format word gives
	   more than one (a linear texture has one): in a texture the device
	   made at the device's own places (graphics_memory.c), in one the game
	   made over its map's pixel data one after the other with nothing
	   between (bitmap_locate_pixel's sum); as far as the memory goes and down
	   to one texel. A cube map's levels lie so within each of its faces
	   (port_face_bytes), so a level starts the same number of bytes after
	   its face's first byte in all six. */
	s->mips[0].width = level.width;
	s->mips[0].height = level.height;
	s->mips[0].pitch = level.pitch;
	s->mips[0].size = level.size;
	s->mips[0].depth = s->depth;
	s->mips[0].slice = level.slice;
	s->mip_levels = 1;
	if (chain && texture->Data + chain->reach <= PORT_VIDEO_PHYSICAL_END)
	{
		if (chain->mip_levels > 1)
			memcpy(&s->mips[1], &chain->mips[1], (chain->mip_levels - 1) * sizeof(s->mips[0]));
		s->mip_levels = chain->mip_levels;
	}
	else if (!texture->Size)
	{
		DWORD after = level.size, i;
		for (i = 1; i < s->levels && i < PORT_SAMPLER_LEVELS; i++)
		{
			struct port_level next;
			DWORD at;
			if (s->mips[i - 1].width == 1 && s->mips[i - 1].height == 1 && s->mips[i - 1].depth <= 1)
				break;
			if (!port_container_level(texture, 0, i, &next) || !next.width || !next.height)
				break;
			at = own ? next.offset - level.offset : after;
			/* a volume's whole level comes before the next */
			after += next.size;
			if ((unsigned long long)texture->Data + level.offset + (unsigned long long)(faces - 1) * s->face_bytes +
				at + next.size > PORT_VIDEO_PHYSICAL_END)
				break;
			if (cube && !flat_as_cube && (unsigned long long)at + next.size > s->face_bytes)
				break;
			s->mips[i].offset = at;
			s->mips[i].width = next.width;
			s->mips[i].height = next.height;
			s->mips[i].pitch = next.pitch;
			s->mips[i].size = next.size;
			s->mips[i].depth = volume_texture ? next.depth : 1;
			s->mips[i].slice = next.slice;
			s->mip_levels = i + 1;
		}
	}
	s->mip_filter = D3D__TextureState[stage][D3DTSS_MIPFILTER];
	s->max_level = D3D__TextureState[stage][D3DTSS_MAXMIPLEVEL];
	/* the level bias: a float's bits in the state's word, as the public
	   description of that state gives it (0 is 0 either way) */
	memcpy(&s->lod_bias, &D3D__TextureState[stage][D3DTSS_MIPMAPLODBIAS], sizeof(float));
	if (!(fabsf(s->lod_bias) < 16.0f))
	{
		s->lod_bias = 0.0f;
		port_pixel_counts.lod_biases_unknown += counted;
	}
	s->mip_reads = s->mip_levels > 1 && s->mip_filter != D3DTEXF_NONE;
	s->on = 1;
}

static void port_sampler_setup(DWORD stage, struct port_sampler *s, int kind)
{
	int mode = port_level_chain_mode < 0 ? port_level_chain_read() : port_level_chain_mode;
	port_sampler_setup_by(stage, s, kind, mode != 0);
	if (mode == 2)
	{
		/* the check: the sampler worked out the old way as well */
		static struct port_sampler old;
		port_sampler_setup_by(stage, &old, kind, -1);
		port_level_chain_checked++;
		if (memcmp(&old, s, sizeof(old)) != 0 && ++port_level_chain_different <= 20)
			fprintf(stderr, "pixel levels check: stage %lu: the levels from the shape's chain differ\n",
				(unsigned long)stage);
		if (!(port_level_chain_checked & (port_level_chain_checked - 1)) || !(port_level_chain_checked & 0xfffff))
			fprintf(stderr, "pixel levels check: %lu samplers compared, %lu different\n", port_level_chain_checked,
				port_level_chain_different);
	}
}

/* one level of a sampler's texture as a sampler of its own (the level
   table left out: nothing that reads a texel needs it) */
static void port_sampler_level_of(struct port_sampler const *sampler, DWORD level, struct port_sampler *out)
{
	memcpy(out, sampler, offsetof(struct port_sampler, mips));
	if (level && level < sampler->mip_levels)
	{
		out->bits += sampler->mips[level].offset;
		out->width = sampler->mips[level].width;
		out->height = sampler->mips[level].height;
		out->pitch = sampler->mips[level].pitch;
		out->size = sampler->mips[level].size;
		out->depth = sampler->mips[level].depth;
		out->slice = sampler->mips[level].slice;
	}
}

/* a compressed block's 16 texels at once, port_block_texel's steps for
   each (its colours and alphas worked out once for the block, by the same
   sums), row by row: the same numbers */
static void port_block_texels(struct port_sampler const *s, DWORD bx, DWORD by, float out[16][4])
{
	DWORD block_bytes = s->kind == PORT_TEXEL_DXT1 ? 8 : 16;
	BYTE const *block = s->bits + by * s->pitch + bx * block_bytes;
	BYTE const *colors = s->kind == PORT_TEXEL_DXT1 ? block : block + 8;
	unsigned c0 = colors[0] | (colors[1] << 8), c1 = colors[2] | (colors[3] << 8);
	unsigned a[3], b[3], rgb[4][3], alphas[8], i, t;
	unsigned long long bits = 0;
	port_565(c0, a);
	port_565(c1, b);
	for (t = 0; t < 4; t++)
		for (i = 0; i < 3; i++)
		{
			if (t == 0)
				rgb[t][i] = a[i];
			else if (t == 1)
				rgb[t][i] = b[i];
			else if (s->kind != PORT_TEXEL_DXT1 || c0 > c1)
				rgb[t][i] = t == 2 ? (2 * a[i] + b[i]) / 3 : (a[i] + 2 * b[i]) / 3;
			else
				rgb[t][i] = t == 2 ? (a[i] + b[i]) / 2 : 0;
		}
	if (s->kind == PORT_TEXEL_DXT5)
	{
		unsigned a0 = block[0], a1 = block[1], code;
		for (i = 0; i < 6; i++)
			bits |= (unsigned long long)block[2 + i] << (8 * i);
		for (code = 0; code < 8; code++)
		{
			if (code == 0)
				alphas[code] = a0;
			else if (code == 1)
				alphas[code] = a1;
			else if (a0 > a1)
				alphas[code] = ((8 - code) * a0 + (code - 1) * a1) / 7;
			else if (code == 6)
				alphas[code] = 0;
			else if (code == 7)
				alphas[code] = 255;
			else
				alphas[code] = ((6 - code) * a0 + (code - 1) * a1) / 5;
		}
	}
	for (t = 0; t < 16; t++)
	{
		unsigned x = t & 3, y = t >> 2, index = (colors[4 + y] >> (2 * x)) & 3, alpha = 255;
		if (s->kind == PORT_TEXEL_DXT1 && c0 <= c1 && index == 3)
			alpha = 0;
		else if (s->kind == PORT_TEXEL_DXT3)
			alpha = ((block[y * 2 + x / 2] >> (4 * (x & 1))) & 15) * 17;
		else if (s->kind == PORT_TEXEL_DXT5)
			alpha = alphas[(unsigned)(bits >> (3 * (y * 4 + x))) & 7];
		out[t][0] = port_over_255[rgb[index][0] & 255];
		out[t][1] = port_over_255[rgb[index][1] & 255];
		out[t][2] = port_over_255[rgb[index][2] & 255];
		out[t][3] = port_over_255[alpha & 255];
	}
}

/* HALO2_PORT_PIXEL_DECODE=0: a compressed level decoded a texel at a time
   (port_block_texel), and no level straight to bytes (port_sampler_bytes);
   else a block at a time, and to bytes where that is asked for; check, both */
static int port_decode_blocks(void)
{
	static int value = -1;
	if (value < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_DECODE");
		value = asked && !strcmp(asked, "0") ? 0 : asked && !strcmp(asked, "check") ? 2 : 1;
	}
	return value;
}

void port_sampler_decode(struct port_sampler const *sampler, DWORD level, DWORD face, float *out)
{
	struct port_sampler s;
	DWORD x, y;
	port_sampler_level_of(sampler, level, &s);
	if (s.volume)
	{
		/* a volume's slice face of the level */
		for (y = 0; y < s.height; y++)
			for (x = 0; x < s.width; x++, out += 4)
				port_texel3(&s, x, y, face, out);
		return;
	}
	s.bits += (size_t)face * s.face_bytes;
	if (s.kind >= PORT_TEXEL_DXT1 && s.kind <= PORT_TEXEL_DXT5 && !s.signs && port_decode_blocks())
	{
		/* each block once, its texels inside the level put in their places
		   (the rows of WIDTH texels, as below) */
		float texels[16][4];
		DWORD bx, by, i, j;
		for (by = 0; by < (s.height + 3) / 4; by++)
			for (bx = 0; bx < (s.width + 3) / 4; bx++)
			{
				port_block_texels(&s, bx, by, texels);
				for (j = 0; j < 4 && by * 4 + j < s.height; j++)
					for (i = 0; i < 4 && bx * 4 + i < s.width; i++)
						memcpy(out + 4 * ((size_t)(by * 4 + j) * s.width + bx * 4 + i), texels[j * 4 + i],
							sizeof(texels[0]));
			}
		return;
	}
	for (y = 0; y < s.height; y++)
		for (x = 0; x < s.width; x++, out += 4)
			port_texel(&s, x, y, out);
}

/* Four colour words in the order the image takes them. */
static inline __attribute__((always_inline)) __m128i port_bytes_red_first(__m128i v)
{
	__m128i const low = _mm_set1_epi32(0xff);
	return _mm_or_si128(_mm_and_si128(v, _mm_set1_epi32((int)0xff00ff00u)),
		_mm_or_si128(_mm_and_si128(_mm_srli_epi32(v, 16), low), _mm_slli_epi32(_mm_and_si128(v, low), 16)));
}

/* A compressed block's sixteen words, blue first for the eight-pixel
   reads, red first for the image. */
static inline __attribute__((always_inline)) void port_wide_block_texels(uint32_t texels[16], BYTE const *block,
	int kind, int red_first);

/* a compressed level as bytes, red first */
static inline __attribute__((always_inline)) void port_block_bytes(struct port_sampler const *s, int kind, uint32_t *out)
{
	DWORD const block_bytes = kind == PORT_TEXEL_DXT1 ? 8 : 16;
	DWORD x, y, j;
	for (y = 0; y < s->height; y += 4)
	{
		BYTE const *block = s->bits + (size_t)(y / 4) * s->pitch;
		for (x = 0; x < s->width; x += 4, block += block_bytes)
		{
			uint32_t __attribute__((aligned(16))) texels[16];
			port_wide_block_texels(texels, block, kind, 0);
			for (j = 0; j < 4 && y + j < s->height; j++)
			{
				uint32_t *to = out + (size_t)(y + j) * s->width + x;
				__m128i v = _mm_load_si128((__m128i const *)(void const *)(texels + 4 * j));
				v = port_bytes_red_first(v);
				if (x + 4 <= s->width)
					_mm_storeu_si128((__m128i *)(void *)to, v);
				else
				{
					_mm_store_si128((__m128i *)(void *)(texels + 4 * j), v);
					memcpy(to, texels + 4 * j, (s->width - x) * sizeof(*to));
				}
			}
		}
	}
}

/* a level's face as port_sampler_decode gives it, but as whole numbers: a
   byte for each channel, red first, that is the channel's value times the
   steps its format has (15, 31, 63 or 255; an alpha the format has not is 255).
   0, with nothing written, for what has no such numbers (a volume, a depth,
   a pair of signed bytes, any texture under a colour sign), for a level too
   wide, and with HALO2_PORT_PIXEL_DECODE=0. The Vulkan backend fills its
   images with it: a new screen's textures are all made at its first frame, on
   the game's own thread, and a texel through four floats takes many times as
   long (host/decode_test.c holds the two together) */
#define PORT_DECODE_WIDEST 4096
int port_sampler_decode_bytes(struct port_sampler const *sampler, DWORD level, DWORD face, uint32_t *out)
{
	static DWORD across[PORT_DECODE_WIDEST];
	struct port_sampler s;
	DWORD x, y;
	port_sampler_level_of(sampler, level, &s);
	if (!port_decode_blocks() || s.volume || s.signs || s.width > PORT_DECODE_WIDEST || s.kind == PORT_TEXEL_NONE ||
		(s.kind >= PORT_TEXEL_DEPTH24 && s.kind < PORT_TEXEL_DXT1))
		return 0;
	s.bits += (size_t)face * s.face_bytes;
	if (s.kind >= PORT_TEXEL_DXT1)
	{
		if (s.kind == PORT_TEXEL_DXT1)
			port_block_bytes(&s, PORT_TEXEL_DXT1, out);
		else if (s.kind == PORT_TEXEL_DXT3)
			port_block_bytes(&s, PORT_TEXEL_DXT3, out);
		else
			port_block_bytes(&s, PORT_TEXEL_DXT5, out);
		return 1;
	}
	/* a texel's place in a swizzled level is its column's bits and its row's
	   beside each other, so each is worked out once */
	for (x = 0; x < s.width; x++)
		across[x] = (!s.swizzled ? x : s.depth > 1 ? port_swizzle3(x, 0, 0, s.width, s.height, s.depth) :
			port_swizzle(x, 0, s.width, s.height)) * s.bytes;
	for (y = 0; y < s.height; y++, out += s.width)
	{
		BYTE const *row = s.bits + (size_t)(!s.swizzled ? y * s.pitch : (s.depth > 1 ?
			port_swizzle3(0, y, 0, s.width, s.height, s.depth) : port_swizzle(0, y, s.width, s.height)) * s.bytes);
#define PORT_DECODE_ROW(TYPE, TEXEL) \
		for (x = 0; x < s.width; x++) \
		{ \
			TYPE part; \
			uint32_t v; \
			memcpy(&part, row + across[x], sizeof(part)); \
			v = part; \
			out[x] = (TEXEL); \
		}
		switch (s.kind)
		{
		case PORT_TEXEL_ARGB8888:
			PORT_DECODE_ROW(uint32_t, (v & 0xff00ff00u) | ((v >> 16) & 0xff) | ((v & 0xff) << 16))
			break;
		case PORT_TEXEL_XRGB8888:
			PORT_DECODE_ROW(uint32_t, 0xff000000u | (v & 0xff00u) | ((v >> 16) & 0xff) | ((v & 0xff) << 16))
			break;
		case PORT_TEXEL_ARGB4444:
			PORT_DECODE_ROW(uint16_t, ((v >> 8) & 15) | ((v & 0xf0) << 4) | ((v & 15) << 16) | ((v >> 12) << 24))
			break;
		case PORT_TEXEL_ARGB1555:
			PORT_DECODE_ROW(uint16_t, ((v >> 10) & 31) | ((v & 0x3e0) << 3) | ((v & 31) << 16) |
				(v & 0x8000 ? 0xff000000u : 0))
			break;
		case PORT_TEXEL_XRGB1555:
			PORT_DECODE_ROW(uint16_t, ((v >> 10) & 31) | ((v & 0x3e0) << 3) | ((v & 31) << 16) | 0xff000000u)
			break;
		case PORT_TEXEL_RGB565:
			PORT_DECODE_ROW(uint16_t, (v >> 11) | ((v & 0x7e0) << 3) | ((v & 31) << 16) | 0xff000000u)
			break;
		case PORT_TEXEL_Y8:
			PORT_DECODE_ROW(uint8_t, v * 0x010101u | 0xff000000u)
			break;
		case PORT_TEXEL_AY8:
			PORT_DECODE_ROW(uint8_t, v * 0x01010101u)
			break;
		case PORT_TEXEL_A8:
			PORT_DECODE_ROW(uint8_t, v << 24 | 0xffffffu)
			break;
		case PORT_TEXEL_A8Y8:
			PORT_DECODE_ROW(uint16_t, (v & 0xff) * 0x010101u | (v & 0xff00u) << 16)
			break;
		default:   /* PORT_TEXEL_P8 */
			if (s.palette)
			{
				PORT_DECODE_ROW(uint8_t, (s.palette[v] & 0xff00ff00u) | ((s.palette[v] >> 16) & 0xff) |
					((s.palette[v] & 0xff) << 16))
			}
			else
				memset(out, 0, s.width * sizeof(*out));
			break;
		}
#undef PORT_DECODE_ROW
	}
	return 1;
}

/* ---- a cube map's faces, and the level of detail of the reads whose
   place is worked out at the pixel: graphics_lod.h's steps as
   single-precision C arithmetic, each kept as written (no multiply joined
   with an add: the shader's NoContraction decoration is the same rule) ---- */

#pragma STDC FP_CONTRACT OFF
#define LOD_T float
#define LOD_B int
#define LOD_PARAM
#define LOD_ARG
#define LOD_FN(name) port_lodc_##name
#define LOD_CONST(x) (x)
#define LOD_ADD(a, b) ((a) + (b))
#define LOD_SUB(a, b) ((a) - (b))
#define LOD_MUL(a, b) ((a) * (b))
#define LOD_OVER(a) (1.0f / (a))
#define LOD_NEG(a) (-(a))
#define LOD_ABS(a) fabsf(a)
#define LOD_GT(a, b) ((a) > (b))
#define LOD_GE(a, b) ((a) >= (b))
#define LOD_AND(a, b) ((a) && (b))
#define LOD_SEL(condition, a, b) ((condition) ? (a) : (b))
#include "graphics_lod.h"
#pragma STDC FP_CONTRACT DEFAULT

/* the counts of the texture kinds read as another kind and of the volume
   reads, for the tests: flat as a cube map, a volume as flat, flat as a
   volume, pixels read from a volume, a volume as a cube map, and the draws
   and pixels that read a depth texture through the shadow compare */
void port_pixel_kind_counts(unsigned long counts[7])
{
	counts[0] = port_pixel_counts.flat_as_cube;
	counts[1] = port_pixel_counts.volume_as_flat;
	counts[2] = port_pixel_counts.flat_as_volume;
	counts[3] = port_pixel_counts.volume_lookups;
	counts[4] = port_pixel_counts.volume_as_cube;
	counts[5] = port_pixel_counts.shadow_draws;
	counts[6] = port_pixel_counts.shadow_lookups;
}

int port_pixel_mode_looks_up(DWORD mode)
{
	return mode == 3 || mode == 9 || mode == 11 || mode == 12;
}

DWORD port_pixel_lookup_needs(DWORD const modes[PORT_TEXTURE_STAGES], DWORD reads)
{
	DWORD needs = 0, stage;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		if (!(reads & (1u << stage)))
			continue;
		switch (modes[stage])
		{
		case 3: needs |= 1u << stage; break;
		case 9: needs |= 6u; break;
		case 11: case 12: needs |= 14u; break;
		default: break;
		}
	}
	return needs;
}

/* ---- the draw's state ---- */

/* the device's near and far clip planes as the depth test reads them
   (port_pixel_begin below: depth_range_apply_parameters sets them); 1 when they are a
   pair it takes (the far one past the near one, the near one not below 0),
   0 when it keeps its own (no near plane, the largest depth word as the
   far one). A call of its own so that the cull at the assembly
   (graphics_raster.c, port_assemble) knows the near plane a draw on w will
   be cut at from the same reads and the same test. */
int port_pixel_clip_planes(float *near_plane, float *far_plane)
{
	if (!port_graphics.device)
		return 0;
	memcpy(near_plane, (unsigned char const *)port_graphics.device + PORT_DEVICE_CLIP_NEAR, sizeof(float));
	memcpy(far_plane, (unsigned char const *)port_graphics.device + PORT_DEVICE_CLIP_FAR, sizeof(float));
	return *far_plane > *near_plane && *near_plane >= 0.0f;
}

/* whether a stage's mode reads a texel (0 none, 4 the coordinates
   themselves, 17 a dot product alone) */
static int port_pixel_mode_reads(DWORD mode)
{
	return (mode >= 1 && mode <= 3) || mode == 6 || mode == 9 || mode == 11 || mode == 12;
}

int port_pixel_begin(struct port_pixel_state *state)
{
	DWORD stage;
	memset(state, 0, sizeof(*state));
	state->counts = &port_pixel_counts;
	state->blend = D3D__RenderState[D3DRS_ALPHABLENDENABLE] != 0;
	state->source_factor = D3D__RenderState[D3DRS_SRCBLEND];
	state->destination_factor = D3D__RenderState[D3DRS_DESTBLEND];
	state->operation = D3D__RenderState[D3DRS_BLENDOP];
	state->blend_color = D3D__RenderState[D3DRS_BLENDCOLOR];
	state->alpha_test = D3D__RenderState[D3DRS_ALPHATESTENABLE] != 0;
	state->alpha_function = D3D__RenderState[D3DRS_ALPHAFUNC];
	state->alpha_reference = D3D__RenderState[D3DRS_ALPHAREF] & 0xff;
	state->program = port_graphics.has_pixel_shader_program;
	if (state->program)
	{
		state->definition = port_graphics.pixel_shader_program;
		state->final_constants[0] = port_graphics.final_constants[0];
		state->final_constants[1] = port_graphics.final_constants[1];
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		{
			DWORD mode = (state->definition.PSTextureModes >> (5 * stage)) & 31;
			int known = 1;
			state->texture_modes[stage] = mode;
			/* the mapping of the texel a dot-product mode reads: 4 bits a
			   stage from stage 1 (light_transfer_set_section_offsets's 0x11: stages 1 and 2);
			   the stage it reads: stage 2's choice in bits 16 to 19 and
			   stage 3's in bits 20 to 23 of PSInputTexture, stage 1 always
			   stage 0 */
			state->dot_mappings[stage] = stage ? (state->definition.PSDotMapping >> (4 * (stage - 1))) & 7 : 0;
			state->input_textures[stage] = stage == 2 ? (state->definition.PSInputTexture >> 16) & 15 :
				stage == 3 ? (state->definition.PSInputTexture >> 20) & 15 : 0;
			if (state->input_textures[stage] >= stage)
				state->input_textures[stage] = 0;
			switch (mode)
			{
			case 0: case 4:
				break;
			case 1:
				port_sampler_setup(stage, &state->samplers[stage], 0);
				break;
			case 2:
				/* a volume at the stage's three coordinates: the public
				   descriptions of the graphics unit's texture modes give 2
				   for it, between the flat texture's 1 and the cube map's 3 */
				port_sampler_setup(stage, &state->samplers[stage], 2);
				break;
			case 3:
				port_sampler_setup(stage, &state->samplers[stage], 1);
				break;
			case 6:
				/* a flat texture at the stage's own place moved by what an
				   earlier stage read (the part headed "the water") */
				known = stage >= 1;
				if (known)
					port_sampler_setup(stage, &state->samplers[stage], 0);
				break;
			case 17:
				/* a dot product alone: stages 1 and 2 */
				known = stage == 1 || stage == 2;
				break;
			case 9:
				/* a flat texture at two dot products: stage 2 after a dot
				   product on stage 1 (light_transfer_set_section_offsets's 0x2621) */
				known = stage == 2 && state->texture_modes[1] == 17;
				if (known)
					port_sampler_setup(stage, &state->samplers[stage], 0);
				break;
			case 11:
				/* a cube map at three dot products: stage 2, between a dot
				   product on stage 1 and stage 3's */
				known = stage == 2 && state->texture_modes[1] == 17;
				if (known)
					port_sampler_setup(stage, &state->samplers[stage], 1);
				break;
			case 12:
				/* a cube map at the reflection of the eye: stage 3 after
				   dot products on stages 1 and 2 */
				known = stage == 3 && state->texture_modes[1] == 17 &&
					(state->texture_modes[2] == 17 || state->texture_modes[2] == 11);
				if (known)
					port_sampler_setup(stage, &state->samplers[stage], 1);
				break;
			default:
				known = 0;
				break;
			}
			if (!known)
			{
				port_pixel_unread.modes[mode]++;
				state->texture_modes[stage] = 0;
				port_pixel_counts.texture_modes_unknown++;
				port_pixel_note("graphics: a pixel program's texture mode the pixel stage does not run yet: "
					"counted, read as 0");
			}
		}
		/* the fog register (3) as an input of a general stage's halves or
		   of the final combiner, with fog on (the game turns it on at
		   start-up, render_device.cpp, and sets no fog table mode, range
		   or density anywhere: the factor is the vertex program's own fog
		   output): the register's alpha is then that factor weighed across
		   the triangle, kept within 0 to 1; counted */
		if (D3D__RenderState[D3DRS_FOGENABLE])
		{
			DWORD count = state->definition.PSCombinerCount & 0xff, i, shift;
			int fog = 0;
			for (i = 0; i < count && i < 8; i++)
				for (shift = 0; shift < 32; shift += 8)
					if (((state->definition.PSRGBInputs[i] >> shift) & 15) == 3 ||
						((state->definition.PSAlphaInputs[i] >> shift) & 15) == 3)
						fog = 1;
			for (shift = 0; shift < 32; shift += 8)
				if (((state->definition.PSFinalCombinerInputsABCD >> shift) & 15) == 3 ||
					(shift && ((state->definition.PSFinalCombinerInputsEFG >> shift) & 15) == 3))
					fog = 1;
			if (fog)
			{
				state->fog = 1;
				port_pixel_counts.fog_reads++;
			}
		}
		/* stage 2's cube map at three dot products needs stage 3's */
		if (state->texture_modes[2] == 11 && state->texture_modes[3] != 12 && state->texture_modes[3] != 17)
		{
			state->texture_modes[2] = 0;
			port_pixel_counts.texture_modes_unknown++;
			port_pixel_unread.modes[11]++;
		}
	}
	/* a stage's alpha kill (D3DTSS_ALPHAKILL 4): a pixel whose texel's
	   alpha is 0 is left out, whatever the mode the stage reads it by: 0 as
	   the byte nearest to it, after the filter, so half a step of a byte
	   either way (public tests on the console's hardware draw every texel
	   but the byte 0, and leave out the filtered ones nearest to it). The
	   game's draws with it on that write no colour (the light passes'
	   casters into the shadow map) have no alpha test of their own, so
	   theirs is the test: one combiner whose alpha is the texel's, kept
	   above 0, which every form of the stage runs. The others go through
	   port_pixel_shade, which answers 0 for the pixel */
	if (state->program)
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if (D3D__TextureState[stage][D3DTSS_ALPHAKILL] == 4 && state->samplers[stage].on &&
				port_pixel_mode_reads(state->texture_modes[stage]))
				state->kill |= 1u << stage;
	if (state->kill && !(state->kill & (state->kill - 1)) && !state->alpha_test && !D3D__RenderState[D3DRS_COLORWRITEENABLE])
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if (state->kill & (1u << stage))
			{
				state->definition.PSCombinerCount = (state->definition.PSCombinerCount & ~0xffu) | 1;
				state->definition.PSRGBInputs[0] = state->definition.PSAlphaInputs[0] = 0;
				state->definition.PSRGBOutputs[0] = state->definition.PSAlphaOutputs[0] = 0;
				state->definition.PSFinalCombinerInputsABCD = 0;
				state->definition.PSFinalCombinerInputsEFG = (0x10 | (8 + stage)) << 8;
				state->fog = 0;
				state->alpha_test = 1;
				state->alpha_function = D3DCMP_GREATER;
				state->alpha_reference = 0;
				state->kill = 0;
				break;
			}
	if (state->blend && state->operation != 0x8006 && state->operation != 0x8007 && state->operation != 0x8008 &&
		state->operation != 0x800a && state->operation != 0x800b)
		port_pixel_note("graphics: a blend operation the pixel stage does not know: taken as adding");
	/* the depth test: D3DRS_ZENABLE 1 tests the window z, 2 (what the
	   game sets for its 3D draws: function_043a40, function_02b400,
	   light_transfer_set_section_offsets) tests w. The game scales its projection so w is
	   in 24-bit depth units: depth_range_apply_parameters sets the far clip plane to
	   16777215 and the near one to near over far times 16777215, so w at
	   the far plane is the largest depth word; the word holds w as it is.
	   On a depth target the device can read (the 0x2a format, 24 bits of
	   depth above the stencil byte). The stencil test works on that byte:
	   the reference and the byte go through D3DRS_STENCILMASK and are
	   compared (the reference on the left: render_state_set_stencil_mode's modes 3 and 4
	   ask for a byte equal or not equal to 0 under the mask), and one of
	   three operations follows (render_state_set_stencil_mode: keep, or replace with the
	   reference), within D3DRS_STENCILWRITEMASK */
	if (D3D__RenderState[D3DRS_ZENABLE] == 1 || D3D__RenderState[D3DRS_ZENABLE] == 2 ||
		D3D__RenderState[D3DRS_STENCILENABLE])
	{
		struct port_target depth;
		if (port_graphics.depth_target &&
			port_depth_describe((struct D3DPixelContainer const *)port_graphics.depth_target, &depth))
		{
			state->depth_bits = depth.bits;
			state->depth_physical = depth.physical;
			state->depth_pitch = depth.pitch;
			state->depth_width = depth.width;
			state->depth_height = depth.height;
			if (D3D__RenderState[D3DRS_ZENABLE] == 1 || D3D__RenderState[D3DRS_ZENABLE] == 2)
			{
				state->depth = (int)D3D__RenderState[D3DRS_ZENABLE];
				state->depth_function = D3D__RenderState[D3DRS_ZFUNC];
				state->writes_depth = D3D__RenderState[D3DRS_ZWRITEENABLE] != 0;
				state->depth_near = 0.0f;
				state->depth_near_test = 0.0f;
				state->depth_far = 16777215.0f;
				{
					float near_plane, far_plane;
					/* (the planes read by port_pixel_clip_planes, which the
					   cull at the assembly asks too) */
					if (port_pixel_clip_planes(&near_plane, &far_plane))
					{
						state->depth_near = near_plane;
						state->depth_far = far_plane;
						/* with the clamp set (D3DRS_DEPTHCLIPCONTROL 0x10) a pixel past
						   the far plane is held at the end, not left out: the
						   sky's model (render_model_draw_with_nodes) lies far past it */
						if (state->depth == 2 && !port_depth_culled())
							state->depth_far = 3.0e38f;
						/* the triangles are cut at the near plane before
						   they are drawn (port_clip_near), so no pixel of
						   theirs lies before it; but a pixel's own w, from
						   the triangle's plane, can come out a last bit
						   before it right at the cut, and not the same bit
						   in both paths. The pixels are tested against a
						   plane a 1024th nearer, which none of them reaches
						   either way (the far plane, where nothing is cut,
						   is tested as it is) */
						state->depth_near_test = near_plane - near_plane * (1.0f / 1024.0f);
					}
				}
				/* the depth offset. The light passes that draw the casters
				   into the shadow map turn it on with the depth test on z
				   (shadow_map_states_begin: D3DRS_SOLIDOFFSETENABLE 1, the offset
				   550.0 and the slope 2.0, both floats in the state's word)
				   and off after them (shadow_map_states_end). Each triangle's
				   depth moves by the offset plus the slope times the largest
				   change of its depth across one pixel, in the depth word's
				   steps, before it is tested and written: the casters'
				   depths lie a little further from the light than the
				   surfaces themselves, so a surface that reads the map is
				   not in its own shadow. With the depth test on w the pass
				   that draws what is laid on a surface sets it
				   (decal_layer_set_render_state: for every mode but 6 the depth test on
				   w, less or equal, not written, and the offset on at
				   -200.0 with the slope 0.0): a mark lies in its surface's
				   own plane, its depth worked out from other triangles
				   than the surface's and so a last bit apart from it at
				   every other pixel, and the offset brings it 200 steps of
				   the depth word nearer, before the surface everywhere.
				   There the depth word is the pixel's w, and the offset is
				   added to that w as it is tested and written
				   (graphics_raster.c's loops and the backend's shader, the
				   depth clip planes tested on the pixel's own w); the
				   slope is not read on w, where the game sets none */
				if ((state->depth == 1 || state->depth == 2) && D3D__RenderState[D3DRS_SOLIDOFFSETENABLE])
				{
					float units, slope;
					memcpy(&units, &D3D__RenderState[D3DRS_POLYGONOFFSETZOFFSET], sizeof(units));
					memcpy(&slope, &D3D__RenderState[D3DRS_POLYGONOFFSETZSLOPESCALE], sizeof(slope));
					if (isfinite(units) && isfinite(slope))
					{
						state->depth_offset = 1;
						state->depth_offset_units = units;
						state->depth_offset_slope = slope;
					}
				}
			}
			if (D3D__RenderState[D3DRS_STENCILENABLE])
			{
				state->stencil = 1;
				state->stencil_function = D3D__RenderState[D3DRS_STENCILFUNC];
				state->stencil_reference = D3D__RenderState[D3DRS_STENCILREF] & 0xff;
				state->stencil_mask = D3D__RenderState[D3DRS_STENCILMASK] & 0xff;
				state->stencil_write_mask = D3D__RenderState[D3DRS_STENCILWRITEMASK] & 0xff;
				state->stencil_fail = D3D__RenderState[D3DRS_STENCILFAIL];
				state->stencil_depth_fail = D3D__RenderState[D3DRS_STENCILZFAIL];
				state->stencil_pass = D3D__RenderState[D3DRS_STENCILPASS];
				state->stencil_late = (state->alpha_test || state->kill) && (state->stencil_fail != D3DSTENCILOP_KEEP ||
					state->stencil_depth_fail != D3DSTENCILOP_KEEP);
				port_pixel_counts.stencil_draws++;
			}
		}
	}
	state->on = state->program || state->blend || state->alpha_test || state->depth || state->stencil;
	return state->on;
}

int port_pixel_begin_ahead(struct port_pixel_state *state)
{
	struct port_pixel_counts const counts = port_pixel_counts;
	struct port_pixel_unread const unread = port_pixel_unread;
	int on;
	port_pixel_ahead = 1;
	on = port_pixel_begin(state);
	port_pixel_ahead = 0;
	port_pixel_counts = counts;
	port_pixel_unread = unread;
	return on;
}



/* ---- the pixel program: the register combiners ---- */

/* the registers a program reads and writes, four parts each (red, green,
   blue, alpha); the numbers are the input bytes' low four bits */
enum
{
	PORT_REG_ZERO = 0, PORT_REG_C0 = 1, PORT_REG_C1 = 2, PORT_REG_FOG = 3, PORT_REG_V0 = 4, PORT_REG_V1 = 5,
	PORT_REG_T0 = 8, PORT_REG_R0 = 12, PORT_REG_R1 = 13, PORT_REG_V1R0 = 14, PORT_REG_EF = 15
};

/* below LOW gives LOW, else above HIGH gives HIGH, else the value (a
   not-a-number stays as it is). Two steps, each a single minimum or
   maximum on the host (HIGH where it is below the value, else the value;
   then LOW where it is above that): right for every input, not-a-number
   and either zero included, as long as LOW is at or below HIGH, as every
   caller passes it */
static inline __attribute__((always_inline)) float port_clamp(float value, float low, float high)
{
	float kept = high < value ? high : value;
	return low > kept ? low : kept;
}

/* an input's mapping (the input byte's bits 5 to 7) */
static inline __attribute__((always_inline)) float port_map(float value, unsigned mapping)
{
	switch (mapping & 7)
	{
	case 0: return port_clamp(value, 0.0f, 1.0f);                  /* unsigned */
	case 1: return 1.0f - port_clamp(value, 0.0f, 1.0f);           /* unsigned, inverted */
	case 2: return 2.0f * port_clamp(value, 0.0f, 1.0f) - 1.0f;    /* expanded */
	case 3: return -2.0f * port_clamp(value, 0.0f, 1.0f) + 1.0f;   /* expanded, negated */
	case 4: return port_clamp(value, 0.0f, 1.0f) - 0.5f;           /* half bias */
	case 5: return -port_clamp(value, 0.0f, 1.0f) + 0.5f;          /* half bias, negated */
	case 6: return value;                                           /* signed */
	default: return -value;                                         /* signed, negated */
	}
}

/* one input byte, for the colour part (three values: the register's
   colour, or its alpha three times when bit 4 is set) or the alpha part
   (one value: the alpha, or the blue when bit 4 is clear) */
static inline __attribute__((always_inline)) void port_input(float const registers[16][4], unsigned byte,
	int alpha_portion, float out[3])
{
	unsigned reg = byte & 15, use_alpha = (byte >> 4) & 1, mapping = (byte >> 5) & 7;
	int i;
	if (alpha_portion)
	{
		out[0] = port_map(registers[reg][use_alpha ? 3 : 2], mapping);
		return;
	}
	for (i = 0; i < 3; i++)
		out[i] = port_map(registers[reg][use_alpha ? 3 : i], mapping);
}

/* an output's scale and bias (the output word's bits 15 to 17): 1 bias,
   2 shift left 1, 3 bias and shift left 1, 4 shift left 2, 6 shift right
   1, the others none. As a bias taken off and a factor, with no branch
   (taking off 0 and multiplying by 1 leave a value as it is) */
static const float port_scale_bias[8] = { 0.0f, 0.5f, 0.0f, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f };
static const float port_scale_factor[8] = { 1.0f, 1.0f, 2.0f, 2.0f, 4.0f, 1.0f, 0.5f, 1.0f };

static inline __attribute__((always_inline)) float port_scale(float value, unsigned mapping)
{
	return (value - port_scale_bias[mapping & 7]) * port_scale_factor[mapping & 7];
}

/* one general combiner stage's half (colour or alpha): the inputs word,
   the outputs word; the results kept in OUT for port_combiner_write (the
   stage reads every register as it was before the stage: both halves are
   worked out first, then written in the order the stage writes them) */
struct port_half_out
{
	float ab[3], cd[3], sum[3];
	unsigned ab_out, cd_out, sum_out;
	DWORD outputs;
	int alpha_portion;
};

static void port_combiner_half(float const registers[16][4], DWORD inputs, DWORD outputs, int alpha_portion,
	int mux_msb, struct port_half_out *out)
{
	int n = alpha_portion ? 1 : 3, i;
	float a[3], b[3], c[3], d[3];
	float *ab = out->ab, *cd = out->cd, *sum = out->sum;
	unsigned mapping = (outputs >> 15) & 7;
	int ab_dot = !alpha_portion && (outputs & 0x2000), cd_dot = !alpha_portion && (outputs & 0x1000);
	int mux = (outputs & 0x4000) != 0;
	out->ab_out = (outputs >> 4) & 15;
	out->cd_out = outputs & 15;
	out->sum_out = (outputs >> 8) & 15;
	out->outputs = outputs;
	out->alpha_portion = alpha_portion;
	/* only what an output keeps is worked out: a product no output and no
	   sum takes, a sum no output takes and a half with every output
	   discarded are left out */
	int need_ab = out->ab_out || out->sum_out, need_cd = out->cd_out || out->sum_out;
	if (need_ab)
	{
		port_input(registers, (inputs >> 24) & 0xff, alpha_portion, a);
		port_input(registers, (inputs >> 16) & 0xff, alpha_portion, b);
		if (ab_dot)
			ab[0] = ab[1] = ab[2] = a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
		else
			for (i = 0; i < n; i++)
				ab[i] = a[i] * b[i];
	}
	if (need_cd)
	{
		port_input(registers, (inputs >> 8) & 0xff, alpha_portion, c);
		port_input(registers, inputs & 0xff, alpha_portion, d);
		if (cd_dot)
			cd[0] = cd[1] = cd[2] = c[0] * d[0] + c[1] * d[1] + c[2] * d[2];
		else
			for (i = 0; i < n; i++)
				cd[i] = c[i] * d[i];
	}
	for (i = 0; i < n; i++)
	{
		if (out->sum_out)
		{
			if (mux)
			{
				/* R0's alpha chooses: its top bit (mux_msb) or its low bit */
				unsigned r0a = (unsigned)lrintf(port_clamp(registers[PORT_REG_R0][3], 0.0f, 1.0f) * 255.0f);
				int choose_cd = mux_msb ? (r0a & 0x80) != 0 : (r0a & 1) != 0;
				sum[i] = choose_cd ? cd[i] : ab[i];
			}
			else
				sum[i] = ab[i] + cd[i];
			sum[i] = port_clamp(port_scale(sum[i], mapping), -1.0f, 1.0f);
		}
		if (need_ab)
			ab[i] = port_clamp(port_scale(ab[i], mapping), -1.0f, 1.0f);
		if (need_cd)
			cd[i] = port_clamp(port_scale(cd[i], mapping), -1.0f, 1.0f);
	}
}

/* the colour half on four-wide vectors (the colour's three parts in the
   first three; the fourth is worked out and never kept). Each part goes
   through the same single-precision steps in the same order as
   port_combiner_half's (no step joins two, none is reordered), so the
   values are the same */
/* port_clamp on each part, in its two steps (each a choice by one
   comparison, which the compiler can make one packed minimum or maximum
   where the host has them; plain vector code, so no instruction set is
   asked for) */
static inline __attribute__((always_inline)) port_vec port_vclamp(port_vec v, float low, float high)
{
	port_vec lo = port_vsplat(low), hi = port_vsplat(high), kept;
	port_ivec take = hi < v;
	kept = (port_vec)((take & (port_ivec)hi) | (~take & (port_ivec)v));
	take = lo > kept;
	return (port_vec)((take & (port_ivec)lo) | (~take & (port_ivec)kept));
}

static inline __attribute__((always_inline)) port_vec port_vmap(port_vec value, unsigned mapping)
{
	switch (mapping & 7)
	{
	case 0: return port_vclamp(value, 0.0f, 1.0f);
	case 1: return port_vsplat(1.0f) - port_vclamp(value, 0.0f, 1.0f);
	case 2: return port_vsplat(2.0f) * port_vclamp(value, 0.0f, 1.0f) - port_vsplat(1.0f);
	case 3: return port_vsplat(-2.0f) * port_vclamp(value, 0.0f, 1.0f) + port_vsplat(1.0f);
	case 4: return port_vclamp(value, 0.0f, 1.0f) - port_vsplat(0.5f);
	case 5: return -port_vclamp(value, 0.0f, 1.0f) + port_vsplat(0.5f);
	case 6: return value;
	default: return -value;
	}
}

/* port_input's colour part: the register's colour, or its alpha in every
   part when bit 4 is set */
static inline __attribute__((always_inline)) port_vec port_vinput(float const registers[16][4], unsigned byte)
{
	unsigned reg = byte & 15;
	port_vec v;
	if ((byte >> 4) & 1)
		v = port_vsplat(registers[reg][3]);
	else
		memcpy(&v, registers[reg], sizeof(v));
	return port_vmap(v, (byte >> 5) & 7);
}

struct port_rgb_out
{
	port_vec ab, cd, sum;
	unsigned ab_out, cd_out, sum_out;
	DWORD outputs;
};

static void port_combiner_rgb(float const registers[16][4], DWORD inputs, DWORD outputs, int mux_msb,
	struct port_rgb_out *out)
{
	unsigned mapping = (outputs >> 15) & 7;
	int ab_dot = (outputs & 0x2000) != 0, cd_dot = (outputs & 0x1000) != 0, mux = (outputs & 0x4000) != 0;
	int need_ab, need_cd;
	port_vec bias = port_vsplat(port_scale_bias[mapping]), factor = port_vsplat(port_scale_factor[mapping]);
	out->ab_out = (outputs >> 4) & 15;
	out->cd_out = outputs & 15;
	out->sum_out = (outputs >> 8) & 15;
	out->outputs = outputs;
	need_ab = out->ab_out || out->sum_out;
	need_cd = out->cd_out || out->sum_out;
	if (need_ab)
	{
		port_vec p = port_vinput(registers, (inputs >> 24) & 0xff) * port_vinput(registers, (inputs >> 16) & 0xff);
		out->ab = ab_dot ? port_vsplat(p[0] + p[1] + p[2]) : p;
	}
	if (need_cd)
	{
		port_vec p = port_vinput(registers, (inputs >> 8) & 0xff) * port_vinput(registers, inputs & 0xff);
		out->cd = cd_dot ? port_vsplat(p[0] + p[1] + p[2]) : p;
	}
	if (out->sum_out)
	{
		port_vec sum;
		if (mux)
		{
			/* R0's alpha chooses: its top bit (mux_msb) or its low bit */
			unsigned r0a = (unsigned)lrintf(port_clamp(registers[PORT_REG_R0][3], 0.0f, 1.0f) * 255.0f);
			int choose_cd = mux_msb ? (r0a & 0x80) != 0 : (r0a & 1) != 0;
			sum = choose_cd ? out->cd : out->ab;
		}
		else
			sum = out->ab + out->cd;
		out->sum = port_vclamp((sum - bias) * factor, -1.0f, 1.0f);
	}
	if (need_ab)
		out->ab = port_vclamp((out->ab - bias) * factor, -1.0f, 1.0f);
	if (need_cd)
		out->cd = port_vclamp((out->cd - bias) * factor, -1.0f, 1.0f);
}

/* the colour half's results into the registers: each output's three
   parts (for each part the same write is the last as in
   port_combiner_write's order), then a dot product's blue into the alpha */
static inline __attribute__((always_inline)) void port_combiner_write_rgb(float next[16][4],
	struct port_rgb_out const *out)
{
	int i;
	if (out->ab_out)
		for (i = 0; i < 3; i++)
			next[out->ab_out][i] = out->ab[i];
	if (out->cd_out)
		for (i = 0; i < 3; i++)
			next[out->cd_out][i] = out->cd[i];
	if (out->sum_out)
		for (i = 0; i < 3; i++)
			next[out->sum_out][i] = out->sum[i];
	if ((out->outputs & 0x80000) && out->ab_out)
		next[out->ab_out][3] = out->ab[2];
	if ((out->outputs & 0x40000) && out->cd_out)
		next[out->cd_out][3] = out->cd[2];
}

/* a half's results into the registers, in the order the stage writes
   them */
static void port_combiner_write(float next[16][4], struct port_half_out const *out)
{
	int i;
	if (out->alpha_portion)
	{
		if (out->ab_out)
			next[out->ab_out][3] = out->ab[0];
		if (out->cd_out)
			next[out->cd_out][3] = out->cd[0];
		if (out->sum_out)
			next[out->sum_out][3] = out->sum[0];
		return;
	}
	for (i = 0; i < 3; i++)
	{
		if (out->ab_out)
			next[out->ab_out][i] = out->ab[i];
		if (out->cd_out)
			next[out->cd_out][i] = out->cd[i];
		if (out->sum_out)
			next[out->sum_out][i] = out->sum[i];
	}
	/* the blue of a dot product into the alpha as well (bits 18 and 19) */
	if ((out->outputs & 0x80000) && out->ab_out)
		next[out->ab_out][3] = out->ab[2];
	if ((out->outputs & 0x40000) && out->cd_out)
		next[out->cd_out][3] = out->cd[2];
}

/* the final combiner's input: a register's colour (or alpha) mapped as
   unsigned or unsigned inverted (bit 5), with its two registers of its own
   (14: V1 + R0, 15: E times F) */
static inline __attribute__((always_inline)) void port_final_input(float const registers[16][4],
	unsigned byte, float const sum[3], float const ef[3],
	int alpha_portion, float out[3])
{
	unsigned reg = byte & 15, use_alpha = (byte >> 4) & 1, invert = (byte >> 5) & 1;
	int i;
	for (i = 0; i < (alpha_portion ? 1 : 3); i++)
	{
		float value;
		if (reg == PORT_REG_V1R0 && !alpha_portion)
			value = use_alpha ? 0.0f : sum[i];
		else if (reg == PORT_REG_EF && !alpha_portion)
			value = use_alpha ? 0.0f : ef[i];
		else if (alpha_portion)
			value = registers[reg][use_alpha ? 3 : 2];
		else
			value = registers[reg][use_alpha ? 3 : i];
		/* V1 + R0 runs to 2 where the program does not ask for it held at 1
		   (flag 0x80, port_combine) */
		value = port_clamp(value, 0.0f, reg == PORT_REG_V1R0 && !invert ? 2.0f : 1.0f);
		out[i] = invert ? 1.0f - value : value;
	}
}

/* port_final_input's colour part on a vector: the same value in each of
   the three parts */
static inline __attribute__((always_inline)) port_vec port_vfinal_input(float const registers[16][4],
	unsigned byte, port_vec sum, port_vec ef)
{
	unsigned reg = byte & 15, use_alpha = (byte >> 4) & 1, invert = (byte >> 5) & 1;
	port_vec value;
	if (reg == PORT_REG_V1R0)
		value = use_alpha ? port_vsplat(0.0f) : sum;
	else if (reg == PORT_REG_EF)
		value = use_alpha ? port_vsplat(0.0f) : ef;
	else
		value = use_alpha ? port_vsplat(registers[reg][3]) : port_vload(registers[reg]);
	value = port_vclamp(value, 0.0f, reg == PORT_REG_V1R0 && !invert ? 2.0f : 1.0f);
	return invert ? port_vsplat(1.0f) - value : value;
}

/* whether any of an inputs word's four bytes names the register */
static inline __attribute__((always_inline)) int port_inputs_name(DWORD inputs, unsigned reg)
{
	return (inputs & 15) == reg || ((inputs >> 8) & 15) == reg || ((inputs >> 16) & 15) == reg ||
		((inputs >> 24) & 15) == reg;
}

static void port_combine(struct port_pixel_state const *state, float registers[16][4], float out[4])
{
	D3DPIXELSHADERDEF const *def = &state->definition;
	DWORD count = def->PSCombinerCount & 0xff, i;
	int mux_msb = (def->PSCombinerCount & 0x100) != 0;
	int unique_c0 = (def->PSCombinerCount & 0x1000) != 0, unique_c1 = (def->PSCombinerCount & 0x10000) != 0;
	float g[3];
	port_vec e, f, ef = port_vsplat(0.0f), sum = port_vsplat(0.0f), v1, r0, a, b, c, d, rgb_out;
	unsigned flags = def->PSFinalCombinerInputsEFG & 0xff;
	if (count > 8)
		count = 8;
	for (i = 0; i < count; i++)
	{
		struct port_rgb_out rgb;
		struct port_half_out alpha;
		/* a stage's two constants only where one of its eight inputs names
		   them (only a stage's inputs read them, and each stage and the final
		   combiner set their own first) */
		DWORD rgb_in = def->PSRGBInputs[i], alpha_in = def->PSAlphaInputs[i];
		if (port_inputs_name(rgb_in, PORT_REG_C0) || port_inputs_name(alpha_in, PORT_REG_C0))
			port_word_color(def->PSConstant0[unique_c0 ? i : 0], registers[PORT_REG_C0]);
		if (port_inputs_name(rgb_in, PORT_REG_C1) || port_inputs_name(alpha_in, PORT_REG_C1))
			port_word_color(def->PSConstant1[unique_c1 ? i : 0], registers[PORT_REG_C1]);
		port_combiner_rgb((float const (*)[4])registers, rgb_in, def->PSRGBOutputs[i], mux_msb, &rgb);
		port_combiner_half((float const (*)[4])registers, alpha_in, def->PSAlphaOutputs[i], 1, mux_msb, &alpha);
		port_combiner_write_rgb(registers, &rgb);
		port_combiner_write(registers, &alpha);
	}
	/* the final combiner: its own two constants */
	port_word_color(state->final_constants[0], registers[PORT_REG_C0]);
	port_word_color(state->final_constants[1], registers[PORT_REG_C1]);
	/* the colour's three parts on vectors, each part through one float's
	   steps (E and F read V1 + R0 and E times F as zero: they are worked
	   out after) */
	e = port_vfinal_input((float const (*)[4])registers, (def->PSFinalCombinerInputsEFG >> 24) & 0xff, sum, ef);
	f = port_vfinal_input((float const (*)[4])registers, (def->PSFinalCombinerInputsEFG >> 16) & 0xff, sum, ef);
	v1 = port_vclamp(port_vload(registers[PORT_REG_V1]), 0.0f, 1.0f);
	r0 = port_vclamp(port_vload(registers[PORT_REG_R0]), 0.0f, 1.0f);
	if (flags & 0x40)
		v1 = port_vsplat(1.0f) - v1;
	if (flags & 0x20)
		r0 = port_vsplat(1.0f) - r0;
	sum = v1 + r0;
	if (flags & 0x80)
		sum = port_vclamp(sum, 0.0f, 1.0f);
	ef = e * f;
	a = port_vfinal_input((float const (*)[4])registers, (def->PSFinalCombinerInputsABCD >> 24) & 0xff, sum, ef);
	b = port_vfinal_input((float const (*)[4])registers, (def->PSFinalCombinerInputsABCD >> 16) & 0xff, sum, ef);
	c = port_vfinal_input((float const (*)[4])registers, (def->PSFinalCombinerInputsABCD >> 8) & 0xff, sum, ef);
	d = port_vfinal_input((float const (*)[4])registers, def->PSFinalCombinerInputsABCD & 0xff, sum, ef);
	port_final_input(registers, (def->PSFinalCombinerInputsEFG >> 8) & 0xff, NULL, NULL, 1, g);
	rgb_out = port_vclamp(a * b + (port_vsplat(1.0f) - a) * c + d, 0.0f, 1.0f);
	for (i = 0; i < 3; i++)
		out[i] = rgb_out[i];
	out[3] = port_clamp(g[0], 0.0f, 1.0f);
}

/* ---- the texture stages ---- */

/* one level of a sampler's texture, or of one face of a cube map
   (face_offset bytes after the first face, its edges clamped), as a
   sampler of its own */
static void port_sampler_face_level(struct port_sampler const *s, DWORD level, size_t face_offset,
	struct port_sampler *out)
{
	port_sampler_level_of(s, level, out);
	if (s->cube)
	{
		out->bits += face_offset;
		out->address_u = out->address_v = D3DTADDRESS_CLAMP;
	}
}

/* a texture at u, v through a level of detail: a flat texture, or one
   face of a cube map. u and v are in texels for a linear texture and in
   fractions of the size otherwise. The level of detail (a triangle's or a
   pixel's on the stage: port_pixel_lods, port_pixel_lods_at,
   port_lookup_lod) says how: 0 the magnifying filter on level 0; above 0
   the minifying filter, on the level the whole part names and, with the
   linear mip filter and a part left over, on the level after it too, the
   two weighed by that part */
static void port_sample_lod(struct port_pixel_state const *state, struct port_sampler const *s, size_t face_offset,
	float u, float v, float lod, float out[4])
{
	struct port_sampler level;
	struct port_sampler const *from = s;
	if (!(lod > 0.0f))
	{
		if (s->cube)
		{
			port_sampler_face_level(s, 0, face_offset, &level);
			from = &level;
		}
		if (!s->linear)
		{
			u *= (float)s->width;
			v *= (float)s->height;
		}
		port_sample(from, u, v, s->mag_filter == D3DTEXF_LINEAR, out);
		return;
	}
	{
		int linear = s->min_filter == D3DTEXF_LINEAR;
		DWORD first = (DWORD)lod;
		float part = lod - (float)first;
		if (first >= s->mip_levels)
		{
			first = s->mip_levels - 1;
			part = 0.0f;
		}
		if (s->mip_filter != D3DTEXF_LINEAR || first + 1 >= s->mip_levels)
			part = 0.0f;
		if (first || s->cube)
		{
			port_sampler_face_level(s, first, face_offset, &level);
			from = &level;
		}
		if (s->linear)
			port_sample(from, u, v, linear, out);
		else
			port_sample(from, u * (float)from->width, v * (float)from->height, linear, out);
		if (part > 0.0f)
		{
			float next[4];
			int c;
			port_sampler_face_level(s, first + 1, face_offset, &level);
			port_sample(&level, u * (float)level.width, v * (float)level.height, linear, next);
			for (c = 0; c < 4; c++)
				out[c] = out[c] + (next[c] - out[c]) * part;
			state->counts->mip_weighed++;
		}
	}
}

/* a depth texture read through the shadow compare: at the first two
   coordinates over q (in texels for a linear map, as entry 9 is) through
   the stage's filter and address modes, each texel compared with the third
   coordinate over q (port_shadow_test), on a copy of the sampler that
   carries it (one level). The game reads its maps so under mode 2 (its
   light passes' programs, PSTextureModes 0x22); mode 1 reads them the
   same */
static void port_sample_shadow(struct port_pixel_state const *state, struct port_sampler const *s,
	float const coordinates[4], float lod, float out[4])
{
	struct port_sampler compare;
	float over = coordinates[3] != 0.0f ? 1.0f / coordinates[3] : 1.0f;
	memcpy(&compare, s, offsetof(struct port_sampler, mips));
	compare.mip_levels = 1;
	compare.shadow_reference = coordinates[2] * over;
	port_sample_lod(state, &compare, 0, coordinates[0] * over, coordinates[1] * over, lod, out);
	state->counts->shadow_lookups++;
}

/* a volume at u, v, w (fractions of its size; u and v in texels for a
   linear texture) through the stage's level of detail, as port_sample_lod
   reads a flat texture: the level of detail is the flat texture's, from
   the changes of the first two coordinates alone (a choice: the game's
   code shows no rule for a volume's level), and each level is its own
   depth deep (half the one before, one slice at least) */
static void port_sample_volume(struct port_pixel_state const *state, struct port_sampler const *s, float u, float v,
	float w, float lod, float out[4])
{
	struct port_sampler level;
	DWORD first = 0;
	float part = 0.0f;
	int linear = s->mag_filter == D3DTEXF_LINEAR, c;
	if (lod > 0.0f)
	{
		linear = s->min_filter == D3DTEXF_LINEAR;
		first = (DWORD)lod;
		part = lod - (float)first;
		if (first >= s->mip_levels)
		{
			first = s->mip_levels - 1;
			part = 0.0f;
		}
		if (s->mip_filter != D3DTEXF_LINEAR || first + 1 >= s->mip_levels)
			part = 0.0f;
	}
	port_sampler_level_of(s, first, &level);
	port_sample3(&level, s->linear ? u : u * (float)level.width, s->linear ? v : v * (float)level.height,
		w * (float)level.depth, linear, out);
	if (part > 0.0f)
	{
		float next[4];
		port_sampler_level_of(s, first + 1, &level);
		port_sample3(&level, u * (float)level.width, v * (float)level.height, w * (float)level.depth, linear, next);
		for (c = 0; c < 4; c++)
			out[c] = out[c] + (next[c] - out[c]) * part;
		state->counts->mip_weighed++;
	}
	state->counts->volume_lookups++;
}

/* a cube map at a direction, as the public cube map rules give it: the
   face is the direction's largest part and its sign (the faces in the
   order +x, -x, +y, -y, +z, -z, D3DCUBEMAP_FACES' numbers 0 to 5:
   function_1d7d0's face loop locks them in that order); the other two
   parts over the largest give the place on the face, from -1 to 1, which
   becomes 0 to 1 across the face (graphics_lod.h's cube_place, which the
   drawing backend's shader takes too). Within a face the texels are read
   as a flat texture's with the edges clamped, at the read's level of
   detail. */
static void port_sample_cube(struct port_pixel_state const *state, DWORD stage, float const direction[3], float lod,
	float out[4])
{
	struct port_sampler const *s = &state->samplers[stage];
	float index, u, v;
	int valid;
	port_lodc_cube_place(direction, &index, &u, &v, &valid);
	if (!valid)
	{
		out[0] = out[1] = out[2] = out[3] = 0.0f;
		return;
	}
	port_sample_lod(state, s, (size_t)(DWORD)index * s->face_bytes, u, v, lod, out);
	state->counts->cube_lookups++;
}

/* the level of detail of a read whose place is worked out at the pixel
   (a cube map, the dot-product reads), from the stages' coordinates and
   their changes there (the state's point) and the dot products' vectors:
   graphics_lod.h's rho, then the stage's rule as for any other read. 0
   (the magnifying filter, level 0) for a triangle without planes. */
/* a stage whose reads give the same texels at every level of detail (no
   level but the first is read, and one filter serves near and far): no
   level is worked out for it where that takes time, so no path counts it
   among the reads under the minifying filter */
static inline int port_level_free(struct port_sampler const *s)
{
	return !s->mip_reads && (s->min_filter == D3DTEXF_LINEAR) == (s->mag_filter == D3DTEXF_LINEAR);
}

/* with the stage's numbers given (the plan's, made once a draw by
   port_stage_lod_numbers from the same sampler) */
static float port_lookup_lod_with(struct port_pixel_state const *state, DWORD stage, DWORD mode,
	float const vectors[PORT_TEXTURE_STAGES][3], float const numbers[8])
{
	float rho, lod;
	if (!state->point_set)
		return 0.0f;
	rho = port_lodc_lookup_rho(stage, mode, (float const (*)[3][4])state->point, vectors, numbers[0], numbers[1]);
	lod = port_stage_lod(rho, 0.5f * port_log2(rho), numbers);
	if (lod > 0.0f && !port_level_free(&state->samplers[stage]))
	{
		state->counts->lookups_minified++;
		if (lod > 0.25f)
			state->counts->lookups_past_level0++;
	}
	return lod;
}

static float port_lookup_lod(struct port_pixel_state const *state, DWORD stage, DWORD mode,
	float const vectors[PORT_TEXTURE_STAGES][3])
{
	float numbers[8];
	if (!state->point_set)
		return 0.0f;
	port_stage_lod_numbers(&state->samplers[stage], numbers);
	return port_lookup_lod_with(state, stage, mode, vectors, numbers);
}

/* the vector a dot-product mode makes of the texel it reads (red, green,
   blue as x, y, z), by the stage's mapping: 0 the parts as they are (0 to
   1); 1 each byte as a signed value about 128 (128 is 0, 255 is 1: the
   mapping light_transfer_set_section_offsets's program asks for, under which the flat normal
   0x8080ff is 0, 0, 1); 2 and 3 the byte as a two's complement number,
   over 127.5 with a half added, or over 127; 4 two 16-bit values (alpha
   above red, green above blue) as fractions with a third part of 1; 5 to
   7 the same two as signed values with the third part making the length
   1 */
static float port_signed_byte(float value, DWORD mapping)
{
	float byte = port_floorf(port_clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
	switch (mapping)
	{
	case 1: return (byte - 128.0f) / 127.0f;
	case 2: return byte >= 128.0f ? (byte - 255.5f) / 127.5f : (byte + 0.5f) / 127.5f;
	default: return byte >= 128.0f ? (byte - 256.0f) / 127.0f : byte / 127.0f;
	}
}

static void port_dot_vector(float const texel[4], DWORD mapping, float out[3])
{
	int c;
	if (mapping == 0)
	{
		for (c = 0; c < 3; c++)
			out[c] = texel[c];
		return;
	}
	if (mapping < 4)
	{
		for (c = 0; c < 3; c++)
			out[c] = port_signed_byte(texel[c], mapping);
		return;
	}
	{
		float high = port_floorf(port_clamp(texel[3], 0.0f, 1.0f) * 255.0f + 0.5f) * 256.0f +
			port_floorf(port_clamp(texel[0], 0.0f, 1.0f) * 255.0f + 0.5f);
		float low = port_floorf(port_clamp(texel[1], 0.0f, 1.0f) * 255.0f + 0.5f) * 256.0f +
			port_floorf(port_clamp(texel[2], 0.0f, 1.0f) * 255.0f + 0.5f);
		if (mapping == 4)
		{
			out[0] = high / 65535.0f;
			out[1] = low / 65535.0f;
			out[2] = 1.0f;
			return;
		}
		/* signed 16-bit values, the third part completing the length */
		out[0] = (high >= 32768.0f ? high - 65536.0f : high) / 32767.0f;
		out[1] = (low >= 32768.0f ? low - 65536.0f : low) / 32767.0f;
		{
			float rest = 1.0f - out[0] * out[0] - out[1] * out[1];
			out[2] = rest > 0.0f ? sqrtf(rest) : 0.0f;
		}
	}
}

/* the fog colour of a queued draw. A draw reads the fog register's colour
   from the device's render state (D3DRS_FOGCOLOR) when it is drawn; a
   queued draw is drawn after the game has gone on, and may have set
   another colour since. graphics_raster.c keeps the word as it stood when
   the draw was queued and holds it on each thread that draws the draw
   (port_pixel_fog_hold), so the draw reads the colour it would have read
   drawn at once. A thread holding none reads the render state */
static __thread int port_pixel_fog_held;
static __thread DWORD port_pixel_fog_held_word;

void port_pixel_fog_hold(int held, DWORD word)
{
	port_pixel_fog_held = held;
	port_pixel_fog_held_word = word;
}

int port_pixel_fog_holding(DWORD *word)
{
	*word = port_pixel_fog_held_word;
	return port_pixel_fog_held;
}

DWORD port_pixel_fog_word(void)
{
	return port_pixel_fog_held ? port_pixel_fog_held_word : D3D__RenderState[D3DRS_FOGCOLOR];
}

/* ---- the water: texture mode 6 ----

   The game draws its water with a program whose stage 0 reads a texture
   of pairs of signed bytes (format 0x28) at two parts, and whose stages 1
   to 3 are of mode 6. What the mode does shows in what the game gives
   it: water_set_ripple_matrices (render_queue.cpp) sets four numbers on each of
   the stages 1, 2 and 3, D3DTSS_BUMPENVMAT00 to 11, which are a rotation
   about the world's up axis by the view's heading, times a strength of
   the stage's own from the water's definition (stage 2's with its sign
   turned: the picture above the water and the one below it move apart).
   So the pair is a push in the world's plane, the four numbers turn it
   into the view's, and the stage reads its texture at its own
   coordinates moved by it:

       u = s + m00 * a + m10 * b,   v = t + m01 * a + m11 * b

   for the pair (a, b). That is the way round that turns the view's own
   forward direction to (0, 1), straight away from the viewer (heading h
   has it at (sin h, cos h), and 00 is cos h, 01 sin h, 10 -sin h, 11 cos
   h); the other way round (m01 and m10 changed over) would turn it by
   twice the heading. a is the texel's low byte and b the next one: the
   game's own reading of a bitmap of format 22 (bitmap_decode_pixel) gives
   the low byte as its first part, the high one as its second. Public
   tests on the console's hardware agree with both (the first part is the
   texel's blue, by 00 across), and find a part's push its signed byte over
   128, where the same part read as a colour is over 127.5: so the four
   numbers are taken times 255 / 256. They also find the byte taken as
   signed whether the colour sign asks for it or not; the game's water
   always asks, and here a part without the sign is its byte over 255.
   Choices: the stage's coordinates are over q as a flat read's are; and
   its level of detail is that of its own coordinates, without the push.

   A queued draw is drawn after the game has gone on and may have set
   other numbers, so graphics_raster.c keeps the four of each stage as
   they stood and holds them on each thread that draws the draw
   (port_pixel_push_hold), as the fog colour's word above. A thread
   holding none reads the device's state. */
static __thread DWORD const (*port_pixel_push_held)[4];

/* the four numbers of every stage as the device has them, in the order 00,
   01, 10, 11, times 255 / 256 (a part's push is its signed byte over 128),
   as words. Both paths take them from here */
void port_pixel_push_words(DWORD words[PORT_TEXTURE_STAGES][4])
{
	DWORD stage;
	int i;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		words[stage][0] = D3D__TextureState[stage][D3DTSS_BUMPENVMAT00];
		words[stage][1] = D3D__TextureState[stage][D3DTSS_BUMPENVMAT01];
		words[stage][2] = D3D__TextureState[stage][D3DTSS_BUMPENVMAT10];
		words[stage][3] = D3D__TextureState[stage][D3DTSS_BUMPENVMAT11];
		for (i = 0; i < 4; i++)
		{
			float number;
			memcpy(&number, &words[stage][i], sizeof(number));
			number *= 255.0f / 256.0f;
			memcpy(&words[stage][i], &number, sizeof(number));
		}
	}
}

void port_pixel_push_hold(DWORD const (*words)[4])
{
	port_pixel_push_held = words;
}

DWORD const (*port_pixel_push_holding(void))[4]
{
	return port_pixel_push_held;
}

/* the place mode 6 reads: the stage's coordinates over q moved by the
   texel's pair */
static void port_pixel_push(DWORD stage, float const texture[4], float const texel[4], float place[2])
{
	float m[4], over = texture[3] != 0.0f ? 1.0f / texture[3] : 1.0f;
	DWORD now[PORT_TEXTURE_STAGES][4];
	DWORD const (*words)[4] = port_pixel_push_held;
	if (!words)
	{
		port_pixel_push_words(now);
		words = (DWORD const (*)[4])now;
	}
	memcpy(m, words[stage], sizeof(m));
	place[0] = texture[0] * over + (m[0] * texel[2] + m[2] * texel[1]);
	place[1] = texture[1] * over + (m[1] * texel[2] + m[3] * texel[1]);
}

static unsigned port_spread_of(struct port_pixel_state const *state, DWORD stage, float const numbers[8], DWORD most,
	float *lod, float step[2]);

/* a flat stage's read at the pixel, or the mean of its reads */
static void port_sample_flat(struct port_pixel_state const *state, struct port_sampler const *s, DWORD stage, float u,
	float v, float out[4])
{
	float numbers[8], lod, step[2], sum[4] = { 0.0f, 0.0f, 0.0f, 0.0f }, next[4];
	DWORD most = s->cube || s->volume ? 1 : port_sampler_most(s);
	unsigned count, i;
	int c;
	if (most < 2)
	{
		port_sample_lod(state, s, 0, u, v, state->lods[stage], out);
		return;
	}
	port_stage_lod_numbers(s, numbers);
	count = port_spread_of(state, stage, numbers, most, &lod, step);
	port_sample_lod(state, s, 0, u + step[0] * port_spread_at[0][count], v + step[1] * port_spread_at[0][count], lod, out);
	if (count < 2)
		return;
	for (i = 1; i < count; i++)
	{
		port_sample_lod(state, s, 0, u + step[0] * port_spread_at[i][count], v + step[1] * port_spread_at[i][count], lod, next);
		for (c = 0; c < 4; c++)
			sum[c] = sum[c] + (next[c] - out[c]);
	}
	for (c = 0; c < 4; c++)
		out[c] = out[c] + sum[c] * port_spread_over[count];
}

int port_pixel_shade(struct port_pixel_state const *state, float const diffuse[4], float const specular[4],
	float const texture[4][4], float fog, float out[4])
{
	float registers[16][4], dots[PORT_TEXTURE_STAGES] = { 0.0f, 0.0f, 0.0f, 0.0f };
	/* the vector each dot-product stage made of the texel it read */
	float vectors[PORT_TEXTURE_STAGES][3];
	DWORD stage;
	int c;
	if (!state->program)
	{
		/* no program: the vertex colour alone */
		memcpy(out, diffuse, 4 * sizeof(float));
		return 1;
	}
	memset(registers, 0, sizeof(registers));
	memset(vectors, 0, sizeof(vectors));
	for (c = 0; c < 4; c++)
	{
		registers[PORT_REG_V0][c] = port_clamp(diffuse[c], 0.0f, 1.0f);
		registers[PORT_REG_V1][c] = port_clamp(specular[c], 0.0f, 1.0f);
	}
	/* the fog register: the fog colour (D3DRS_FOGCOLOR: render_queue.cpp
	   sets it from the scene's fog) and, in its alpha, the fog factor: the
	   vertex program's fog output weighed across the triangle, within 0 to
	   1, where 1 leaves the pixel as it is (the program's final combiner
	   mixes by it); 1 without fog */
	port_word_color(port_pixel_fog_word() | 0xff000000u, registers[PORT_REG_FOG]);
	if (state->fog)
		registers[PORT_REG_FOG][3] = port_clamp(fog, 0.0f, 1.0f);
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		float *t = registers[PORT_REG_T0 + stage];
		struct port_sampler const *s = &state->samplers[stage];
		DWORD mode = state->texture_modes[stage];
		switch (mode)
		{
		case 1:
			if (s->on)
			{
				/* a 2D texture: the coordinates over q (a depth texture: the
				   shadow compare) */
				float over = texture[stage][3] != 0.0f ? 1.0f / texture[stage][3] : 1.0f;
				if (s->kind == PORT_TEXEL_DEPTH24)
					port_sample_shadow(state, s, texture[stage], state->lods[stage], t);
				else
					port_sample_flat(state, s, stage, texture[stage][0] * over, texture[stage][1] * over, t);
			}
			break;
		case 2:
			if (s->on)
			{
				/* a volume: the three coordinates over q; a depth texture:
				   the shadow compare, as the game's light passes read their
				   map (PSTextureModes 0x22: the map on stage 0 under this
				   mode) */
				float over = texture[stage][3] != 0.0f ? 1.0f / texture[stage][3] : 1.0f;
				if (s->kind == PORT_TEXEL_DEPTH24)
					port_sample_shadow(state, s, texture[stage], state->lods[stage], t);
				else
					port_sample_volume(state, s, texture[stage][0] * over, texture[stage][1] * over, texture[stage][2] * over,
						state->lods[stage], t);
			}
			break;
		case 3:
			/* a cube map at the direction the coordinates give */
			if (s->on)
				port_sample_cube(state, stage, texture[stage],
					port_lookup_lod(state, stage, mode, (float const (*)[3])vectors), t);
			break;
		case 4:
			/* the coordinates themselves, as a colour */
			for (c = 0; c < 4; c++)
				t[c] = port_clamp(texture[stage][c], 0.0f, 1.0f);
			break;
		case 6:
			if (s->on)
			{
				float place[2];
				port_pixel_push(stage, texture[stage], registers[PORT_REG_T0 + state->input_textures[stage]], place);
				port_sample_lod(state, s, 0, place[0], place[1], state->lods[stage], t);
			}
			break;
		case 17: case 9: case 11: case 12:
		{
			/* the dot-product modes: the stage's first three coordinates
			   times the vector an earlier stage's texel maps to. Mode 17
			   keeps the product for the stages after it and gives no colour
			   (the register stays 0); mode 9 reads a flat texture at stage
			   1's and its own product; mode 11 reads a cube map at the
			   three products of stages 1, 2 and 3; mode 12 reads one at the
			   eye's reflection about that vector, the eye being the fourth
			   coordinates of the three stages: twice the vector times its
			   product with the eye over its own length squared, less the
			   eye. Each read is at its own level of detail at the pixel
			   (port_lookup_lod) */
			float *vector = vectors[stage];
			port_dot_vector(registers[PORT_REG_T0 + state->input_textures[stage]], state->dot_mappings[stage], vector);
			dots[stage] = texture[stage][0] * vector[0] + texture[stage][1] * vector[1] + texture[stage][2] * vector[2];
			if (mode == 9 && s->on)
				port_sample_lod(state, s, 0, dots[1], dots[2],
					port_lookup_lod(state, stage, mode, (float const (*)[3])vectors), t);
			else if (mode == 11 && s->on)
			{
				/* stage 3's product ahead of its turn */
				float normal[3];
				vector = vectors[3];
				port_dot_vector(registers[PORT_REG_T0 + state->input_textures[3]], state->dot_mappings[3], vector);
				normal[0] = dots[1];
				normal[1] = dots[2];
				normal[2] = texture[3][0] * vector[0] + texture[3][1] * vector[1] + texture[3][2] * vector[2];
				port_sample_cube(state, stage, normal, port_lookup_lod(state, stage, mode, (float const (*)[3])vectors), t);
			}
			else if (mode == 12 && s->on)
			{
				float normal[3], eye[3], reflection[3], length, along;
				normal[0] = dots[1];
				normal[1] = dots[2];
				normal[2] = dots[3];
				eye[0] = texture[1][3];
				eye[1] = texture[2][3];
				eye[2] = texture[3][3];
				length = normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2];
				along = normal[0] * eye[0] + normal[1] * eye[1] + normal[2] * eye[2];
				along = length > 0.0f ? 2.0f * along * (1.0f / length) : 0.0f;
				for (c = 0; c < 3; c++)
					reflection[c] = normal[c] * along - eye[c];
				port_sample_cube(state, stage, reflection,
					port_lookup_lod(state, stage, mode, (float const (*)[3])vectors), t);
			}
			if (mode != 17)
				state->counts->dot_lookups++;
			break;
		}
		default:
			break;
		}
	}
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if ((state->kill & (1u << stage)) && registers[PORT_REG_T0 + stage][3] < PORT_ALPHA_KILLED &&
			registers[PORT_REG_T0 + stage][3] >= -PORT_ALPHA_KILLED)
			return 0;
	/* R0 starts with stage 0's alpha */
	registers[PORT_REG_R0][3] = registers[PORT_REG_T0][3];
	port_combine(state, registers, out);
	state->counts->shaded++;
	return 1;
}

/* ---- the alpha test and the blend ---- */

static int port_compare(DWORD function, DWORD value, DWORD reference)
{
	switch (function)
	{
	case 0x200: return 0;                       /* never */
	case 0x201: return value < reference;       /* less */
	case D3DCMP_EQUAL: return value == reference;
	case D3DCMP_LESSEQUAL: return value <= reference;
	case D3DCMP_GREATER: return value > reference;
	case D3DCMP_NOTEQUAL: return value != reference;
	case D3DCMP_GREATEREQUAL: return value >= reference;
	default: return 1;                          /* always (0x207) */
	}
}

/* a blend factor's four parts, from the source colour, the destination's
   and the blend colour */
static void port_factor(DWORD factor, float const s[4], float const d[4], float const k[4], float out[4])
{
	int c;
	for (c = 0; c < 4; c++)
	{
		float v;
		switch (factor)
		{
		case 0: v = 0.0f; break;
		case 1: v = 1.0f; break;
		case 0x300: v = s[c]; break;
		case 0x301: v = 1.0f - s[c]; break;
		case 0x302: v = s[3]; break;
		case 0x303: v = 1.0f - s[3]; break;
		case 0x304: v = d[3]; break;
		case 0x305: v = 1.0f - d[3]; break;
		case 0x306: v = d[c]; break;
		case 0x307: v = 1.0f - d[c]; break;
		case 0x308: v = c == 3 ? 1.0f : (s[3] < 1.0f - d[3] ? s[3] : 1.0f - d[3]); break;
		case 0x8001: v = k[c]; break;
		case 0x8002: v = 1.0f - k[c]; break;
		case 0x8003: v = k[3]; break;
		case 0x8004: v = 1.0f - k[3]; break;
		default: v = 1.0f; break;
		}
		out[c] = v;
	}
}

unsigned port_pixel_alpha_close(struct port_pixel_state const *state, float const color[4])
{
	long apart;
	if (!state->alpha_test)
		return 0;
	apart = lrintf(port_clamp(color[3], 0.0f, 1.0f) * 255.0f) - (long)state->alpha_reference;
	if (apart < 0)
		apart = -apart;
	return apart <= 1 ? PORT_CLOSE_ALPHA : apart <= 4 ? PORT_CLOSE_ALPHA_FOUR : 0;
}

int port_pixel_finish(struct port_pixel_state const *state, float color[4], DWORD destination)
{
	if (state->alpha_test)
	{
		DWORD alpha = (DWORD)lrintf(port_clamp(color[3], 0.0f, 1.0f) * 255.0f);
		if (!port_compare(state->alpha_function, alpha, state->alpha_reference))
		{
			state->counts->alpha_tested_out++;
			return 0;
		}
	}
	if (state->blend)
	{
		float d[4], k[4], sf[4], df[4];
		int c;
		port_word_color(destination, d);
		port_word_color(state->blend_color, k);
		port_factor(state->source_factor, color, d, k, sf);
		port_factor(state->destination_factor, color, d, k, df);
		for (c = 0; c < 4; c++)
		{
			float s = color[c] * sf[c], t = d[c] * df[c], v;
			switch (state->operation)
			{
			case 0x8007: v = color[c] < d[c] ? color[c] : d[c]; break;   /* min */
			case 0x8008: v = color[c] > d[c] ? color[c] : d[c]; break;   /* max */
			case 0x800a: v = s - t; break;                                /* subtract */
			case 0x800b: v = t - s; break;                                /* reverse subtract */
			default: v = s + t; break;                                    /* add (0x8006) */
			}
			color[c] = port_clamp(v, 0.0f, 1.0f);
		}
		state->counts->blended++;
	}
	return 1;
}

/* a triangle's level of detail on each stage. The texture coordinate
   change across one pixel (the larger of the two directions' lengths, in
   texels of level 0) decides: at most one texel a pixel is magnified (0:
   the magnifying filter, level 0); more is minified, and its base 2
   logarithm plus the stage's level bias is how many levels down the texels
   are a pixel large. A stage that reads its levels (more than one level
   and a mip filter; a cube map's and a dot-product read's too, whose
   change comes from port_lookup_lod) takes that number,
   not below the stage's largest level (which, past level 0, is read
   under the minifying filter always) nor past the last one: as it is
   for the linear mip filter (two levels weighed), to the nearest level
   for the point one; level 0 under the minifying filter is 0.25, which
   both of them read as level 0 alone. 1 when a stage reads past level 0. */
void port_stage_lod_numbers(struct port_sampler const *s, float numbers[8])
{
	int mip_reads = s->on && s->mip_reads;
	float last = (float)(s->mip_levels - 1);
	numbers[0] = s->linear ? 1.0f : (float)s->width;
	numbers[1] = s->linear ? 1.0f : (float)s->height;
	numbers[2] = s->on ? s->lod_bias : 0.0f;
	numbers[3] = last;
	numbers[4] = s->max_level < s->mip_levels ? (float)s->max_level : last;
	numbers[5] = mip_reads ? 1.0f : 0.0f;
	numbers[6] = mip_reads && s->max_level > 0 ? 1.0f : 0.0f;
	numbers[7] = s->mip_filter == D3DTEXF_LINEAR ? 1.0f : 0.0f;
}

/* a stage whose largest level is past level 0 reads no level before it:
   under the minifying filter always (numbers[6]) */
float port_stage_lod(float rho, float half_log, float const numbers[8])
{
	float exact = half_log + numbers[2], nearest;
	int minified = numbers[6] > 0.5f || (numbers[2] != 0.0f ? exact > 0.0f : rho > 1.0f);
	if (!minified)
		return 0.0f;
	if (!(numbers[5] > 0.5f))
		return 0.25f;
	if (!(exact < numbers[3]))
		exact = numbers[3];
	if (exact < numbers[4])
		exact = numbers[4];
	if (numbers[7] > 0.5f)
		return exact;
	nearest = port_floorf(exact + 0.5f);
	return nearest >= 1.0f ? nearest : 0.25f;
}

/* HALO2_PORT_RASTER_SETUP (graphics_raster.c, "a triangle's planes four at
   a time"): unset or 1, a triangle's levels take the base 2 logarithm only
   where the stage's rule reads it (port_stage_lod reads half_log where the
   level bias is not 0, for the minifying test, and where a stage that
   reads its levels is minified; for any other stage, a stage that is off
   among them, the level is 0 or 0.25 whatever it is); 0, at every stage;
   check, both, compared (the counts on the error output, "graphics:
   triangle levels check: ...") */
static int port_lods_mode_value = -1;
static unsigned long port_lods_counts[3];   /* triangles compared, different, logs left out */

static void port_lods_last_report(void);

static __attribute__((noinline)) int port_lods_mode_read(void)
{
	static int told;
	char const *asked = getenv("HALO2_PORT_RASTER_SETUP");
	int mode = asked && strcmp(asked, "0") == 0 ? 0 : asked && strcmp(asked, "check") == 0 ? 2 : 1;
	port_lods_mode_value = mode;
	if (mode == 2)
		port_pixel_at_end(port_lods_last_report, &told);
	return mode;
}

static inline __attribute__((always_inline)) int port_lods_mode(void)
{
	int mode = port_lods_mode_value;
	return mode >= 0 ? mode : port_lods_mode_read();
}

static void port_lods_report(char const *when)
{
	fprintf(stderr, "graphics: triangle levels check: %s%lu triangles' levels worked out both ways, %lu different; "
		"%lu stages' logarithms left out\n", when, port_lods_counts[0], port_lods_counts[1], port_lods_counts[2]);
}

static void port_lods_last_report(void)
{
	if (port_lods_mode_value == 2 && port_lods_counts[0])
		port_lods_report("at the end, ");
}

static int port_pixel_lods_one(struct port_pixel_state const *state, float const dtdx[4][4], float const dtdy[4][4],
	float lods[PORT_TEXTURE_STAGES]);

/* the levels with the logarithm only where it is read; *skipped counts
   the stages left without it */
static inline __attribute__((always_inline)) int port_pixel_lods_read(struct port_pixel_state const *state,
	float const dtdx[4][4], float const dtdy[4][4], float lods[PORT_TEXTURE_STAGES], unsigned *skipped)
{
	DWORD stage;
	int past = 0;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		float numbers[8], ux, vx, uy, vy, rho, half_log = 0.0f;
		if (port_pixel_mode_looks_up(state->texture_modes[stage]))
		{
			lods[stage] = 0.0f;
			continue;
		}
		port_stage_lod_numbers(&state->samplers[stage], numbers);
		ux = dtdx[stage][0] * numbers[0];
		vx = dtdx[stage][1] * numbers[1];
		uy = dtdy[stage][0] * numbers[0];
		vy = dtdy[stage][1] * numbers[1];
		rho = ux * ux + vx * vx > uy * uy + vy * vy ? ux * ux + vx * vx : uy * uy + vy * vy;
		/* port_stage_lod's reads of half_log: the bias's test, then the
		   level of a minified stage that reads its levels */
		if (numbers[2] != 0.0f || (numbers[5] > 0.5f && (numbers[6] > 0.5f || rho > 1.0f)))
			half_log = rho == 0.0f ? -INFINITY : 0.5f * log2f(rho);
		else
			++*skipped;
		lods[stage] = port_stage_lod(rho, half_log, numbers);
		if (lods[stage] > 0.25f)
			past = 1;
	}
	return past;
}

/* the plain form, and the check of both (mode 0 or 2), out of the
   default's way */
static __attribute__((noinline)) int port_pixel_lods_other(int mode, struct port_pixel_state const *state,
	float const dtdx[4][4], float const dtdy[4][4], float lods[PORT_TEXTURE_STAGES])
{
	int past = port_pixel_lods_one(state, dtdx, dtdy, lods);
	if (mode == 2)
	{
		unsigned skipped = 0;
		float read[PORT_TEXTURE_STAGES];
		int past_read = port_pixel_lods_read(state, dtdx, dtdy, read, &skipped);
		unsigned long compared = __atomic_add_fetch(&port_lods_counts[0], 1, __ATOMIC_RELAXED), different = 0;
		__atomic_add_fetch(&port_lods_counts[2], skipped, __ATOMIC_RELAXED);
		if (past_read != past || memcmp(read, lods, sizeof(read)) != 0)
			different = __atomic_add_fetch(&port_lods_counts[1], 1, __ATOMIC_RELAXED);
		if ((different && different <= 20) || (compared & 0xfffffu) == 0)
			port_lods_report("");
	}
	return past;
}

int port_pixel_lods(struct port_pixel_state const *state, float const dtdx[4][4], float const dtdy[4][4],
	float lods[PORT_TEXTURE_STAGES])
{
	int mode = port_lods_mode();
	unsigned skipped = 0;
	if (mode == 1)
		return port_pixel_lods_read(state, dtdx, dtdy, lods, &skipped);
	return port_pixel_lods_other(mode, state, dtdx, dtdy, lods);
}

/* the plain form: the logarithm at every stage */
static int port_pixel_lods_one(struct port_pixel_state const *state, float const dtdx[4][4], float const dtdy[4][4],
	float lods[PORT_TEXTURE_STAGES])
{
	DWORD stage;
	int past = 0;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		float numbers[8], ux, vx, uy, vy, rho;
		/* a cube map or a dot-product read has its level at each pixel
		   (port_lookup_lod) */
		if (port_pixel_mode_looks_up(state->texture_modes[stage]))
		{
			lods[stage] = 0.0f;
			continue;
		}
		port_stage_lod_numbers(&state->samplers[stage], numbers);
		ux = dtdx[stage][0] * numbers[0];
		vx = dtdx[stage][1] * numbers[1];
		uy = dtdy[stage][0] * numbers[0];
		vy = dtdy[stage][1] * numbers[1];
		rho = ux * ux + vx * vx > uy * uy + vy * vy ? ux * ux + vx * vx : uy * uy + vy * vy;
		/* log2f of 0 is minus infinity, given at once (the library's way to it
		   is a slow path that sets the error flags; rho is never -0, a sum of
		   squares) */
		lods[stage] = port_stage_lod(rho, rho == 0.0f ? -INFINITY : 0.5f * log2f(rho), numbers);
		if (lods[stage] > 0.25f)
			past = 1;
	}
	return past;
}

/* the steps are kept as written: no multiply joined with an add (the
   shader's NoContraction decoration is the same rule) */
#pragma STDC FP_CONTRACT OFF

float port_log2(float x)
{
	uint32_t bits, mantissa_bits;
	float exponent, m, x1, p;
	memcpy(&bits, &x, sizeof(bits));
	exponent = (float)((int32_t)((bits >> 23) & 0xffu) - 127);
	mantissa_bits = (bits & 0x7fffffu) | 0x3f800000u;
	memcpy(&m, &mantissa_bits, sizeof(m));
	/* log2(m) for m in [1, 2), by the polynomial (graphics.h) */
	x1 = m - 1.0f;
	p = PORT_LOG2_P6;
	p = p * x1 + PORT_LOG2_P5;
	p = p * x1 + PORT_LOG2_P4;
	p = p * x1 + PORT_LOG2_P3;
	p = p * x1 + PORT_LOG2_P2;
	p = p * x1 + PORT_LOG2_P1;
	p = p * x1 + PORT_LOG2_P0;
	return exponent + x1 * p;
}

void port_pixel_lods_at(struct port_pixel_state *state, struct port_lod_planes const *planes, float column,
	float row, float lods[PORT_TEXTURE_STAGES])
{
	float across = column - planes->q[3], down = row - planes->q[4];
	/* (one quotient a pixel: w, and every place and change a product with
	   it; the shader has its w for the depth from the same steps) */
	float w = 1.0f / ((planes->q[0] + planes->q[1] * across) + planes->q[2] * down);
	DWORD stage;
	/* the coordinates a cube map or a dot-product read needs at the pixel,
	   with their changes (graphics_lod.h's value: the steps below) */
	state->point_set = 0;
	if (planes->needs)
	{
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		{
			int c;
			if (!(planes->needs & (1u << stage)))
				continue;
			for (c = 0; c < 4; c++)
			{
				float value[3];
				port_lodc_value(planes->p[stage][c], across, down, w, planes->q[1], planes->q[2], value);
				state->point[stage][0][c] = value[0];
				state->point[stage][1][c] = value[1];
				state->point[stage][2][c] = value[2];
			}
		}
		state->point_set = 1;
	}
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		float numbers[8], change[2][2], ux, vx, uy, vy, a, b, rho;
		int k;
		if (!(planes->stages & (1u << stage)))
			continue;
		port_stage_lod_numbers(&state->samplers[stage], numbers);
		for (k = 0; k < 2; k++)
		{
			float const *plane = planes->p[stage][k];
			float p = (plane[0] + plane[1] * across) + plane[2] * down;
			float t = p * w;
			change[k][0] = (plane[1] - t * planes->q[1]) * w;
			change[k][1] = (plane[2] - t * planes->q[2]) * w;
		}
		ux = change[0][0] * numbers[0];
		vx = change[1][0] * numbers[1];
		uy = change[0][1] * numbers[0];
		vy = change[1][1] * numbers[1];
		a = ux * ux + vx * vx;
		b = uy * uy + vy * vy;
		rho = a > b ? a : b;
		lods[stage] = port_stage_lod(rho, 0.5f * port_log2(rho), numbers);
	}
}

/* how a pixel reads a stage of port_pixel_spreads: the count, their level
   and the step they lie along, from the coordinates' changes
   port_pixel_lods_at left at the pixel; one read at the stage's level for
   a triangle without planes */
static unsigned port_spread_of(struct port_pixel_state const *state, DWORD stage, float const numbers[8], DWORD most,
	float *lod, float step[2])
{
	float const *x = state->point[stage][1], *y = state->point[stage][2];
	float ux, vx, uy, vy, a, b, rho, shorter, least;
	unsigned count = 1, k;
	*lod = state->lods[stage];
	step[0] = step[1] = 0.0f;
	if (!state->point_set)
		return 1;
	ux = x[0] * numbers[0];
	vx = x[1] * numbers[1];
	uy = y[0] * numbers[0];
	vy = y[1] * numbers[1];
	a = ux * ux + vx * vx;
	b = uy * uy + vy * vy;
	rho = a > b ? a : b;
	shorter = a > b ? b : a;
	if (rho > 1.0f)
		for (k = 1; k < most; k++)
			count += rho > (float)(k * k) * shorter;
	least = rho * (1.0f / (float)(most * most));
	least = shorter > least ? shorter : least;
	*lod = port_stage_lod(least, 0.5f * port_log2(least), numbers);
	if (count > 1)
	{
		step[0] = a > b ? x[0] : y[0];
		step[1] = a > b ? x[1] : y[1];
	}
	return count;
}

#pragma STDC FP_CONTRACT DEFAULT

int port_pixel_triangle(struct port_pixel_state *state, float const dtdx[4][4], float const dtdy[4][4])
{
	state->point_set = 0;
	return port_pixel_lods(state, dtdx, dtdy, state->lods);
}

/* the depth test: the compare functions the alpha test has, the pixel's
   depth against the 24 bits above the stencil byte */
int port_pixel_depth_passes(struct port_pixel_state const *state, DWORD depth, DWORD word)
{
	return port_compare(state->depth_function, depth, word >> 8);
}

/* the stencil test: the reference against the word's low byte, both
   through the mask, the reference on the compare's left */
int port_pixel_stencil_passes(struct port_pixel_state const *state, DWORD word)
{
	return port_compare(state->stencil_function, state->stencil_reference & state->stencil_mask,
		word & state->stencil_mask);
}

/* a stencil operation: the game's two (render_state_set_stencil_mode: keep, 0x1e00, and
   replace with the reference, 0x1e01) and the others of the public OpenGL
   numbers the graphics unit takes as they are (zero; one more or less,
   stopping at the ends or going round; every bit turned) */
DWORD port_pixel_stencil_word(struct port_pixel_state const *state, DWORD operation, DWORD word)
{
	DWORD old = word & 0xff, value;
	switch (operation)
	{
	case D3DSTENCILOP_REPLACE: value = state->stencil_reference; break;
	case 0: value = 0; break;
	case 0x1e02: value = old < 255 ? old + 1 : 255; break;
	case 0x1e03: value = old > 0 ? old - 1 : 0; break;
	case 0x150a: value = ~old; break;
	case 0x8507: value = old + 1; break;
	case 0x8508: value = old - 1; break;
	default: return word;                       /* keep (D3DSTENCILOP_KEEP), and any other */
	}
	return (word & ~state->stencil_write_mask) | (value & state->stencil_write_mask);
}

/* ---- the draw's pixel program, compiled once a draw ----

   port_pixel_shade above interprets the draw's program at every pixel: it
   decodes each combiner stage's input and output words, converts the
   stage's constants, the fog colour and the blend colour from their words,
   works out the stages' level-of-detail numbers from their samplers and
   copies a sampler for each texture level it reads, pixel after pixel. A
   plan does all of that once a draw (port_pixel_plan_begin, from
   graphics_raster.c's port_raster):

   - each general stage's eight inputs as the register (or the stage's own
     constant, held in a slot of its own) each part reads and the input's
     mapping as three lane steps; the colour half and the alpha half side
     by side, the colour in the first three lanes of one vector and the
     alpha in the fourth, so a stage's products, sums, choices, scales and
     clamps are one step for both; its writes as lane masks, in the order
     the stage writes them;
   - the final combiner's seven inputs, decoded;
   - the stages' constants, the final combiner's, the fog colour and the
     blend colour as floats;
   - each stage's level-of-detail numbers (port_stage_lod_numbers');
   - each level of a flat texture as a sampler of its own, with its swizzle's
     masks and how its texels are read.

   A pixel then goes through the same single-precision steps on the same
   values in the same order as the interpreter's, so every value it keeps is
   the interpreter's, bit for bit. The input mappings, the one place the
   steps are written another way (a lane step for each of the eight
   mappings), are exact case by case:

     mapping       interpreter          plan: kept, sign, times, plus
     0 unsigned    c                    c, -, 1, -0
     1 inverted    1 - c                c, -, -1, 1
     2 expanded    2 * c - 1            c, -, 2, -1
     3 negated     -2 * c + 1           c, -, -2, 1
     4 half bias   c - 0.5              c, -, 1, -0.5
     5 negated     -c + 0.5             c, flipped, 1, 0.5
     6 signed      v                    v, -, 1, -0
     7 negated     -v                   v, flipped, 1, -0

   (c the value clamped to 0 to 1, v the value as it is). Multiplying by 1,
   -1, 2 or -2 is exact; x - y is x + (-y) by the rules of the arithmetic,
   zeros' signs included; adding -0 leaves any value as it is; a sign
   flipped is a sign flipped (not-a-number included, as the interpreter's
   unary minus), and a product with a not-a-number gives that not-a-number
   back as the interpreter's subtraction does.

   HALO2_PORT_PIXEL_PLAN: unset or 1, the plan (the default); 0, the
   interpreter alone (the reference); check, both at every pixel, compared
   bit for bit (the level of detail at the pixel, the colour, the alpha
   test's and the blend's result, the bytes written), the plan's kept, the
   counts on the error output ("graphics: pixel plan check: ..."). */

/* graphics.h declares the plan's calls and the spans' switch (the part
   headed "spans" below) */

#define PORT_PLAN_BANDS 64          /* graphics_raster.c's PORT_RASTER_BANDS */
#define PORT_PLAN_C0(stage) (16 + 2 * (stage))
#define PORT_PLAN_C1(stage) (17 + 2 * (stage))
#define PORT_PLAN_FINAL_C0 32
#define PORT_PLAN_FINAL_C1 33
#define PORT_PLAN_SLOTS 34

/* the results a stage's write takes: its products, its sum, or a
   product's blue in every lane (a dot product's blue into the alpha) */
enum { PORT_PLAN_AB, PORT_PLAN_CD, PORT_PLAN_SUM, PORT_PLAN_AB_BLUE, PORT_PLAN_CD_BLUE };

/* an input: the slot whose colour (or alpha in each part) the colour lanes
   read, and the slot and lane (the alpha, 3, or the blue, 2) the alpha
   lane reads */
struct port_plan_input
{
	unsigned char color_slot, color_alpha, alpha_slot, alpha_lane;
	/* the same read in fewer steps (each the same bits): 1 when the colour
	   lanes and the alpha lane read one register's colour and alpha (the
	   register as it is), 2 when they read one register's alpha (it in
	   every lane), else 0; and whether every lane, or none, is clamped,
	   and whether no lane's sign is flipped */
	unsigned char whole, clamp_all, clamp_none, negate_none;
};

struct port_plan_write
{
	port_ivec lanes;
	unsigned slot, source;
};

/* an input's part as a span reads it (port_plan_read's steps for one
   lane): the slot and part it reads, whether it is clamped and its sign
   flipped (its factor and addend: the stage's span_factor and span_bias) */
struct port_span_part
{
	unsigned char slot, part, clamp, negate;
};

struct port_plan_stage
{
	/* the four inputs' mappings lane by lane: clamped or not, the sign
	   flipped or not, then a factor and an addend */
	port_ivec clamp[4], negate[4];
	port_vec factor[4], bias[4];
	/* the outputs' scale (port_scale_bias, port_scale_factor) lane by
	   lane, and the lanes whose sum is the multiplexer's choice */
	port_vec scale_bias, scale_factor;
	port_ivec mux;
	struct port_plan_write write[8];
	struct port_plan_input input[4];
	int need_ab, need_cd, need_sum, ab_dot, cd_dot, muxes, writes;
	/* a write takes the stage's AB (or its blue), its CD: the products are
	   scaled for the writes only when one does */
	int keep_ab, keep_cd;
	/* the inputs that read constants alone (the zero register, the stage's
	   constants) as they come out of their mappings, and the products of
	   two such: worked out once a draw, by the same steps on the same
	   values, on the thread whose floating-point environment the drawing
	   threads take */
	port_vec known_value[4], ab_value, cd_value;
	int known[4], ab_known, cd_known;
	/* each input's four parts as a span reads them; the numbers a span
	   takes, each in every lane (an input's factor and addend, the
	   outputs' scale, the known inputs and products) */
	struct port_span_part span[4][4];
	port_vec span_factor[4][4], span_bias[4][4], span_scale_bias[4], span_scale_factor[4];
	port_vec span_known[4][4], span_ab[4], span_cd[4];
};

/* a final combiner input: a slot's colour (or alpha in each part), zero,
   V1 + R0 or E times F; inverted or not */
enum { PORT_PLAN_FINAL_SLOT, PORT_PLAN_FINAL_ZERO, PORT_PLAN_FINAL_SUM, PORT_PLAN_FINAL_EF };

struct port_plan_final_input
{
	unsigned char kind, slot, alpha, invert;
};

/* how a level's texel is read: port_texel itself, rows at the pitch, the
   swizzled order with the masks below, compressed blocks */
enum { PORT_PLAN_READ_TEXEL, PORT_PLAN_READ_ROWS, PORT_PLAN_READ_SWIZZLED, PORT_PLAN_READ_BLOCKS };

struct port_plan_band;
struct port_plan_level;
struct port_kept_level;

/* a level's read at u, v in texels (port_sample's: the nearest texel, or
   the four around it weighed), made for the level's way of reading and
   its texel format, so neither is decided again at each texel */
typedef port_vec (*port_plan_reader)(struct port_plan_level const *l, float u, float v, struct port_plan_band *b,
	DWORD stage);

/* four or eight pixels' reads of their levels as 32-bit words (the part
   headed "a span's pixels side by side from end to end", at the end): each lane's four
   texels together, a volume's second four PORT_WIDE_MOST_LANES further on;
   with POINT the first alone */
#define PORT_WIDE_MOST_LANES 8
struct port_wide_places;
struct port_wide_tile;
struct port_plan_level;
struct port_plan_texture;
typedef void (*port_wide_fetch)(struct port_plan_level const *const levels[], struct port_wide_places const *at,
	int how, struct port_wide_tile *tiles, uint32_t t[][4], unsigned lanes);
typedef void (*port_wide_fetch_volume)(struct port_plan_texture const *texture,
	struct port_plan_level const *const levels[], struct port_wide_places const *at, int point,
	uint32_t t[][4], unsigned lanes);

struct port_plan_level
{
	struct port_sampler s;           /* port_sampler_level_of's copy (its level table is not filled) */
	port_vec border;                 /* the border colour's four parts */
	float width, height;             /* the level's size as floats */
	int read;
	DWORD swizzle_mask, swizzle_common, swizzle_out, swizzle_extra;
	port_plan_reader point, bilinear;
	/* 1 when the level's 8888 texels are worked out four parts at once
	   (port_plan_bytes_four: rows or the swizzled order, the draw's SSE
	   unit rounding to the nearest) */
	int bytes_four;
	/* what a whole texel is and'ed with (the size less one where it wraps
	   and is a power of two, else every bit); and the level's numbers four
	   together, so a span's levels' are turned to a number a vector: what a
	   coordinate is multiplied by for texels (the size, or 1 for a texture
	   whose coordinates are texels) and those two words' bits; the last
	   texel across, down and (a volume's) deep, and the depth's own word;
	   the depth. volume_at: where the level starts in its texture's three
	   tables of places (port_wide_volume) */
	DWORD wrap_u, wrap_v;
	float __attribute__((aligned(16))) wide_a[4];
	int wide_b[4];
	float wide_c[4];
	unsigned short volume_at[3];
	/* the first of the four block slots the level's compressed blocks take
	   (port_plan_band's palettes and alphas): 4 for an odd level, 0 for an
	   even one, so the two levels a pixel weighs keep their blocks apart */
	unsigned slots;
	/* the level's texels kept worked out (port_kept_of): NULL, no band has
	   asked yet; port_kept_none, the draw reads the memory */
	struct port_kept_level const *kept;
};

#define PORT_WIDE_VOLUME 512   /* a volume side's texels over its levels, at most */

struct port_plan_texture
{
	/* the stage's flat reads (mode 1 or 9 on a texture that is no cube
	   map and no depth texture) go through the levels below */
	int fast;
	float numbers[8];                /* port_stage_lod_numbers' */
	struct port_plan_level level[PORT_SAMPLER_LEVELS];
	/* a cube map's reads (modes 3, 11 and 12) through each face's levels
	   (port_sampler_face_level's: the face's bytes, the edges clamped) */
	int cube_fast;
	struct port_plan_level faces[6][PORT_SAMPLER_LEVELS];
	/* the stage's reads as words (neither: it is off, or goes pixel by
	   pixel), whether every alpha they give is 1, and how many of the
	   parts, from the red on, are the red (0: they differ); and a swizzled
	   volume's places: each level's columns, rows and slices spread to
	   their own bits of a texel's place */
	port_wide_fetch fetch;
	port_wide_fetch_volume fetch_volume;
	int alpha_one, grey;
	/* a light's depth map whose compared texels the lanes read side by side
	   (PORT_W(shadow)): 1, and the masks its whole texels are and'ed with
	   (as a level's wrap_u and wrap_v) */
	int shadow;
	int shadow_wrap[2];
	/* the parts the eight-pixel combiners read (a bit each), and those
	   with the parts that are copies or 1; every one where the
	   combiners run another way */
	int parts, held;
	/* those of PARTS that are no copy of another and not 1 */
	int own;
	/* the parts a later stage's dot product reads of this stage's texel (a
	   bit each), whatever the combiners read */
	int fed;
	/* the address modes past the clamp and the wrap on a power of two: 1,
	   the border along u; 2, along v; 8, along a volume's w; 4, one the
	   lanes leave to port_wide_edges (the mirror, wrap on any other size) */
	int edges;
	/* the same texels whatever the level of detail says: one level alone,
	   read under the same filter near and far */
	int any_level;
	/* the largest squared change a pixel (rho) with which the stage is
	   surely not minified (0: never sure) */
	float near_most;
	/* the reads a pixel takes at most along its longer side
	   (port_pixel_spreads' stages; else 1) */
	unsigned most;
	/* one more than an earlier flat stage of the same NUMBERS (0: none):
	   where their coordinates' planes are the same too, so are their
	   levels */
	int like;
	/* 1 where the levels are rows of 32-bit texels with an alpha, 2 of such
	   without one, else 0 (port_wide8_beside) */
	int rows_words;
	/* which reads port_wide8_flat takes, where no texel is the border: 1,
	   every level (of a cube map every face's) is compressed blocks; 2,
	   32-bit texels, a palette's indices or greys in the swizzled order; 3,
	   32-bit texels in rows (rows_words); 0, none */
	int flat;
	/* a span that takes several reads a pixel takes them together
	   (port_wide8_flat_spread) */
	int together;
	uint32_t volume[3][PORT_WIDE_VOLUME];
};

/* a compressed block's palette (port_block_texel's values): its four
   colours (the fourth part 1, or 0 for a 1-bit format's transparent
   entry), kept with the two end colours' bytes it comes from; and an
   interpolated alpha's eight values with its two end bytes. A drawing
   thread keeps eight of each a stage (by the level, odd or even, as
   port_plan_level's slots say; then by the block's column and row, odd or
   even), and works one out again whenever a block's end bytes are not the
   kept ones, so what it gives is always what those bytes give */
struct port_plan_palette
{
	port_vec colors[4];
	DWORD ends;
	int valid;
};

struct port_plan_alphas
{
	float values[8];
	DWORD ends;
	int valid;
};

/* a span's levels are a vector a stage, and after the four stages' three
   more a stage for those that take several reads: each lane's count (a
   whole number), and its step along u and along v (graphics_raster.c's
   PORT_RASTER_CARRY_LEVELS has room for them all) */
#define PORT_PIXEL_LEVELS (4 * PORT_TEXTURE_STAGES)
#define PORT_PIXEL_SPREAD(stage) (PORT_TEXTURE_STAGES + 3 * (stage))

/* a drawing thread's own (on cache lines of its own): the registers
   (with the draw's constants in their slots), the blocks' palettes and,
   under the check, the interpreter's copy of the state and what the check
   found */
#define PORT_SPAN 4                  /* the pixels a span shades together */
#define PORT_SPAN_INPUTS 7           /* V0, V1, the fog register, T0 to T3 */

struct __attribute__((aligned(64))) port_plan_band
{
	port_vec r[PORT_PLAN_SLOTS];
	struct port_plan_palette palettes[PORT_TEXTURE_STAGES][8];
	struct port_plan_alphas alphas[PORT_TEXTURE_STAGES][8];
	struct port_pixel_state shadow;
	struct port_pixel_counts shadow_counts;
	unsigned long compared, colour_different, lod_different, finish_different, bytes_compared, bytes_different;
	/* the span's registers, each part of each a vector of the span's
	   pixels (s[slot][part][pixel]), with the draw's constants in their
	   slots; each pixel's inputs as port_pixel_plan_span_pixel left them
	   (V0, V1, the fog register, T0 to T3: four parts each); and, under the
	   check, each pixel's colour from the interpreter */
	port_vec s[PORT_PLAN_SLOTS][4];
	/* the machine code's working values, right after the span's registers
	   (the code reaches both from one address): AB, CD and the sum's four
	   parts, then the final combiner's four parts; and, under the code's
	   check, the registers as the span found them and what the check
	   found */
	port_vec span_work[16];
	port_vec span_saved[PORT_PLAN_SLOTS][4];
	unsigned long code_compared, code_different;
	port_vec span_in[PORT_SPAN_INPUTS][PORT_SPAN];
	float span_reference[PORT_SPAN][4];
	/* the triangle's planes as port_pixel_plan_lods_at reads them, set out
	   once a triangle by port_pixel_plan_lods_triangle: a stage a lane (its
	   planes of u and v over w, 0 for a stage with no planes, and its texel
	   scale), and for each stage whose coordinates a cube map or
	   dot-product read needs, each plane number of its four coordinates
	   side by side (a coordinate a lane) */
	port_vec lod_p0[2], lod_p1[2], lod_p2[2], lod_n0, lod_n1;
	port_vec need_p[PORT_TEXTURE_STAGES][3];
	/* each cube map stage's (mode 3) rho and half its base 2 logarithm at
	   the pixel, as port_pixel_plan_lods_at left them */
	float cube_rho[PORT_TEXTURE_STAGES], cube_half[PORT_TEXTURE_STAGES];
	/* the palette and alpha slots made valid since the band's last start
	   (bit 8 * stage + slot), the only ones port_pixel_plan_band has to
	   clear */
	unsigned palettes_made, alphas_made;
};

/* a bit for each stage's eight slots in one 32-bit mask */
typedef char port_plan_made_fits[PORT_TEXTURE_STAGES * 8 <= 32 ? 1 : -1];

/* a band's span of pixels waiting for their levels of detail
   (port_pixel_plan_span_wait keeps each pixel's inputs; then
   port_pixel_plan_span_lods works out the span's levels at once, a pixel
   a lane): each pixel's inputs, and its coordinates for the reads that
   need them (as port_pixel_plan_lods_at sets the point). Kept beside the
   bands, not in them, so it moves nothing in the band's layout. */
struct __attribute__((aligned(64))) port_plan_wait
{
	port_vec point[PORT_SPAN][PORT_TEXTURE_STAGES][3];
	float diffuse[PORT_SPAN][4], specular[PORT_SPAN][4], texture[PORT_SPAN][4][4];
	float fog[PORT_SPAN];
	unsigned long spans, redone;      /* the spans worked out at once; those redone pixel by pixel */
};

/* the inputs a draw's spans read (port_pixel_plan_wide's bits after the
   first; graphics_raster.c's PORT_RASTER_WIDE_...): the first colour, the
   second, and each stage's third coordinate */
#define PORT_WIDE_READS_V0 2u
#define PORT_WIDE_READS_V1 4u
#define PORT_WIDE_READS_R 16u

/* a band's registers for eight pixels (port_plan_band's s at twice the
   width, the sixteen a program names), and the values its code keeps
   beside them */
#define PORT_WIDE_KEPT 48
static struct __attribute__((aligned(64))) port_wide_register
{
	float s[16][4][PORT_WIDE_MOST_LANES];
	float kept[PORT_WIDE_KEPT][PORT_WIDE_MOST_LANES];
} port_wide_registers[PORT_PLAN_BANDS];

struct port_pixel_plan
{
	int check, nearest, program, fog, looks_up, mux_msb;
	/* every stage port_plan_textures reads is a flat texture through the
	   plan's reads (mode 1, its sampler's fast form) */
	int flat;
	DWORD count;
	/* the stages that read a cube map at their own coordinates (mode 3, the
	   sampler on): port_pixel_plan_lods_at works out their level of
	   detail's numbers */
	DWORD cube_lods;
	/* the texture stages whose mode reads or sets anything, in order */
	DWORD used[PORT_TEXTURE_STAGES], used_count;
	port_vec fog_color, blend_color;
	struct port_plan_stage stages[8];
	struct port_plan_final_input final[6];   /* E, F, A, B, C, D */
	unsigned g_slot, g_lane, g_invert;
	int v1_invert, r0_invert, sum_clamp;
	/* the final combiner's inputs that read constants alone, worked out
	   once a draw (as port_plan_known_of's), A times B plus (1 - A) times C
	   when all three are such, and whether any input reads V1 + R0 or E
	   times F */
	port_vec final_value[6], abc_value;
	int final_known[6], abc_known, needs_sum, needs_ef;
	struct port_plan_texture textures[PORT_TEXTURE_STAGES];
	/* (the bands' own parts are port_plan_bands below, one a band for every
	   plan) */
	/* the draw's constants in their slots (the slots from PORT_PLAN_C0(0)
	   on), which each band copies into its own */
	port_vec constants[PORT_PLAN_SLOTS];
	int busy;
	unsigned long draws;
	/* the draw's pixels go through the combiners a span at a time (a pixel
	   program, and HALO2_PORT_PIXEL_SPAN not 0); the registers below 16 a
	   span sets to 0 first (a bit each: those the program reads, but not
	   V0, V1, the fog register and T0 to T3, which the span's inputs set
	   whole; R0 always, whose alpha alone they set) */
	int spans;
	unsigned span_zero;
	port_vec span_final[6][4], span_abc[4];
	/* a span's levels of detail are worked out for its pixels at once
	   (HALO2_PORT_PIXEL_SPAN_LODS not 0, and the draw's pixels go a span at
	   a time) */
	int span_lods;
	/* how the draw's spans go side by side (port_plan_wide_of; 3, with
	   dot-product stages among them), the inputs they read
	   (PORT_WIDE_READS_...), the texture registers no stage sets, which
	   start at 0; and the combiners as machine code for eight pixels, from
	   the span's registers to its colours (NULL: none) */
	int wide;
	unsigned wide_reads, wide_zero;
	void (*code_eight)(void *s, void *colours);
	/* the stages whose texel's alpha of 0 leaves the pixel out
	   (port_plan_kill_of) */
	unsigned kill;
	/* the stages (a bit each) whose texture is one colour, and its parts
	   (port_plan_alike_of) */
	unsigned alike;
	float alike_value[PORT_TEXTURE_STAGES][4];
	/* the draw leaves a pixel's colour as it was where one of its texels,
	   or one of the corners' colours, is black or has an alpha of 0
	   (port_pixel_plan_dark): 1, the parts of each texture stage's texel
	   and then of V0 and V1 (a bit each; 0: it does not say) that must all
	   be 0 for it, the stages in the order they are read, and how many of
	   them are always read */
	int dark;
	unsigned char dark_parts[PORT_TEXTURE_STAGES + 2], dark_twos[PORT_TEXTURE_STAGES];
	DWORD dark_order[PORT_TEXTURE_STAGES], dark_read;
	/* whether a dot-product read's texels depend on its level of detail,
	   which comes from the stages' coordinates and their changes at the
	   pixel */
	int points;
	/* the draw's combiners as machine code (NULL: none, the span's
	   combiners run port_span_combine), and whether each span runs both and
	   compares them (HALO2_PORT_PIXEL_CODE=check) */
	void (*code)(port_vec (*s)[4]);
	int code_check;
	/* (the draws given code and left to the combiners are counted over every
	   plan, port_code_draws_all and port_code_refused_all) */
};

/* the bands' own parts, one for each band, shared by every plan: with a
   set a plan, a band's thread would work in other memory at every draw,
   and each plan in the pool would cost a million bytes more. A band is
   drawn by one thread at a time, a draw after the other
   (graphics_raster.c: a shared draw's band, a queued draw's band in the
   band's order, and a draw drawn at once only when no queued draw is
   left), and port_pixel_plan_band sets a band's part for the draw before
   any pixel of it: the constants, the palettes' flags and, under the
   check, the interpreter's state. What a draw leaves there no later draw
   reads. The checks' counts in a band's part only grow, and the totals are
   their sums, so no count is lost that a band adds for a later draw. */
static struct port_plan_band port_plan_bands[PORT_PLAN_BANDS];

/* one plan: a draw inside a draw (or a draw on another thread at the same
   time) finds it busy and is interpreted */
static struct port_pixel_plan port_plan;
/* the plans of the queued draws graphics_raster.c draws band by band,
   several at once (its PORT_PIPE_DRAWS). Draw n takes plan n modulo the
   draws in flight (64, HALO2_PORT_RASTER_FLIGHT asks for others), the plan
   of a draw done before it is begun. Each is a plan as the one above, the
   draw's own, with a region of machine code of its own (PORT_CODE_REGIONS
   below), so a draw's code stays while it is drawn. A plan is 0.3 million
   bytes, and one no draw takes is never touched. */
#define PORT_PLAN_POOL 128
static struct port_pixel_plan port_plan_pool[PORT_PLAN_POOL];
/* the draws given a plan, and those given machine code and left to the
   combiners, over every plan (the checks' lines count them) */
static unsigned long port_plan_draws_all, port_code_draws_all, port_code_refused_all;
/* the bands' waiting spans (the band's, whichever plan its draw has: a
   band draws one draw at a time) */
static struct port_plan_wait port_plan_waits[PORT_PLAN_BANDS];

/* a number's low 8 bits spread to the even bits (port_spread_bits' value) */
static unsigned short port_plan_spread8[256];

__attribute__((constructor)) static void port_plan_tables(void)
{
	DWORD i;
	for (i = 0; i < 256; i++)
		port_plan_spread8[i] = (unsigned short)port_spread_bits(i);
}

/* port_spread_bits for a number below 65536 */
static inline __attribute__((always_inline)) DWORD port_plan_spread(DWORD v)
{
	return (DWORD)port_plan_spread8[v & 0xff] | ((DWORD)port_plan_spread8[(v >> 8) & 0xff] << 16);
}

/* (the last counts of the plan's check and of the machine code's) */
static void port_plan_last_report(void);
static int port_plan_last_told;

int port_pixel_plan_mode(void)
{
	static int mode = -1;
	if (mode < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_PLAN");
		int got = !asked || strcmp(asked, "0") != 0 ? 1 : 0;
		if (asked && strcmp(asked, "check") == 0)
			got = 2;
		if (got == 2)
			port_pixel_at_end(port_plan_last_report, &port_plan_last_told);
		mode = got;
	}
	return mode;
}

/* HALO2_PORT_PIXEL_SPAN: unset or 1, a draw's pixels go through the plan's
   combiners a span (PORT_SPAN pixels of a row) at a time; 0, one pixel at
   a time */
int port_pixel_span_mode(void)
{
	static int mode = -1;
	if (mode < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_SPAN");
		mode = asked && strcmp(asked, "0") == 0 ? 0 : 1;
	}
	return mode;
}

/* HALO2_PORT_PIXEL_SPAN_LODS: unset or 1, a span's levels of detail are
   worked out for its pixels at once when its last pixel has come, and its
   textures read then (port_pixel_plan_span_lods); 0, each pixel's level as
   it comes, its textures right after */
static int port_pixel_span_lods_mode(void)
{
	static int mode = -1;
	if (mode < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_SPAN_LODS");
		mode = asked && strcmp(asked, "0") == 0 ? 0 : 1;
	}
	return mode;
}

/* HALO2_PORT_PIXEL_FLAT: unset or 1, a draw whose texture stages are all
   flat textures through the plan's reads takes the stages' loop's flat
   form (port_plan_textures_flat); 0, the loop (the plan's check,
   HALO2_PORT_PIXEL_PLAN=check, compares either with the interpreter) */
static int port_plan_flat_mode(void)
{
	static int mode = -1;
	if (mode < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_FLAT");
		mode = asked && strcmp(asked, "0") == 0 ? 0 : 1;
	}
	return mode;
}

/* HALO2_PORT_PIXEL_WRAP: unset or 1, the bilinear readers bring a
   coordinate the wrap mode takes back into a level whose size is a power
   of two there before they choose how to read the four texels
   (port_plan_bilinear_of); 0, they read it at the level's edge. Set when a
   draw's plan begins (port_pixel_plan_begin) */
static int port_plan_wrap_value = -1;

static int port_pixel_wrap_mode(void)
{
	if (port_plan_wrap_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_WRAP");
		port_plan_wrap_value = asked && strcmp(asked, "0") == 0 ? 0 : 1;
	}
	return port_plan_wrap_value;
}

/* 1 when lrintf (the x87 unit's rounding on the 32-bit host) and a float
   added to 2^23 (the unit floats are added in) both round to the nearest,
   ties to even: the start-up's rounding, which the game keeps */
int port_pixel_rounds_nearest(void)
{
	volatile float half = 2.5f, odd = 3.5f, big = 8388608.0f;
	float a = half, b = odd, c = big;
	return lrintf(a) == 2 && lrintf(b) == 4 && (a + c) - c == 2.0f && (b + c) - c == 4.0f;
}

/* lrintf of a value from 0 to 255 or not a number: with both units
   rounding to the nearest, the value added to 2^23 and taken off again is
   the nearest whole number, ties to even, as lrintf gives it, and a
   not-a-number converts to the same 0x80000000 */
static inline __attribute__((always_inline)) long port_plan_lrint(struct port_pixel_plan const *plan, float x)
{
	if (plan->nearest)
		return (long)((x + 8388608.0f) - 8388608.0f);
	return lrintf(x);
}

static inline __attribute__((always_inline)) port_vec port_vselect(port_ivec take, port_vec a, port_vec b)
{
	return (port_vec)((take & (port_ivec)a) | (~take & (port_ivec)b));
}

static unsigned port_plan_slot(unsigned reg, DWORD stage)
{
	return reg == PORT_REG_C0 ? PORT_PLAN_C0(stage) : reg == PORT_REG_C1 ? PORT_PLAN_C1(stage) : reg;
}

/* an input's mapping on one lane (the table at the head of this part) */
static void port_plan_mapping(struct port_plan_stage *st, int k, int lane, unsigned mapping)
{
	static const float factors[8] = { 1.0f, -1.0f, 2.0f, -2.0f, 1.0f, 1.0f, 1.0f, 1.0f };
	static const float addends[8] = { -0.0f, 1.0f, -1.0f, 1.0f, -0.5f, 0.5f, -0.0f, -0.0f };
	mapping &= 7;
	st->clamp[k][lane] = mapping < 6 ? -1 : 0;
	st->negate[k][lane] = mapping == 5 || mapping == 7 ? (int)0x80000000u : 0;
	st->factor[k][lane] = factors[mapping];
	st->bias[k][lane] = addends[mapping];
}

/* a general stage's words to its plan */
static void port_plan_stage_of(struct port_plan_stage *st, D3DPIXELSHADERDEF const *def, DWORD i)
{
	DWORD rgb_in = def->PSRGBInputs[i], alpha_in = def->PSAlphaInputs[i];
	DWORD rgb_out = def->PSRGBOutputs[i], alpha_out = def->PSAlphaOutputs[i];
	unsigned c_ab = (rgb_out >> 4) & 15, c_cd = rgb_out & 15, c_sum = (rgb_out >> 8) & 15;
	unsigned a_ab = (alpha_out >> 4) & 15, a_cd = alpha_out & 15, a_sum = (alpha_out >> 8) & 15;
	unsigned c_map = (rgb_out >> 15) & 7, a_map = (alpha_out >> 15) & 7, slot, source;
	signed char from[16][4];
	int k, lane;
	memset(st, 0, sizeof(*st));
	for (k = 0; k < 4; k++)
	{
		unsigned cb = (rgb_in >> (24 - 8 * k)) & 0xff, ab = (alpha_in >> (24 - 8 * k)) & 0xff;
		st->input[k].color_slot = (unsigned char)port_plan_slot(cb & 15, i);
		st->input[k].color_alpha = (unsigned char)((cb >> 4) & 1);
		st->input[k].alpha_slot = (unsigned char)port_plan_slot(ab & 15, i);
		st->input[k].alpha_lane = (unsigned char)((ab >> 4) & 1 ? 3 : 2);
		for (lane = 0; lane < 3; lane++)
			port_plan_mapping(st, k, lane, cb >> 5);
		port_plan_mapping(st, k, 3, ab >> 5);
		{
			struct port_plan_input *in = &st->input[k];
			in->whole = (unsigned char)(in->alpha_slot == in->color_slot && in->alpha_lane == 3 ?
				(in->color_alpha ? 2 : 1) : 0);
			in->clamp_all = (unsigned char)(st->clamp[k][0] && st->clamp[k][1] && st->clamp[k][2] && st->clamp[k][3]);
			in->clamp_none = (unsigned char)(!st->clamp[k][0] && !st->clamp[k][1] && !st->clamp[k][2] &&
				!st->clamp[k][3]);
			in->negate_none = (unsigned char)(!st->negate[k][0] && !st->negate[k][1] && !st->negate[k][2] &&
				!st->negate[k][3]);
			/* the same reads part by part, for the spans */
			for (lane = 0; lane < 4; lane++)
			{
				struct port_span_part *part = &st->span[k][lane];
				part->slot = lane < 3 ? in->color_slot : in->alpha_slot;
				part->part = (unsigned char)(lane < 3 ? (in->color_alpha ? 3 : lane) : in->alpha_lane);
				part->clamp = (unsigned char)(st->clamp[k][lane] != 0);
				part->negate = (unsigned char)(st->negate[k][lane] != 0);
				st->span_factor[k][lane] = port_vsplat(st->factor[k][lane]);
				st->span_bias[k][lane] = port_vsplat(st->bias[k][lane]);
			}
		}
	}
	/* each half works out a product its outputs or its sum keep; the
	   lanes of the half that keeps none are worked out and never kept */
	st->need_ab = c_ab || c_sum || a_ab || a_sum;
	st->need_cd = c_cd || c_sum || a_cd || a_sum;
	st->need_sum = c_sum || a_sum;
	st->ab_dot = (rgb_out & 0x2000) != 0;
	st->cd_dot = (rgb_out & 0x1000) != 0;
	for (lane = 0; lane < 4; lane++)
	{
		DWORD out = lane < 3 ? rgb_out : alpha_out;
		unsigned mapping = lane < 3 ? c_map : a_map;
		st->mux[lane] = (out & 0x4000) ? -1 : 0;
		st->scale_bias[lane] = port_scale_bias[mapping];
		st->scale_factor[lane] = port_scale_factor[mapping];
		st->span_scale_bias[lane] = port_vsplat(port_scale_bias[mapping]);
		st->span_scale_factor[lane] = port_vsplat(port_scale_factor[mapping]);
	}
	st->muxes = ((rgb_out & 0x4000) && c_sum) || ((alpha_out & 0x4000) && a_sum);
	/* the writes in the stage's order (port_combiner_write_rgb, then
	   port_combiner_write's alpha): the last write of each lane of each
	   register decides, then one masked write for each register and
	   result */
	memset(from, -1, sizeof(from));
	if (c_ab)
		for (lane = 0; lane < 3; lane++)
			from[c_ab][lane] = PORT_PLAN_AB;
	if (c_cd)
		for (lane = 0; lane < 3; lane++)
			from[c_cd][lane] = PORT_PLAN_CD;
	if (c_sum)
		for (lane = 0; lane < 3; lane++)
			from[c_sum][lane] = PORT_PLAN_SUM;
	if ((rgb_out & 0x80000) && c_ab)
		from[c_ab][3] = PORT_PLAN_AB_BLUE;
	if ((rgb_out & 0x40000) && c_cd)
		from[c_cd][3] = PORT_PLAN_CD_BLUE;
	if (a_ab)
		from[a_ab][3] = PORT_PLAN_AB;
	if (a_cd)
		from[a_cd][3] = PORT_PLAN_CD;
	if (a_sum)
		from[a_sum][3] = PORT_PLAN_SUM;
	for (slot = 1; slot < 16; slot++)
		for (source = PORT_PLAN_AB; source <= PORT_PLAN_CD_BLUE; source++)
		{
			struct port_plan_write w;
			int any = 0;
			for (lane = 0; lane < 4; lane++)
			{
				w.lanes[lane] = from[slot][lane] == (signed char)source ? -1 : 0;
				any |= w.lanes[lane] != 0;
			}
			if (!any || st->writes >= 8)
				continue;
			w.slot = slot;
			w.source = source;
			st->write[st->writes++] = w;
		}
	/* the scaled products a write keeps */
	st->keep_ab = st->keep_cd = 0;
	for (lane = 0; lane < st->writes; lane++)
	{
		if (st->write[lane].source == PORT_PLAN_AB || st->write[lane].source == PORT_PLAN_AB_BLUE)
			st->keep_ab = 1;
		if (st->write[lane].source == PORT_PLAN_CD || st->write[lane].source == PORT_PLAN_CD_BLUE)
			st->keep_cd = 1;
	}
}

static void port_plan_final_of(struct port_plan_final_input *in, unsigned byte)
{
	unsigned reg = byte & 15, alpha = (byte >> 4) & 1;
	in->alpha = (unsigned char)alpha;
	in->invert = (unsigned char)((byte >> 5) & 1);
	in->slot = (unsigned char)(reg == PORT_REG_C0 ? PORT_PLAN_FINAL_C0 : reg == PORT_REG_C1 ? PORT_PLAN_FINAL_C1 : reg);
	in->kind = reg == PORT_REG_V1R0 ? (alpha ? PORT_PLAN_FINAL_ZERO : PORT_PLAN_FINAL_SUM) :
		reg == PORT_REG_EF ? (alpha ? PORT_PLAN_FINAL_ZERO : PORT_PLAN_FINAL_EF) : PORT_PLAN_FINAL_SLOT;
}

static void port_plan_readers_of(struct port_plan_level *l);
static void port_plan_code_of(struct port_pixel_plan *plan);
static void port_plan_known_of(struct port_plan_stage *st, port_vec const *r);
static void port_plan_final_known_of(struct port_pixel_plan *plan, port_vec const *r);

/* one level of a stage's texture as the plan reads it, its sampler copy
   made (port_plan_level_of, port_plan_face_level_of) */
static void port_plan_level_finish(struct port_plan_level *l)
{
	float border[4];
	port_word_color(l->s.border, border);
	l->border = port_vload(border);
	l->width = (float)l->s.width;
	l->height = (float)l->s.height;
	l->wrap_u = l->s.address_u == 1 && !(l->s.width & (l->s.width - 1)) ? l->s.width - 1 : ~(DWORD)0;
	l->wrap_v = l->s.address_v == 1 && !(l->s.height & (l->s.height - 1)) ? l->s.height - 1 : ~(DWORD)0;
	l->wide_a[0] = l->s.linear ? 1.0f : l->width;
	l->wide_a[1] = l->s.linear ? 1.0f : l->height;
	memcpy(&l->wide_a[2], &l->wrap_u, sizeof(float));
	memcpy(&l->wide_a[3], &l->wrap_v, sizeof(float));
	l->wide_b[0] = (int)l->s.width - 1;
	l->wide_b[1] = (int)l->s.height - 1;
	l->wide_b[2] = (int)l->s.depth - 1;
	l->wide_b[3] = l->s.address_w == 1 && !(l->s.depth & (l->s.depth - 1)) ? (int)l->s.depth - 1 : -1;
	l->wide_c[0] = (float)l->s.depth;
	l->swizzle_mask = l->swizzle_common = l->swizzle_out = l->swizzle_extra = 0;
	__atomic_store_n(&l->kept, NULL, __ATOMIC_RELAXED);
	if (l->s.kind >= PORT_TEXEL_DXT1)
		l->read = PORT_PLAN_READ_BLOCKS;
	else if (!l->s.swizzled)
		l->read = PORT_PLAN_READ_ROWS;
	else if (l->s.depth > 1)
		l->read = PORT_PLAN_READ_TEXEL;
	else
	{
		/* port_swizzle's numbers for the level's size */
		DWORD wbits = port_size_bits(l->s.width), hbits = port_size_bits(l->s.height);
		DWORD common = wbits < hbits ? wbits : hbits;
		if (common > 16)
			l->read = PORT_PLAN_READ_TEXEL;
		else
		{
			l->read = PORT_PLAN_READ_SWIZZLED;
			l->swizzle_mask = (1u << common) - 1u;
			l->swizzle_common = common;
			l->swizzle_out = 2 * common;
			l->swizzle_extra = wbits > common ? 1 : hbits > common ? 2 : 0;
		}
	}
	port_plan_readers_of(l);
}

/* HALO2_PORT_PIXEL_LEVEL_SLOTS: unset or 1, a stage's odd levels keep
   their compressed blocks' palettes and alpha values in four slots of
   their own (port_plan_level's slots), so the two levels a pixel weighs
   with the linear mip filter do not put out each other's blocks; 0, every
   level in the same four. Either way a slot is worked out again whenever
   its block's end bytes are not the kept ones, so the values read are the
   same. */
static unsigned port_plan_level_slots(DWORD level)
{
	static int mode = -1;
	if (mode < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_LEVEL_SLOTS");
		mode = asked && strcmp(asked, "0") == 0 ? 0 : 1;
	}
	return mode ? (level & 1) * 4 : 0;
}

static void port_plan_level_of(struct port_plan_level *l, struct port_sampler const *s, DWORD level)
{
	port_sampler_level_of(s, level, &l->s);
	port_plan_level_finish(l);
	l->slots = port_plan_level_slots(level);
}

/* one level of one face of a cube map */
static void port_plan_face_level_of(struct port_plan_level *l, struct port_sampler const *s, DWORD level,
	size_t face_offset)
{
	port_sampler_face_level(s, level, face_offset, &l->s);
	port_plan_level_finish(l);
	l->slots = port_plan_level_slots(level);
}

static void port_plan_wide_of(struct port_pixel_plan *plan, struct port_pixel_state const *state);
static void port_kept_ahead(struct port_pixel_plan *plan, struct port_pixel_state const *state);
static void port_plan_alike_of(struct port_pixel_plan *plan, struct port_pixel_state const *state);
static int port_plan_code_eight_of(struct port_pixel_plan *plan, struct port_pixel_state const *state);
static int port_pixel_code_mode(void);
int port_pixel_wide_mode(void);

/* 1 when the final combiner reads V1 + R0 as it is (not inverted, not its
   alpha) and the program does not hold the sum at 1: the sum then runs to
   2. No draw of the game is known to do so */
static int port_final_sum_open(struct port_pixel_state const *state)
{
	DWORD abcd = state->definition.PSFinalCombinerInputsABCD;
	int shift;
	if (!state->program || (state->definition.PSFinalCombinerInputsEFG & 0x80))
		return 0;
	for (shift = 0; shift < 32; shift += 8)
		if (((abcd >> shift) & 0x3f) == PORT_REG_V1R0)
			return 1;
	return 0;
}

/* 1 when a stage's texture has signed parts (port_sampler_signs) */
static int port_pixel_signs(struct port_pixel_state const *state)
{
	unsigned signs = 0, stage;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		signs |= state->texture_modes[stage] && state->samplers[stage].on ? state->samplers[stage].signs : 0;
	return signs != 0;
}

/* the stages whose texel's alpha of 0 leaves a pixel out (state->kill), side
   by side: the span's texels are read, a lane with such a texel is marked,
   and the rest of the span goes on as any other. The mark is the pixel's
   alpha: a number that is none, of a kind (its top fraction bit 0) no sum,
   product or bound ever makes, so graphics_raster.c, which finishes the
   span, tells such a lane by its bits alone (PORT_RASTER_LEFT_OUT there,
   the same number). A draw goes so where each of these stages reads a flat
   texture at its own coordinates; another, and every triangle that goes a
   pixel at a time, goes through port_pixel_shade.
   HALO2_PORT_PIXEL_KILL: unset or 1, so; 0, every such draw a pixel at a
   time */
#define PORT_PIXEL_LEFT_OUT 0x7fa05a5au
static int port_pixel_kill_value = -1;

static int port_plan_kill_of(struct port_pixel_state const *state)
{
	DWORD stage;
	if (port_pixel_kill_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_KILL");
		port_pixel_kill_value = !(asked && strcmp(asked, "0") == 0);
	}
	if (!port_pixel_kill_value || !state->program || !port_pixel_wide_mode())
		return 0;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if ((state->kill >> stage & 1) && (state->texture_modes[stage] != 1 || !state->samplers[stage].on ||
			state->samplers[stage].kind == PORT_TEXEL_DEPTH24))
			return 0;
	return 1;
}

static struct port_pixel_plan *port_plan_begin_in(struct port_pixel_plan *plan, struct port_pixel_state const *state)
{
	int mode = port_pixel_plan_mode();
	unsigned spreads = port_pixel_spreads(state);
	DWORD i, stage;
	float k[4];
	/* (a V1 + R0 past 1 and a colour sign on a texture that is not a pair are
	   port_pixel_shade's alone so far: such a draw goes a pixel at a time) */
	if (!mode || (state->kill && !port_plan_kill_of(state)) || port_final_sum_open(state) ||
		port_pixel_signs(state) || __sync_lock_test_and_set(&plan->busy, 1))
		return NULL;
	plan->kill = state->kill;
	plan->check = mode == 2;
	plan->nearest = port_pixel_rounds_nearest();
	port_pixel_wrap_mode();
	plan->program = state->program;
	plan->fog = state->fog;
	plan->looks_up = 0;
	plan->used_count = 0;
	plan->cube_lods = 0;
	port_word_color(state->blend_color, k);
	plan->blend_color = port_vload(k);
	plan->count = 0;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_plan_texture *t = &plan->textures[stage];
		struct port_sampler const *s = &state->samplers[stage];
		DWORD mode_of = state->texture_modes[stage], level;
		port_stage_lod_numbers(s, t->numbers);
		t->most = (spreads >> stage) & 1 ? port_sampler_most(s) : 1;
		if (mode_of == 3 || mode_of == 9 || mode_of == 11 || mode_of == 12 || mode_of == 17)
			plan->looks_up = 1;
		if (mode_of == 3 && s->on)
			plan->cube_lods |= 1u << stage;
		/* port_plan_textures' cases (any other mode leaves the stage's
		   register as it is) */
		if ((mode_of >= 1 && mode_of <= 4) || mode_of == 6 || mode_of == 9 || mode_of == 11 || mode_of == 12 ||
			mode_of == 17)
			plan->used[plan->used_count++] = stage;
		t->fast = state->program && (mode_of == 1 || mode_of == 6 || mode_of == 9) && s->on && !s->cube &&
			s->kind != PORT_TEXEL_DEPTH24 && s->mip_levels >= 1;
		if (t->fast)
			for (level = 0; level < s->mip_levels && level < PORT_SAMPLER_LEVELS; level++)
				port_plan_level_of(&t->level[level], s, level);
		/* a cube map's faces */
		t->cube_fast = state->program && (mode_of == 3 || mode_of == 11 || mode_of == 12) && s->on && s->cube &&
			s->kind != PORT_TEXEL_DEPTH24 && s->mip_levels >= 1;
		if (t->cube_fast)
		{
			DWORD face;
			for (face = 0; face < 6; face++)
				for (level = 0; level < s->mip_levels && level < PORT_SAMPLER_LEVELS; level++)
					port_plan_face_level_of(&t->faces[face][level], s, level, (size_t)face * s->face_bytes);
		}
	}
	if (state->program)
	{
		D3DPIXELSHADERDEF const *def = &state->definition;
		int unique_c0 = (def->PSCombinerCount & 0x1000) != 0, unique_c1 = (def->PSCombinerCount & 0x10000) != 0;
		unsigned flags = def->PSFinalCombinerInputsEFG & 0xff;
		plan->count = def->PSCombinerCount & 0xff;
		if (plan->count > 8)
			plan->count = 8;
		plan->mux_msb = (def->PSCombinerCount & 0x100) != 0;
		for (i = 0; i < plan->count; i++)
			port_plan_stage_of(&plan->stages[i], def, i);
		port_plan_final_of(&plan->final[0], (def->PSFinalCombinerInputsEFG >> 24) & 0xff);
		port_plan_final_of(&plan->final[1], (def->PSFinalCombinerInputsEFG >> 16) & 0xff);
		port_plan_final_of(&plan->final[2], (def->PSFinalCombinerInputsABCD >> 24) & 0xff);
		port_plan_final_of(&plan->final[3], (def->PSFinalCombinerInputsABCD >> 16) & 0xff);
		port_plan_final_of(&plan->final[4], (def->PSFinalCombinerInputsABCD >> 8) & 0xff);
		port_plan_final_of(&plan->final[5], def->PSFinalCombinerInputsABCD & 0xff);
		{
			unsigned g = (def->PSFinalCombinerInputsEFG >> 8) & 0xff, reg = g & 15;
			plan->g_slot = reg == PORT_REG_C0 ? PORT_PLAN_FINAL_C0 : reg == PORT_REG_C1 ? PORT_PLAN_FINAL_C1 : reg;
			plan->g_lane = (g >> 4) & 1 ? 3 : 2;
			plan->g_invert = (g >> 5) & 1;
		}
		plan->v1_invert = (flags & 0x40) != 0;
		plan->r0_invert = (flags & 0x20) != 0;
		plan->sum_clamp = (flags & 0x80) != 0;
		/* the fog register's colour (port_pixel_shade reads the state at
		   each pixel; nothing sets it while a draw is drawn) */
		port_word_color(port_pixel_fog_word() | 0xff000000u, k);
		plan->fog_color = port_vload(k);
		/* the constants, worked out once here; each band copies them into its
		   slots when it starts on the draw (port_pixel_plan_band), so a draw
		   drawn by one thread sets one band's */
		{
			port_vec *r = plan->constants;
			for (i = 0; i < plan->count; i++)
			{
				port_word_color(def->PSConstant0[unique_c0 ? i : 0], k);
				r[PORT_PLAN_C0(i)] = port_vload(k);
				port_word_color(def->PSConstant1[unique_c1 ? i : 0], k);
				r[PORT_PLAN_C1(i)] = port_vload(k);
			}
			port_word_color(state->final_constants[0], k);
			r[PORT_PLAN_FINAL_C0] = port_vload(k);
			port_word_color(state->final_constants[1], k);
			r[PORT_PLAN_FINAL_C1] = port_vload(k);
		}
		{
			port_vec known[PORT_PLAN_SLOTS];
			memcpy(known, plan->constants, sizeof(known));
			known[PORT_REG_ZERO] = port_vsplat(0.0f);
			for (i = 0; i < plan->count; i++)
				port_plan_known_of(&plan->stages[i], known);
			port_plan_final_known_of(plan, known);
		}
		/* the registers a span sets to 0 */
		{
			unsigned zero = 1u << PORT_REG_R0;
			int k, part;
			for (i = 0; i < plan->count; i++)
				for (k = 0; k < 4; k++)
					for (part = 0; part < 4; part++)
						if (plan->stages[i].span[k][part].slot < 16)
							zero |= 1u << plan->stages[i].span[k][part].slot;
			for (k = 0; k < 6; k++)
				if (plan->final[k].kind == PORT_PLAN_FINAL_SLOT && plan->final[k].slot < 16)
					zero |= 1u << plan->final[k].slot;
			if (plan->g_slot < 16)
				zero |= 1u << plan->g_slot;
			zero &= ~((1u << PORT_REG_V0) | (1u << PORT_REG_V1) | (1u << PORT_REG_FOG) | (0xfu << PORT_REG_T0));
			plan->span_zero = zero;
		}
	}
	/* the stages' loop's flat form (port_plan_textures_flat) when every
	   stage it reads takes its mode 1 path through the plan's reads (the
	   fast form: the sampler on, a flat texture of a format the plan reads,
	   not a depth texture) */
	{
		DWORD u;
		plan->flat = plan->used_count > 0 && port_plan_flat_mode();
		for (u = 0; u < plan->used_count; u++)
			if (state->texture_modes[plan->used[u]] != 1 || !plan->textures[plan->used[u]].fast)
				plan->flat = 0;
	}
	plan->spans = state->program && port_pixel_span_mode();
	plan->span_lods = plan->spans && port_pixel_span_lods_mode();
	/* the combiners as machine code; for eight pixels where the draw's
	   spans go eight side by side, and for four where they do not, or both
	   ways are drawn and compared */
	plan->code = NULL;
	plan->code_check = 0;
	if (port_pixel_code_mode() == 2)
		port_plan_code_of(plan);
	/* the spans' pixels side by side */
	port_plan_wide_of(plan, state);
	plan->alike = 0;
	plan->dark = 0;
	/* (an alpha kill has no other way through the plan) */
	if (plan->kill && plan->wide != 1 && plan->wide != 3)
	{
		__sync_lock_release(&plan->busy);
		return NULL;
	}
	if (plan->wide)
	{
		port_kept_ahead(plan, state);
		port_plan_alike_of(plan, state);
	}
	if (!plan->code && (!port_plan_code_eight_of(plan, state) || port_pixel_wide_mode() == 2))
		port_plan_code_of(plan);
	/* (one step, plans being begun on several threads) */
	plan->draws = __atomic_add_fetch(&port_plan_draws_all, 1, __ATOMIC_RELAXED);
	return plan;
}

struct port_pixel_plan *port_pixel_plan_begin(struct port_pixel_state const *state)
{
	return port_plan_begin_in(&port_plan, state);
}

/* a queued draw's plan, the pool's plan WHICH (modulo its size); NULL as
   port_pixel_plan_begin's */
struct port_pixel_plan *port_pixel_plan_begin_at(struct port_pixel_state const *state, unsigned which)
{
	return port_plan_begin_in(&port_plan_pool[which % PORT_PLAN_POOL], state);
}

/* a drawing thread starts on the draw with its own state */
static void port_wide_band_begin(struct port_pixel_plan const *plan, unsigned band);
void port_pixel_plan_band(struct port_pixel_plan *plan, unsigned band, struct port_pixel_state const *state)
{
	struct port_plan_band *b = &port_plan_bands[band];
	unsigned made;
	/* the palettes are worked out again for each draw (a draw's level may
	   be another format: DXT1's colours depend on its kind). Only the slots
	   made valid since the band's last start are cleared: the bands' parts
	   are static, so every flag starts at 0, and a flag is set only where
	   its bit is. Clearing all 64 would be as many stores to as many cache
	   lines, often in another processor's cache (a band is taken by
	   whichever thread comes, draw by draw) */
	for (made = b->palettes_made; made; made &= made - 1)
	{
		unsigned k = (unsigned)__builtin_ctz(made);
		b->palettes[k >> 3][k & 7].valid = 0;
	}
	for (made = b->alphas_made; made; made &= made - 1)
	{
		unsigned k = (unsigned)__builtin_ctz(made);
		b->alphas[k >> 3][k & 7].valid = 0;
	}
	b->palettes_made = b->alphas_made = 0;
	port_wide_band_begin(plan, band);
	/* the draw's constants in the band's slots, and in the span's slots,
	   each part in every pixel's lane */
	if (plan->program)
	{
		unsigned i;
		int part;
		for (i = PORT_PLAN_C0(0); i < PORT_PLAN_SLOTS; i++)
		{
			b->r[i] = plan->constants[i];
			for (part = 0; part < 4; part++)
				b->s[i][part] = port_vsplat(plan->constants[i][part]);
		}
	}
	if (plan->check)
	{
		b->shadow = *state;
		memset(&b->shadow_counts, 0, sizeof(b->shadow_counts));
		b->shadow.counts = &b->shadow_counts;
	}
}

int port_pixel_plan_checking(struct port_pixel_plan const *plan)
{
	return plan->check;
}

/* ---- the plan's texture reads: port_sample_lod's for a flat texture ---- */

/* port_texel_bytes' values, as a vector */
static inline __attribute__((always_inline)) port_vec port_plan_texel_bytes(struct port_sampler const *s, int kind,
	BYTE const *p)
{
	unsigned v;
	float g;
	switch (kind)
	{
	case PORT_TEXEL_ARGB8888:
	case PORT_TEXEL_XRGB8888:
	{
		port_vec out;
		v = p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned)p[3] << 24);
		out[0] = port_over_255[(v >> 16) & 0xff];
		out[1] = port_over_255[(v >> 8) & 0xff];
		out[2] = port_over_255[v & 0xff];
		out[3] = kind == PORT_TEXEL_XRGB8888 ? 1.0f : port_over_255[v >> 24];
		return out;
	}
	case PORT_TEXEL_ARGB4444:
	{
		port_vec out;
		v = p[0] | (p[1] << 8);
		out[0] = port_over_15[(v >> 8) & 15];
		out[1] = port_over_15[(v >> 4) & 15];
		out[2] = port_over_15[v & 15];
		out[3] = port_over_15[(v >> 12) & 15];
		return out;
	}
	case PORT_TEXEL_ARGB1555:
	case PORT_TEXEL_XRGB1555:
	{
		port_vec out;
		v = p[0] | (p[1] << 8);
		out[0] = port_over_31[(v >> 10) & 31];
		out[1] = port_over_31[(v >> 5) & 31];
		out[2] = port_over_31[v & 31];
		out[3] = kind == PORT_TEXEL_XRGB1555 || (v & 0x8000) ? 1.0f : 0.0f;
		return out;
	}
	case PORT_TEXEL_RGB565:
	{
		port_vec out;
		v = p[0] | (p[1] << 8);
		out[0] = port_over_31[(v >> 11) & 31];
		out[1] = port_over_63[(v >> 5) & 63];
		out[2] = port_over_31[v & 31];
		out[3] = 1.0f;
		return out;
	}
	case PORT_TEXEL_Y8:
	{
		port_vec out;
		g = port_over_255[p[0]];
		out[0] = out[1] = out[2] = g;
		out[3] = 1.0f;
		return out;
	}
	case PORT_TEXEL_AY8:
		return port_vsplat(port_over_255[p[0]]);
	case PORT_TEXEL_A8:
	{
		port_vec out = port_vsplat(1.0f);
		out[3] = port_over_255[p[0]];
		return out;
	}
	case PORT_TEXEL_A8Y8:
	{
		port_vec out;
		g = port_over_255[p[0]];
		out[0] = out[1] = out[2] = g;
		out[3] = port_over_255[p[1]];
		return out;
	}
	default:
	{
		float out[4];
		port_texel_bytes(s, p, out);
		return port_vload(out);
	}
	}
}

/* a block's palette from its two end colours (port_block_texel's
   arithmetic for each of the four indices), each index's colour in its own
   lines: the third and fourth colours two thirds and one third of the way,
   or with DXT1's first end not above its second, halfway and black with
   alpha 0. (port_plan_palette_one, the same as a loop, is the exact
   test's.) Out of line, so the block readers stay short. */
static __attribute__((noinline)) void port_plan_palette_of(struct port_plan_palette *p, int kind, unsigned c0,
	unsigned c1)
{
	unsigned a[3], b[3];
	port_565(c0, a);
	port_565(c1, b);
	p->colors[0][0] = port_over_255[a[0] & 255];
	p->colors[0][1] = port_over_255[a[1] & 255];
	p->colors[0][2] = port_over_255[a[2] & 255];
	p->colors[0][3] = port_over_255[255];
	p->colors[1][0] = port_over_255[b[0] & 255];
	p->colors[1][1] = port_over_255[b[1] & 255];
	p->colors[1][2] = port_over_255[b[2] & 255];
	p->colors[1][3] = port_over_255[255];
	if (kind != PORT_TEXEL_DXT1 || c0 > c1)
	{
		p->colors[2][0] = port_over_255[((2 * a[0] + b[0]) / 3) & 255];
		p->colors[2][1] = port_over_255[((2 * a[1] + b[1]) / 3) & 255];
		p->colors[2][2] = port_over_255[((2 * a[2] + b[2]) / 3) & 255];
		p->colors[2][3] = port_over_255[255];
		p->colors[3][0] = port_over_255[((a[0] + 2 * b[0]) / 3) & 255];
		p->colors[3][1] = port_over_255[((a[1] + 2 * b[1]) / 3) & 255];
		p->colors[3][2] = port_over_255[((a[2] + 2 * b[2]) / 3) & 255];
		p->colors[3][3] = port_over_255[255];
	}
	else
	{
		p->colors[2][0] = port_over_255[((a[0] + b[0]) / 2) & 255];
		p->colors[2][1] = port_over_255[((a[1] + b[1]) / 2) & 255];
		p->colors[2][2] = port_over_255[((a[2] + b[2]) / 2) & 255];
		p->colors[2][3] = port_over_255[255];
		p->colors[3][0] = port_over_255[0];
		p->colors[3][1] = port_over_255[0];
		p->colors[3][2] = port_over_255[0];
		p->colors[3][3] = port_over_255[0];
	}
	p->ends = c0 | (c1 << 16);
	p->valid = 1;
}

/* an interpolated alpha's eight values from its two end bytes, each code's
   value in its own line: six values a seventh apart, or four a fifth
   apart, then 0 and 255. (port_plan_alphas_one, the same as a loop, is the
   exact test's.) Out of line, as the palette. */
static __attribute__((noinline)) void port_plan_alphas_of(struct port_plan_alphas *p, unsigned a0, unsigned a1)
{
	p->values[0] = port_over_255[a0 & 255];
	p->values[1] = port_over_255[a1 & 255];
	if (a0 > a1)
	{
		p->values[2] = port_over_255[((6 * a0 + a1) / 7) & 255];
		p->values[3] = port_over_255[((5 * a0 + 2 * a1) / 7) & 255];
		p->values[4] = port_over_255[((4 * a0 + 3 * a1) / 7) & 255];
		p->values[5] = port_over_255[((3 * a0 + 4 * a1) / 7) & 255];
		p->values[6] = port_over_255[((2 * a0 + 5 * a1) / 7) & 255];
		p->values[7] = port_over_255[((a0 + 6 * a1) / 7) & 255];
	}
	else
	{
		p->values[2] = port_over_255[((4 * a0 + a1) / 5) & 255];
		p->values[3] = port_over_255[((3 * a0 + 2 * a1) / 5) & 255];
		p->values[4] = port_over_255[((2 * a0 + 3 * a1) / 5) & 255];
		p->values[5] = port_over_255[((a0 + 4 * a1) / 5) & 255];
		p->values[6] = port_over_255[0];
		p->values[7] = port_over_255[255];
	}
	p->ends = a0 | (a1 << 8);
	p->valid = 1;
}

/* port_block_texel's values, as a vector, with the block's palette kept
   by the drawing thread (b: the thread's, stage: the stage read) */
static inline __attribute__((always_inline)) port_vec port_plan_block_texel(struct port_sampler const *s, int kind,
	DWORD x, DWORD y, struct port_plan_band *b, DWORD stage, unsigned slots)
{
	DWORD block_bytes = kind == PORT_TEXEL_DXT1 ? 8 : 16;
	BYTE const *block = s->bits + (y / 4) * s->pitch + (x / 4) * block_bytes;
	BYTE const *colors = kind == PORT_TEXEL_DXT1 ? block : block + 8;
	unsigned c0 = colors[0] | (colors[1] << 8), c1 = colors[2] | (colors[3] << 8);
	unsigned index = (colors[4 + (y & 3)] >> (2 * (x & 3))) & 3,
		slot = slots + (((x >> 2) & 1) | (((y >> 2) & 1) << 1));
	struct port_plan_palette *p = &b->palettes[stage][slot];
	port_vec out;
	if (!p->valid || p->ends != (c0 | (c1 << 16)))
	{
		port_plan_palette_of(p, kind, c0, c1);
		b->palettes_made |= 1u << (8 * stage + slot);
	}
	out = p->colors[index];
	if (kind == PORT_TEXEL_DXT3)
	{
		unsigned nibble = (block[(y & 3) * 2 + (x & 3) / 2] >> (4 * (x & 1))) & 15;
		out[3] = port_over_255[(nibble * 17) & 255];
	}
	else if (kind == PORT_TEXEL_DXT5)
	{
		/* the texel's three bits from its row's 32-bit word, as
		   port_plan_block_quad reads them: row r's 12 bits start at bit 12r
		   of the index bytes, byte 3r / 2 less a half byte on an odd row,
		   and the word ends by the block's tenth byte at most (what is past
		   the six index bytes is the block's own, read and masked off) */
		unsigned a0 = block[0], a1 = block[1], row = y & 3;
		uint32_t word;
		struct port_plan_alphas *alphas = &b->alphas[stage][slot];
		memcpy(&word, block + 2 + ((3 * row) >> 1), sizeof(word));
		word >>= 4 * (row & 1);
		if (!alphas->valid || alphas->ends != (a0 | (a1 << 8)))
		{
			port_plan_alphas_of(alphas, a0, a1);
			b->alphas_made |= 1u << (8 * stage + slot);
		}
		out[3] = alphas->values[(word >> (3 * (x & 3))) & 7];
	}
	return out;
}

/* port_plan_block_texel's values at x, y and its three neighbours across
   and down (x + 1, y + 1) where all four lie in the same block (x and y
   not the last of their four): the block's ends, its palette and its alpha
   values looked at once, each texel's index and alpha read as
   port_plan_block_texel reads them */
static inline __attribute__((always_inline)) void port_plan_block_quad(struct port_sampler const *s, int kind,
	DWORD x, DWORD y, struct port_plan_band *b, DWORD stage, unsigned slots, port_vec out[4])
{
	DWORD block_bytes = kind == PORT_TEXEL_DXT1 ? 8 : 16;
	BYTE const *block = s->bits + (y / 4) * s->pitch + (x / 4) * block_bytes;
	BYTE const *colors = kind == PORT_TEXEL_DXT1 ? block : block + 8;
	unsigned c0 = colors[0] | (colors[1] << 8), c1 = colors[2] | (colors[3] << 8);
	unsigned shift = 2 * (x & 3), row0 = colors[4 + (y & 3)], row1 = colors[5 + (y & 3)];
	unsigned slot = slots + (((x >> 2) & 1) | (((y >> 2) & 1) << 1));
	struct port_plan_palette *p = &b->palettes[stage][slot];
	if (!p->valid || p->ends != (c0 | (c1 << 16)))
	{
		port_plan_palette_of(p, kind, c0, c1);
		b->palettes_made |= 1u << (8 * stage + slot);
	}
	out[0] = p->colors[(row0 >> shift) & 3];
	out[1] = p->colors[(row0 >> (shift + 2)) & 3];
	out[2] = p->colors[(row1 >> shift) & 3];
	out[3] = p->colors[(row1 >> (shift + 2)) & 3];
	if (kind == PORT_TEXEL_DXT3)
	{
		unsigned k;
		for (k = 0; k < 4; k++)
		{
			DWORD tx = x + (k & 1), ty = y + (k >> 1);
			unsigned nibble = (block[(ty & 3) * 2 + (tx & 3) / 2] >> (4 * (tx & 1))) & 15;
			out[k][3] = port_over_255[(nibble * 17) & 255];
		}
	}
	else if (kind == PORT_TEXEL_DXT5)
	{
		/* the two rows' 24 bits of the index bytes from one 32-bit word (row
		   r's 12 bits start at bit 12r: byte 3r / 2, less a half byte on an
		   odd row; the word ends by the block's ninth byte at most): a
		   64-bit number from the six bytes is one the 32-bit host shifts in
		   pieces */
		unsigned a0 = block[0], a1 = block[1], row = y & 3, shift = 3 * (x & 3);
		uint32_t word;
		struct port_plan_alphas *alphas = &b->alphas[stage][slot];
		memcpy(&word, block + 2 + ((3 * row) >> 1), sizeof(word));
		word >>= 4 * (row & 1);
		if (!alphas->valid || alphas->ends != (a0 | (a1 << 8)))
		{
			port_plan_alphas_of(alphas, a0, a1);
			b->alphas_made |= 1u << (8 * stage + slot);
		}
		out[0][3] = alphas->values[(word >> shift) & 7];
		out[1][3] = alphas->values[(word >> (shift + 3)) & 7];
		out[2][3] = alphas->values[(word >> (shift + 12)) & 7];
		out[3][3] = alphas->values[(word >> (shift + 15)) & 7];
	}
}

/* port_plan_block_texel's values at x0 and x1 on rows y0 and y1 (out: x0
   y0, x1 y0, x0 y1, x1 y1), all four in one block (a level's edge, where
   the address modes bring them together): the block's ends, palette and
   alpha values looked at once, each texel's index and alpha read as
   port_plan_block_texel reads them */
static inline __attribute__((always_inline)) void port_plan_block_four(struct port_sampler const *s, int kind,
	DWORD x0, DWORD x1, DWORD y0, DWORD y1, struct port_plan_band *b, DWORD stage, unsigned slots, port_vec out[4])
{
	DWORD block_bytes = kind == PORT_TEXEL_DXT1 ? 8 : 16;
	BYTE const *block = s->bits + (y0 / 4) * s->pitch + (x0 / 4) * block_bytes;
	BYTE const *colors = kind == PORT_TEXEL_DXT1 ? block : block + 8;
	unsigned c0 = colors[0] | (colors[1] << 8), c1 = colors[2] | (colors[3] << 8);
	DWORD tx[4], ty[4];
	unsigned slot = slots + (((x0 >> 2) & 1) | (((y0 >> 2) & 1) << 1)), k;
	struct port_plan_palette *p = &b->palettes[stage][slot];
	tx[0] = tx[2] = x0;
	tx[1] = tx[3] = x1;
	ty[0] = ty[1] = y0;
	ty[2] = ty[3] = y1;
	if (!p->valid || p->ends != (c0 | (c1 << 16)))
	{
		port_plan_palette_of(p, kind, c0, c1);
		b->palettes_made |= 1u << (8 * stage + slot);
	}
	for (k = 0; k < 4; k++)
		out[k] = p->colors[(colors[4 + (ty[k] & 3)] >> (2 * (tx[k] & 3))) & 3];
	if (kind == PORT_TEXEL_DXT3)
	{
		for (k = 0; k < 4; k++)
		{
			unsigned nibble = (block[(ty[k] & 3) * 2 + (tx[k] & 3) / 2] >> (4 * (tx[k] & 1))) & 15;
			out[k][3] = port_over_255[(nibble * 17) & 255];
		}
	}
	else if (kind == PORT_TEXEL_DXT5)
	{
		unsigned a0 = block[0], a1 = block[1];
		struct port_plan_alphas *alphas = &b->alphas[stage][slot];
		if (!alphas->valid || alphas->ends != (a0 | (a1 << 8)))
		{
			port_plan_alphas_of(alphas, a0, a1);
			b->alphas_made |= 1u << (8 * stage + slot);
		}
		for (k = 0; k < 4; k++)
		{
			unsigned bitpos = 3 * ((ty[k] & 3) * 4 + (tx[k] & 3));
			unsigned pair = block[2 + (bitpos >> 3)] | ((unsigned)block[3 + (bitpos >> 3)] << 8);
			out[k][3] = alphas->values[(pair >> (bitpos & 7)) & 7];
		}
	}
}

/* port_plan_block_texel's values at x, y and at its neighbour across (down
   0: x + 1, y) or down (down 1: x, y + 1), where both lie in the same
   block: the block's ends, its palette and its alpha values looked at
   once, each texel's index and alpha read as port_plan_block_texel reads
   them */
static inline __attribute__((always_inline)) void port_plan_block_pair(struct port_sampler const *s, int kind,
	DWORD x, DWORD y, int down, struct port_plan_band *b, DWORD stage, unsigned slots, port_vec out[2])
{
	DWORD block_bytes = kind == PORT_TEXEL_DXT1 ? 8 : 16;
	BYTE const *block = s->bits + (y / 4) * s->pitch + (x / 4) * block_bytes;
	BYTE const *colors = kind == PORT_TEXEL_DXT1 ? block : block + 8;
	unsigned c0 = colors[0] | (colors[1] << 8), c1 = colors[2] | (colors[3] << 8);
	DWORD tx[2], ty[2];
	unsigned slot = slots + (((x >> 2) & 1) | (((y >> 2) & 1) << 1)), k;
	struct port_plan_palette *p = &b->palettes[stage][slot];
	tx[0] = x;
	ty[0] = y;
	tx[1] = x + (down ? 0 : 1);
	ty[1] = y + (down ? 1 : 0);
	if (!p->valid || p->ends != (c0 | (c1 << 16)))
	{
		port_plan_palette_of(p, kind, c0, c1);
		b->palettes_made |= 1u << (8 * stage + slot);
	}
	for (k = 0; k < 2; k++)
		out[k] = p->colors[(colors[4 + (ty[k] & 3)] >> (2 * (tx[k] & 3))) & 3];
	if (kind == PORT_TEXEL_DXT3)
	{
		for (k = 0; k < 2; k++)
		{
			unsigned nibble = (block[(ty[k] & 3) * 2 + (tx[k] & 3) / 2] >> (4 * (tx[k] & 1))) & 15;
			out[k][3] = port_over_255[(nibble * 17) & 255];
		}
	}
	else if (kind == PORT_TEXEL_DXT5)
	{
		/* both texels' three bits from the first one's row's 32-bit word
		   (port_plan_block_texel's): the second is three bits on across, or
		   twelve on down (the next row, below the block's last: the word
		   holds bits 0 to 27 of row r's start, so rows r and r + 1 both) */
		unsigned a0 = block[0], a1 = block[1], row = y & 3, shift = 3 * (x & 3);
		uint32_t word;
		struct port_plan_alphas *alphas = &b->alphas[stage][slot];
		memcpy(&word, block + 2 + ((3 * row) >> 1), sizeof(word));
		word >>= 4 * (row & 1);
		if (!alphas->valid || alphas->ends != (a0 | (a1 << 8)))
		{
			port_plan_alphas_of(alphas, a0, a1);
			b->alphas_made |= 1u << (8 * stage + slot);
		}
		out[0][3] = alphas->values[(word >> shift) & 7];
		out[1][3] = alphas->values[(word >> (shift + (down ? 12 : 3))) & 7];
	}
}

/* port_texel's values for a level of the plan's, its way of reading and
   its format given (constants in each reader below: a format of -1 is
   read by port_texel_bytes' own switch) */
/* ---- the 8888 texels' four parts at once ----

   port_plan_texel_bytes reads an 8888 texel's four bytes through
   port_over_255 a part at a time (red, green, blue and alpha: the word's
   bytes 2, 1, 0 and 3). Here the bytes become four whole numbers in one
   vector in the word's order (blue, green, red, alpha), and one four-lane
   division by 255 gives each part the table's value (port_bytes_four_exact:
   the same single-precision division of the same two numbers, with the
   SSE unit rounding to the nearest, which a level's bytes_four asks of the
   draw). A bilinear read weighs its texels a part a lane, so they are
   weighed in the word's order and the result is turned to the parts' order
   once (moves only). An XRGB texel's alpha is 1, as the table's reader
   gives it. HALO2_PORT_PIXEL_BYTES=0: the table alone. */
static int port_plan_bytes_value = -1;

static int port_plan_bytes_mode(void)
{
	if (port_plan_bytes_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_BYTES");
		port_plan_bytes_value = asked && strcmp(asked, "0") == 0 ? 0 : 1;
	}
	return port_plan_bytes_value;
}

/* one texel's word as its four parts' values, in the word's order */
static inline __attribute__((always_inline)) port_vec port_plan_bytes_four(BYTE const *p, int kind)
{
	__m128i const zero = _mm_setzero_si128();
	uint32_t v;
	port_vec out;
	memcpy(&v, p, sizeof(v));
	out = (port_vec)_mm_div_ps(_mm_cvtepi32_ps(_mm_unpacklo_epi16(_mm_unpacklo_epi8(_mm_cvtsi32_si128((int)v), zero),
		zero)), _mm_set1_ps(255.0f));
	if (kind == PORT_TEXEL_XRGB8888)
		out[3] = 1.0f;
	return out;
}

/* two texels side by side in memory (x and x + 1 of a row), each in the
   word's order */
static inline __attribute__((always_inline)) void port_plan_bytes_pair(BYTE const *p, int kind, port_vec *first,
	port_vec *second)
{
	__m128i const zero = _mm_setzero_si128();
	__m128i words = _mm_unpacklo_epi8(_mm_loadl_epi64((__m128i const *)p), zero);
	__m128 const scale = _mm_set1_ps(255.0f);
	*first = (port_vec)_mm_div_ps(_mm_cvtepi32_ps(_mm_unpacklo_epi16(words, zero)), scale);
	*second = (port_vec)_mm_div_ps(_mm_cvtepi32_ps(_mm_unpackhi_epi16(words, zero)), scale);
	if (kind == PORT_TEXEL_XRGB8888)
	{
		(*first)[3] = 1.0f;
		(*second)[3] = 1.0f;
	}
}

/* a vector in the word's order (blue, green, red, alpha) in the parts'
   order (red, green, blue, alpha) */
static inline __attribute__((always_inline)) port_vec port_plan_bytes_turn(port_vec v)
{
	return __builtin_shufflevector(v, v, 2, 1, 0, 3);
}

static inline __attribute__((always_inline)) port_vec port_plan_fetch(struct port_plan_level const *l, int read,
	int kind, DWORD x, DWORD y, struct port_plan_band *b, DWORD stage)
{
	switch (read)
	{
	case PORT_PLAN_READ_ROWS:
		return port_plan_texel_bytes(&l->s, kind < 0 ? l->s.kind : kind, l->s.bits + (y * l->s.pitch + x * l->s.bytes));
	case PORT_PLAN_READ_SWIZZLED:
	{
		DWORD offset = port_plan_spread(x & l->swizzle_mask) | (port_plan_spread(y & l->swizzle_mask) << 1);
		if (l->swizzle_extra == 1)
			offset |= (x >> l->swizzle_common) << l->swizzle_out;
		else if (l->swizzle_extra == 2)
			offset |= (y >> l->swizzle_common) << l->swizzle_out;
		return port_plan_texel_bytes(&l->s, kind < 0 ? l->s.kind : kind, l->s.bits + offset * l->s.bytes);
	}
	case PORT_PLAN_READ_BLOCKS:
		return port_plan_block_texel(&l->s, kind < 0 ? l->s.kind : kind, x, y, b, stage, l->slots);
	default:
	{
		float out[4];
		port_texel(&l->s, x, y, out);
		return port_vload(out);
	}
	}
}

/* port_texel_at's */
static inline __attribute__((always_inline)) port_vec port_plan_texel_at(struct port_plan_level const *l, int read,
	int kind, long i, long j, struct port_plan_band *b, DWORD stage)
{
	DWORD x, y;
	if (!port_address(l->s.address_u, i, l->s.width, &x) || !port_address(l->s.address_v, j, l->s.height, &y))
		return l->border;
	return port_plan_fetch(l, read, kind, x, y, b, stage);
}

/* port_sample's nearest texel */
static inline __attribute__((always_inline)) port_vec port_plan_point_of(struct port_plan_level const *l, float u,
	float v, struct port_plan_band *b, DWORD stage, int read, int kind)
{
	/* as in port_plan_bilinear_of, above 0 the truncation is the floor */
	long i = u > 0.0f && u < 8388608.0f ? (long)u : port_texel_whole(port_floorf(u));
	long j = v > 0.0f && v < 8388608.0f ? (long)v : port_texel_whole(port_floorf(v));
	return port_plan_texel_at(l, read, kind, i, j, b, stage);
}

/* port_sample's four texels weighed. Where all four lie inside the level
   (i and i + 1 below the width, j and j + 1 below the height) the address
   modes give each coordinate back as it is (port_address' first step), so
   they are read without them */
static inline __attribute__((always_inline)) port_vec port_plan_bilinear_of(struct port_plan_level const *l, float u,
	float v, struct port_plan_band *bb, DWORD stage, int read, int kind)
{
	float fu = u - 0.5f, fv = v - 0.5f, iu, iv, a, b;
	long i, j;
	port_vec t00, t10, t01, t11, top, bottom;
	/* above 0 and below 2^23 port_floorf gives the truncation, so the whole
	   number comes from the one conversion (the same number port_floorf's
	   float converts back to), and the texel's place need not wait for the
	   float */
	if (fu > 0.0f && fu < 8388608.0f)
	{
		i = (long)fu;
		iu = (float)i;
	}
	else
	{
		iu = port_floorf(fu);
		i = port_texel_whole(iu);
	}
	if (fv > 0.0f && fv < 8388608.0f)
	{
		j = (long)fv;
		iv = (float)j;
	}
	else
	{
		iv = port_floorf(fv);
		j = port_texel_whole(iv);
	}
	a = fu - iu;
	b = fv - iv;
	/* a coordinate the wrap mode brings back into a level whose size is a
	   power of two (port_address: its low bits) with its neighbour after it
	   (not the level's last texel), for weights that are numbers: the four
	   texels are side by side there, and are read as inside the level
	   (below), not each through the address modes as at the edge. They are
	   the same four texels, weighed with the same steps: the edge's sums
	   and the lines below' are one, the texel values finite and never -0,
	   and with the weights numbers every step has numbers.
	   HALO2_PORT_PIXEL_WRAP=0: at the edge */
	if (port_plan_wrap_value == 1 && a == a && b == b)
	{
		if (l->s.address_u == 1 && !(l->s.width & (l->s.width - 1)))
			i = (long)((DWORD)i & (l->s.width - 1));
		if (l->s.address_v == 1 && !(l->s.height & (l->s.height - 1)))
			j = (long)((DWORD)j & (l->s.height - 1));
	}
	if ((unsigned long)i < l->s.width - 1 && (unsigned long)j < l->s.height - 1)
	{
		DWORD x = (DWORD)i, y = (DWORD)j;
		/* four texels of one block read together */
		if (read == PORT_PLAN_READ_BLOCKS && kind >= 0 && (x & 3) != 3 && (y & 3) != 3)
		{
			port_vec quad[4];
			port_plan_block_quad(&l->s, kind, x, y, bb, stage, l->slots, quad);
			t00 = quad[0];
			if (a == 0.0f || b == 0.0f)
			{
				if (a == 0.0f)
				{
					if (b == 0.0f)
						return t00;
					return t00 + (quad[2] - t00) * port_vsplat(b);
				}
				return t00 + (quad[1] - t00) * port_vsplat(a);
			}
			top = t00 + (quad[1] - t00) * port_vsplat(a);
			bottom = quad[2] + (quad[3] - quad[2]) * port_vsplat(a);
			return top + (bottom - top) * port_vsplat(b);
		}
		/* four texels across two blocks (x or y, not both, the last of its
		   four) read as two pairs, each pair in one block; the texels the
		   weights leave out are not read, and the sums are the lines below'
		   own (the same values, the same steps) */
		if (read == PORT_PLAN_READ_BLOCKS && kind >= 0 && ((x & 3) != 3 || (y & 3) != 3))
		{
			port_vec pair[2];
			if ((x & 3) != 3)
			{
				/* y the last of its four: each row's two texels in one block */
				port_plan_block_pair(&l->s, kind, x, y, 0, bb, stage, l->slots, pair);
				t00 = pair[0];
				t10 = pair[1];
				if (b == 0.0f)
					return a == 0.0f ? t00 : t00 + (t10 - t00) * port_vsplat(a);
				port_plan_block_pair(&l->s, kind, x, y + 1, 0, bb, stage, l->slots, pair);
				t01 = pair[0];
				t11 = pair[1];
				if (a == 0.0f)
					return t00 + (t01 - t00) * port_vsplat(b);
			}
			else
			{
				/* x the last of its four: each column's two texels in one block */
				port_plan_block_pair(&l->s, kind, x, y, 1, bb, stage, l->slots, pair);
				t00 = pair[0];
				t01 = pair[1];
				if (a == 0.0f)
					return b == 0.0f ? t00 : t00 + (t01 - t00) * port_vsplat(b);
				port_plan_block_pair(&l->s, kind, x + 1, y, 1, bb, stage, l->slots, pair);
				t10 = pair[0];
				t11 = pair[1];
				if (b == 0.0f)
					return t00 + (t10 - t00) * port_vsplat(a);
			}
			top = t00 + (t10 - t00) * port_vsplat(a);
			bottom = t01 + (t11 - t01) * port_vsplat(a);
			return top + (bottom - top) * port_vsplat(b);
		}
		/* an 8888 level in rows: a row's two texels in one read and each
		   texel's parts at once (above port_plan_bytes_four), weighed in
		   the word's order with the lines below' steps, then turned */
		if (read == PORT_PLAN_READ_ROWS && (kind == PORT_TEXEL_ARGB8888 || kind == PORT_TEXEL_XRGB8888) &&
			l->bytes_four)
		{
			BYTE const *row = l->s.bits + (y * l->s.pitch + x * l->s.bytes);
			if (a == 0.0f || b == 0.0f)
			{
				if (a == 0.0f)
				{
					t00 = port_plan_bytes_four(row, kind);
					if (b == 0.0f)
						return port_plan_bytes_turn(t00);
					t01 = port_plan_bytes_four(row + l->s.pitch, kind);
					return port_plan_bytes_turn(t00 + (t01 - t00) * port_vsplat(b));
				}
				port_plan_bytes_pair(row, kind, &t00, &t10);
				return port_plan_bytes_turn(t00 + (t10 - t00) * port_vsplat(a));
			}
			port_plan_bytes_pair(row, kind, &t00, &t10);
			port_plan_bytes_pair(row + l->s.pitch, kind, &t01, &t11);
			top = t00 + (t10 - t00) * port_vsplat(a);
			bottom = t01 + (t11 - t01) * port_vsplat(a);
			return port_plan_bytes_turn(top + (bottom - top) * port_vsplat(b));
		}
		/* a swizzled level's four offsets from each column's and each row's
		   spread bits, made once (port_plan_fetch makes both for each
		   texel); an 8888 level's texels each read with its parts at once
		   (above port_plan_bytes_four), weighed in the word's order, then
		   turned */
		if (read == PORT_PLAN_READ_SWIZZLED && kind >= 0 &&
			(kind == PORT_TEXEL_ARGB8888 || kind == PORT_TEXEL_XRGB8888) && l->bytes_four)
		{
			DWORD mask = l->swizzle_mask, bytes = l->s.bytes;
			DWORD sx0 = port_plan_spread(x & mask), sx1 = port_plan_spread((x + 1) & mask);
			DWORD sy0 = port_plan_spread(y & mask) << 1, sy1 = port_plan_spread((y + 1) & mask) << 1;
			BYTE const *bits = l->s.bits;
			if (l->swizzle_extra == 1)
			{
				sx0 |= (x >> l->swizzle_common) << l->swizzle_out;
				sx1 |= ((x + 1) >> l->swizzle_common) << l->swizzle_out;
			}
			else if (l->swizzle_extra == 2)
			{
				sy0 |= (y >> l->swizzle_common) << l->swizzle_out;
				sy1 |= ((y + 1) >> l->swizzle_common) << l->swizzle_out;
			}
			t00 = port_plan_bytes_four(bits + (sx0 | sy0) * bytes, kind);
			if (a == 0.0f || b == 0.0f)
			{
				if (a == 0.0f)
				{
					if (b == 0.0f)
						return port_plan_bytes_turn(t00);
					t01 = port_plan_bytes_four(bits + (sx0 | sy1) * bytes, kind);
					return port_plan_bytes_turn(t00 + (t01 - t00) * port_vsplat(b));
				}
				t10 = port_plan_bytes_four(bits + (sx1 | sy0) * bytes, kind);
				return port_plan_bytes_turn(t00 + (t10 - t00) * port_vsplat(a));
			}
			t10 = port_plan_bytes_four(bits + (sx1 | sy0) * bytes, kind);
			t01 = port_plan_bytes_four(bits + (sx0 | sy1) * bytes, kind);
			t11 = port_plan_bytes_four(bits + (sx1 | sy1) * bytes, kind);
			top = t00 + (t10 - t00) * port_vsplat(a);
			bottom = t01 + (t11 - t01) * port_vsplat(a);
			return port_plan_bytes_turn(top + (bottom - top) * port_vsplat(b));
		}
		if (read == PORT_PLAN_READ_SWIZZLED && kind >= 0)
		{
			DWORD mask = l->swizzle_mask, bytes = l->s.bytes;
			DWORD sx0 = port_plan_spread(x & mask), sx1 = port_plan_spread((x + 1) & mask);
			DWORD sy0 = port_plan_spread(y & mask) << 1, sy1 = port_plan_spread((y + 1) & mask) << 1;
			BYTE const *bits = l->s.bits;
			if (l->swizzle_extra == 1)
			{
				sx0 |= (x >> l->swizzle_common) << l->swizzle_out;
				sx1 |= ((x + 1) >> l->swizzle_common) << l->swizzle_out;
			}
			else if (l->swizzle_extra == 2)
			{
				sy0 |= (y >> l->swizzle_common) << l->swizzle_out;
				sy1 |= ((y + 1) >> l->swizzle_common) << l->swizzle_out;
			}
			t00 = port_plan_texel_bytes(&l->s, kind, bits + (sx0 | sy0) * bytes);
			if (a == 0.0f || b == 0.0f)
			{
				if (a == 0.0f)
				{
					if (b == 0.0f)
						return t00;
					t01 = port_plan_texel_bytes(&l->s, kind, bits + (sx0 | sy1) * bytes);
					return t00 + (t01 - t00) * port_vsplat(b);
				}
				t10 = port_plan_texel_bytes(&l->s, kind, bits + (sx1 | sy0) * bytes);
				return t00 + (t10 - t00) * port_vsplat(a);
			}
			t10 = port_plan_texel_bytes(&l->s, kind, bits + (sx1 | sy0) * bytes);
			t01 = port_plan_texel_bytes(&l->s, kind, bits + (sx0 | sy1) * bytes);
			t11 = port_plan_texel_bytes(&l->s, kind, bits + (sx1 | sy1) * bytes);
			top = t00 + (t10 - t00) * port_vsplat(a);
			bottom = t01 + (t11 - t01) * port_vsplat(a);
			return top + (bottom - top) * port_vsplat(b);
		}
		t00 = port_plan_fetch(l, read, kind, x, y, bb, stage);
		/* a weight of 0 on a coordinate that falls on a texel. The byte and
		   block readers give finite values, so (t10 - t00) * 0 is a zero and
		   t00 plus a zero is t00 (t00 is never -0): the texels the weight
		   leaves out change nothing */
		if (read != PORT_PLAN_READ_TEXEL && kind >= 0 && (a == 0.0f || b == 0.0f))
		{
			if (a == 0.0f)
			{
				if (b == 0.0f)
					return t00;
				t01 = port_plan_fetch(l, read, kind, x, y + 1, bb, stage);
				return t00 + (t01 - t00) * port_vsplat(b);
			}
			t10 = port_plan_fetch(l, read, kind, x + 1, y, bb, stage);
			return t00 + (t10 - t00) * port_vsplat(a);
		}
		t10 = port_plan_fetch(l, read, kind, x + 1, y, bb, stage);
		t01 = port_plan_fetch(l, read, kind, x, y + 1, bb, stage);
		t11 = port_plan_fetch(l, read, kind, x + 1, y + 1, bb, stage);
	}
	else
	{
		/* at a level's edge each column's and each row's address taken once
		   (port_plan_texel_at takes both for each texel), a texel whose
		   column or row the border mode leaves out being the border colour as
		   there; four texels the modes bring into one block read together.
		   The same texels, weighed below */
		DWORD x0 = 0, x1 = 0, y0 = 0, y1 = 0;
		int in_x0 = port_address(l->s.address_u, i, l->s.width, &x0);
		int in_x1 = port_address(l->s.address_u, i + 1, l->s.width, &x1);
		int in_y0 = port_address(l->s.address_v, j, l->s.height, &y0);
		int in_y1 = port_address(l->s.address_v, j + 1, l->s.height, &y1);
		if (read == PORT_PLAN_READ_BLOCKS && kind >= 0 && in_x0 && in_x1 && in_y0 && in_y1 &&
			(x0 >> 2) == (x1 >> 2) && (y0 >> 2) == (y1 >> 2))
		{
			port_vec four[4];
			port_plan_block_four(&l->s, kind, x0, x1, y0, y1, bb, stage, l->slots, four);
			t00 = four[0];
			t10 = four[1];
			t01 = four[2];
			t11 = four[3];
		}
		else
		{
			t00 = in_x0 && in_y0 ? port_plan_fetch(l, read, kind, x0, y0, bb, stage) : l->border;
			t10 = in_x1 && in_y0 ? port_plan_fetch(l, read, kind, x1, y0, bb, stage) : l->border;
			t01 = in_x0 && in_y1 ? port_plan_fetch(l, read, kind, x0, y1, bb, stage) : l->border;
			t11 = in_x1 && in_y1 ? port_plan_fetch(l, read, kind, x1, y1, bb, stage) : l->border;
		}
	}
	top = t00 + (t10 - t00) * port_vsplat(a);
	bottom = t01 + (t11 - t01) * port_vsplat(a);
	return top + (bottom - top) * port_vsplat(b);
}

#define PORT_PLAN_READERS(name, read, kind) \
	static port_vec port_plan_point_##name(struct port_plan_level const *l, float u, float v, struct port_plan_band *b, \
		DWORD stage) \
	{ \
		return port_plan_point_of(l, u, v, b, stage, read, kind); \
	} \
	static port_vec port_plan_bilinear_##name(struct port_plan_level const *l, float u, float v, \
		struct port_plan_band *b, DWORD stage) \
	{ \
		return port_plan_bilinear_of(l, u, v, b, stage, read, kind); \
	}

PORT_PLAN_READERS(rows_argb8888, PORT_PLAN_READ_ROWS, PORT_TEXEL_ARGB8888)
PORT_PLAN_READERS(rows_xrgb8888, PORT_PLAN_READ_ROWS, PORT_TEXEL_XRGB8888)
PORT_PLAN_READERS(rows_argb4444, PORT_PLAN_READ_ROWS, PORT_TEXEL_ARGB4444)
PORT_PLAN_READERS(rows_argb1555, PORT_PLAN_READ_ROWS, PORT_TEXEL_ARGB1555)
PORT_PLAN_READERS(rows_xrgb1555, PORT_PLAN_READ_ROWS, PORT_TEXEL_XRGB1555)
PORT_PLAN_READERS(rows_rgb565, PORT_PLAN_READ_ROWS, PORT_TEXEL_RGB565)
PORT_PLAN_READERS(rows_y8, PORT_PLAN_READ_ROWS, PORT_TEXEL_Y8)
PORT_PLAN_READERS(rows_ay8, PORT_PLAN_READ_ROWS, PORT_TEXEL_AY8)
PORT_PLAN_READERS(rows_a8, PORT_PLAN_READ_ROWS, PORT_TEXEL_A8)
PORT_PLAN_READERS(rows_a8y8, PORT_PLAN_READ_ROWS, PORT_TEXEL_A8Y8)
PORT_PLAN_READERS(rows_other, PORT_PLAN_READ_ROWS, -1)
PORT_PLAN_READERS(swizzled_argb8888, PORT_PLAN_READ_SWIZZLED, PORT_TEXEL_ARGB8888)
PORT_PLAN_READERS(swizzled_xrgb8888, PORT_PLAN_READ_SWIZZLED, PORT_TEXEL_XRGB8888)
PORT_PLAN_READERS(swizzled_argb4444, PORT_PLAN_READ_SWIZZLED, PORT_TEXEL_ARGB4444)
PORT_PLAN_READERS(swizzled_argb1555, PORT_PLAN_READ_SWIZZLED, PORT_TEXEL_ARGB1555)
PORT_PLAN_READERS(swizzled_xrgb1555, PORT_PLAN_READ_SWIZZLED, PORT_TEXEL_XRGB1555)
PORT_PLAN_READERS(swizzled_rgb565, PORT_PLAN_READ_SWIZZLED, PORT_TEXEL_RGB565)
PORT_PLAN_READERS(swizzled_y8, PORT_PLAN_READ_SWIZZLED, PORT_TEXEL_Y8)
PORT_PLAN_READERS(swizzled_ay8, PORT_PLAN_READ_SWIZZLED, PORT_TEXEL_AY8)
PORT_PLAN_READERS(swizzled_a8, PORT_PLAN_READ_SWIZZLED, PORT_TEXEL_A8)
PORT_PLAN_READERS(swizzled_a8y8, PORT_PLAN_READ_SWIZZLED, PORT_TEXEL_A8Y8)
PORT_PLAN_READERS(swizzled_other, PORT_PLAN_READ_SWIZZLED, -1)
PORT_PLAN_READERS(blocks_dxt1, PORT_PLAN_READ_BLOCKS, PORT_TEXEL_DXT1)
PORT_PLAN_READERS(blocks_dxt3, PORT_PLAN_READ_BLOCKS, PORT_TEXEL_DXT3)
PORT_PLAN_READERS(blocks_dxt5, PORT_PLAN_READ_BLOCKS, PORT_TEXEL_DXT5)
PORT_PLAN_READERS(texel, PORT_PLAN_READ_TEXEL, -1)

/* the level's two readers (port_texel_kind's kinds below the blocks, in
   their order; the palette and depth kinds through port_texel_bytes'
   switch) */
static void port_plan_readers_of(struct port_plan_level *l)
{
	static port_plan_reader const rows[2][PORT_TEXEL_DXT1] = {
		{ port_plan_point_rows_other, port_plan_point_rows_argb8888, port_plan_point_rows_xrgb8888,
		  port_plan_point_rows_argb4444, port_plan_point_rows_argb1555, port_plan_point_rows_xrgb1555,
		  port_plan_point_rows_rgb565, port_plan_point_rows_y8, port_plan_point_rows_ay8, port_plan_point_rows_a8,
		  port_plan_point_rows_a8y8, port_plan_point_rows_other, port_plan_point_rows_other },
		{ port_plan_bilinear_rows_other, port_plan_bilinear_rows_argb8888, port_plan_bilinear_rows_xrgb8888,
		  port_plan_bilinear_rows_argb4444, port_plan_bilinear_rows_argb1555, port_plan_bilinear_rows_xrgb1555,
		  port_plan_bilinear_rows_rgb565, port_plan_bilinear_rows_y8, port_plan_bilinear_rows_ay8,
		  port_plan_bilinear_rows_a8, port_plan_bilinear_rows_a8y8, port_plan_bilinear_rows_other,
		  port_plan_bilinear_rows_other } };
	static port_plan_reader const swizzled[2][PORT_TEXEL_DXT1] = {
		{ port_plan_point_swizzled_other, port_plan_point_swizzled_argb8888, port_plan_point_swizzled_xrgb8888,
		  port_plan_point_swizzled_argb4444, port_plan_point_swizzled_argb1555, port_plan_point_swizzled_xrgb1555,
		  port_plan_point_swizzled_rgb565, port_plan_point_swizzled_y8, port_plan_point_swizzled_ay8,
		  port_plan_point_swizzled_a8, port_plan_point_swizzled_a8y8, port_plan_point_swizzled_other,
		  port_plan_point_swizzled_other },
		{ port_plan_bilinear_swizzled_other, port_plan_bilinear_swizzled_argb8888,
		  port_plan_bilinear_swizzled_xrgb8888, port_plan_bilinear_swizzled_argb4444,
		  port_plan_bilinear_swizzled_argb1555, port_plan_bilinear_swizzled_xrgb1555,
		  port_plan_bilinear_swizzled_rgb565, port_plan_bilinear_swizzled_y8, port_plan_bilinear_swizzled_ay8,
		  port_plan_bilinear_swizzled_a8, port_plan_bilinear_swizzled_a8y8, port_plan_bilinear_swizzled_other,
		  port_plan_bilinear_swizzled_other } };
	int kind = l->s.kind;
	/* the 8888 texels' parts at once (port_plan_bytes_four), where the
	   table's values come out of the SSE unit's division and the draw's
	   unit rounds to the nearest (its control word is the one the plan
	   begins in and the bands draw in) */
	l->bytes_four = port_plan_bytes_mode() && port_bytes_four_exact && !(_mm_getcsr() & 0x6000) &&
		(kind == PORT_TEXEL_ARGB8888 || kind == PORT_TEXEL_XRGB8888) && l->s.bytes == 4 &&
		(l->read == PORT_PLAN_READ_ROWS || l->read == PORT_PLAN_READ_SWIZZLED);
	switch (l->read)
	{
	case PORT_PLAN_READ_ROWS:
	case PORT_PLAN_READ_SWIZZLED:
	{
		port_plan_reader const (*table)[PORT_TEXEL_DXT1] = l->read == PORT_PLAN_READ_ROWS ? rows : swizzled;
		int at = kind > 0 && kind < PORT_TEXEL_P8 ? kind : 0;
		l->point = table[0][at];
		l->bilinear = table[1][at];
		return;
	}
	case PORT_PLAN_READ_BLOCKS:
		l->point = kind == PORT_TEXEL_DXT1 ? port_plan_point_blocks_dxt1 : kind == PORT_TEXEL_DXT3 ?
			port_plan_point_blocks_dxt3 : port_plan_point_blocks_dxt5;
		l->bilinear = kind == PORT_TEXEL_DXT1 ? port_plan_bilinear_blocks_dxt1 : kind == PORT_TEXEL_DXT3 ?
			port_plan_bilinear_blocks_dxt3 : port_plan_bilinear_blocks_dxt5;
		return;
	default:
		l->point = port_plan_point_texel;
		l->bilinear = port_plan_bilinear_texel;
		return;
	}
}

/* port_sample's */
static inline __attribute__((always_inline)) port_vec port_plan_sample(struct port_plan_level const *l, float u,
	float v, int linear, struct port_plan_band *bb, DWORD stage)
{
	return linear ? l->bilinear(l, u, v, bb, stage) : l->point(l, u, v, bb, stage);
}

/* port_sample_lod's for a flat texture (no cube map: the first face, no
   face offset) */
static inline __attribute__((always_inline)) port_vec port_plan_sample_levels(struct port_pixel_state const *state,
	struct port_plan_level const *levels, float u, float v, float lod, struct port_plan_band *bb, DWORD stage)
{
	struct port_plan_level const *l = &levels[0];
	struct port_sampler const *s = &l->s;
	if (!(lod > 0.0f))
	{
		if (!s->linear)
		{
			u *= l->width;
			v *= l->height;
		}
		return port_plan_sample(l, u, v, s->mag_filter == D3DTEXF_LINEAR, bb, stage);
	}
	{
		int linear = s->min_filter == D3DTEXF_LINEAR;
		DWORD first = (DWORD)lod;
		float part = lod - (float)first;
		port_vec out;
		if (first >= s->mip_levels)
		{
			first = s->mip_levels - 1;
			part = 0.0f;
		}
		if (s->mip_filter != D3DTEXF_LINEAR || first + 1 >= s->mip_levels)
			part = 0.0f;
		l = &levels[first];
		if (s->linear)
			out = port_plan_sample(l, u, v, linear, bb, stage);
		else
			out = port_plan_sample(l, u * l->width, v * l->height, linear, bb, stage);
		if (part > 0.0f)
		{
			struct port_plan_level const *n = &levels[first + 1];
			port_vec next = port_plan_sample(n, u * n->width, v * n->height, linear, bb, stage);
			out = out + (next - out) * port_vsplat(part);
			state->counts->mip_weighed++;
		}
		return out;
	}
}

static inline __attribute__((always_inline)) port_vec port_plan_sample_lod(struct port_pixel_state const *state,
	struct port_plan_texture const *t, float u, float v, float lod, struct port_plan_band *bb, DWORD stage)
{
	return port_plan_sample_levels(state, t->level, u, v, lod, bb, stage);
}

/* a flat stage's read, or the mean of its reads (port_sample_flat's steps
   through the plan's levels) */
static __attribute__((noinline)) port_vec port_plan_sample_spread(struct port_pixel_state const *state,
	struct port_plan_texture const *t, float u, float v, struct port_plan_band *bb, DWORD stage)
{
	float lod, step[2];
	unsigned count = port_spread_of(state, stage, t->numbers, t->most, &lod, step), i;
	port_vec first = port_plan_sample_levels(state, t->level, u + step[0] * port_spread_at[0][count],
		v + step[1] * port_spread_at[0][count], lod, bb, stage), sum = port_vsplat(0.0f);
	if (count < 2)
		return first;
	for (i = 1; i < count; i++)
		sum = sum + (port_plan_sample_levels(state, t->level, u + step[0] * port_spread_at[i][count],
			v + step[1] * port_spread_at[i][count], lod, bb, stage) - first);
	return first + sum * port_vsplat(port_spread_over[count]);
}

/* ---- a cube map's place and level of detail in the plan: graphics_lod.h's
   cube_place and cube_rho with their products side by side, a product a
   lane: each lane takes the steps the scalar code takes, on the same
   numbers in the same order (a lane that repeats another's product gives
   the same bits) ---- */

#pragma STDC FP_CONTRACT OFF

/* port_lodc_cube_place's: the two products in one */
static inline __attribute__((always_inline)) void port_plan_cube_place(float const d[3], float *index, float *u,
	float *v, int *valid)
{
	struct port_lodc_face face;
	float parts[3];
	port_vec place;
	port_lodc_face_of(d, &face);
	port_lodc_face_parts(&face, d, parts);
	*index = face.is_x ? (face.plus_x ? 0.0f : 1.0f) : face.is_y ? (face.plus_y ? 2.0f : 3.0f) :
		(face.plus_z ? 4.0f : 5.0f);
	place = ((port_vec){ parts[0], parts[1], parts[0], parts[1] } * port_vsplat(1.0f / face.safe) + port_vsplat(1.0f)) *
		port_vsplat(0.5f);
	*u = place[0];
	*v = place[1];
	*valid = face.valid;
}

/* port_lodc_cube_rho's (point: the stage's coordinates at the pixel and
   their changes in x and in y, as port_lodc_lookup_rho's mode 3 reads
   them): the place's two products in one, the four changes in texels
   (x's across and down, then y's) in one more */
static float port_plan_cube_rho(float const point[3][4], float width, float height)
{
	struct port_lodc_face face;
	float parts[3], change[2][3];
	port_vec over, place, across, along, half, texels;
	port_lodc_face_of(point[0], &face);
	port_lodc_face_parts(&face, point[0], parts);
	port_lodc_face_parts(&face, point[1], change[0]);
	port_lodc_face_parts(&face, point[2], change[1]);
	over = port_vsplat(1.0f / face.safe);
	place = (port_vec){ parts[0], parts[1], parts[0], parts[1] } * over;
	across = (port_vec){ change[0][0], change[0][1], change[1][0], change[1][1] };
	along = (port_vec){ change[0][2], change[0][2], change[1][2], change[1][2] };
	half = (port_vec){ width * 0.5f, height * 0.5f, width * 0.5f, height * 0.5f };
	texels = ((across - place * along) * over) * half;
	return port_lodc_rho(texels[0], texels[1], texels[2], texels[3]);
}

/* port_lookup_lod_with's for mode 3 (its counts too), from the rho and
   the half logarithm port_pixel_plan_lods_at left at the pixel (it works
   them out whenever it sets the point) */
static float port_plan_cube_lod(struct port_pixel_state const *state, struct port_plan_band const *bb, DWORD stage,
	float const numbers[8])
{
	float lod;
	if (!state->point_set)
		return 0.0f;
	lod = port_stage_lod(bb->cube_rho[stage], bb->cube_half[stage], numbers);
	if (lod > 0.0f && !port_level_free(&state->samplers[stage]))
	{
		state->counts->lookups_minified++;
		if (lod > 0.25f)
			state->counts->lookups_past_level0++;
	}
	return lod;
}

#pragma STDC FP_CONTRACT DEFAULT

/* port_sample_cube's, through the face's levels (a face number past the
   sixth, which the place never gives, through port_sample_cube itself) */
static void port_plan_cube(struct port_pixel_state const *state, struct port_plan_texture const *pt, DWORD stage,
	float const direction[3], float lod, struct port_plan_band *bb, float out[4])
{
	float index, u, v;
	int valid;
	port_vec got;
	/* port_lodc_cube_place's steps, its products side by side */
	port_plan_cube_place(direction, &index, &u, &v, &valid);
	if (!valid)
	{
		out[0] = out[1] = out[2] = out[3] = 0.0f;
		return;
	}
	if ((DWORD)index >= 6)
	{
		port_sample_cube(state, stage, direction, lod, out);
		return;
	}
	got = port_plan_sample_levels(state, pt->faces[(DWORD)index], u, v, lod, bb, stage);
	memcpy(out, &got, 4 * sizeof(float));
	state->counts->cube_lookups++;
}

/* port_plan_textures for a draw whose stages are all flat textures through
   the plan's reads (plan->flat): each stage's mode 1 path alone, the same
   steps (the coordinates over q unless q is 1, the read at the stage's
   level of detail), without the loop's switch, its tests and its frame */
static void port_plan_textures_flat(struct port_pixel_plan const *plan, struct port_plan_band *bb,
	struct port_pixel_state const *state, float const texture[4][4], port_vec *r)
{
	DWORD u;
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD stage = plan->used[u];
		float q = texture[stage][3] != 0.0f ? texture[stage][3] : 1.0f;
		float tu = texture[stage][0], tv = texture[stage][1];
		if (q != 1.0f)
		{
			float over = 1.0f / q;
			tu *= over;
			tv *= over;
		}
		if (plan->textures[stage].most > 1)
			r[PORT_REG_T0 + stage] = port_plan_sample_spread(state, &plan->textures[stage], tu, tv, bb, stage);
		else
			r[PORT_REG_T0 + stage] = port_plan_sample_lod(state, &plan->textures[stage], tu, tv, state->lods[stage], bb,
				stage);
	}
}

/* the texture stages (port_pixel_shade's), into the registers */
static void port_plan_textures(struct port_pixel_plan const *plan, struct port_plan_band *bb,
	struct port_pixel_state const *state, float const texture[4][4], port_vec *r)
{
	float dots[PORT_TEXTURE_STAGES] = { 0.0f, 0.0f, 0.0f, 0.0f };
	float vectors[PORT_TEXTURE_STAGES][3];
	DWORD stage, u;
	int c;
	if (plan->looks_up)
		memset(vectors, 0, sizeof(vectors));
	for (u = 0; u < plan->used_count; u++)
	{
		struct port_sampler const *s;
		stage = plan->used[u];
		s = &state->samplers[stage];
		struct port_plan_texture const *pt = &plan->textures[stage];
		DWORD mode = state->texture_modes[stage];
		float t[4];
		memcpy(t, &r[PORT_REG_T0 + stage], sizeof(t));
		switch (mode)
		{
		case 1:
			if (s->on)
			{
				float over = texture[stage][3] != 0.0f ? 1.0f / texture[stage][3] : 1.0f;
				if (s->kind == PORT_TEXEL_DEPTH24)
					port_sample_shadow(state, s, texture[stage], state->lods[stage], t);
				else if (pt->fast)
				{
					/* a product with 1 gives back what it multiplies, whatever
					   its value, so a q of 1 skips it */
					float tu = texture[stage][0], tv = texture[stage][1];
					if (over != 1.0f)
					{
						tu *= over;
						tv *= over;
					}
					r[PORT_REG_T0 + stage] = pt->most > 1 ? port_plan_sample_spread(state, pt, tu, tv, bb, stage) :
						port_plan_sample_lod(state, pt, tu, tv, state->lods[stage], bb, stage);
					continue;
				}
				else
					port_sample_flat(state, s, stage, texture[stage][0] * over, texture[stage][1] * over, t);
			}
			break;
		case 2:
			if (s->on)
			{
				float over = texture[stage][3] != 0.0f ? 1.0f / texture[stage][3] : 1.0f;
				if (s->kind == PORT_TEXEL_DEPTH24)
					port_sample_shadow(state, s, texture[stage], state->lods[stage], t);
				else
					port_sample_volume(state, s, texture[stage][0] * over, texture[stage][1] * over, texture[stage][2] * over,
						state->lods[stage], t);
			}
			break;
		case 3:
			if (s->on)
			{
				/* port_lookup_lod_with's steps for mode 3, rho and its
				   logarithm from port_pixel_plan_lods_at */
				float lod = port_plan_cube_lod(state, bb, stage, pt->numbers);
				if (pt->cube_fast)
					port_plan_cube(state, pt, stage, texture[stage], lod, bb, t);
				else
					port_sample_cube(state, stage, texture[stage], lod, t);
			}
			break;
		case 4:
			for (c = 0; c < 4; c++)
				t[c] = port_clamp(texture[stage][c], 0.0f, 1.0f);
			break;
		case 6:
			if (s->on)
			{
				float source[4], place[2];
				memcpy(source, &r[PORT_REG_T0 + state->input_textures[stage]], sizeof(source));
				port_pixel_push(stage, texture[stage], source, place);
				if (pt->fast)
				{
					r[PORT_REG_T0 + stage] = port_plan_sample_lod(state, pt, place[0], place[1], state->lods[stage], bb,
						stage);
					continue;
				}
				port_sample_lod(state, s, 0, place[0], place[1], state->lods[stage], t);
			}
			break;
		case 17: case 9: case 11: case 12:
		{
			float *vector = vectors[stage];
			float source[4];
			memcpy(source, &r[PORT_REG_T0 + state->input_textures[stage]], sizeof(source));
			port_dot_vector(source, state->dot_mappings[stage], vector);
			dots[stage] = texture[stage][0] * vector[0] + texture[stage][1] * vector[1] + texture[stage][2] * vector[2];
			if (mode == 9 && s->on)
			{
				float lod = port_lookup_lod_with(state, stage, mode, (float const (*)[3])vectors, pt->numbers);
				if (pt->fast)
				{
					r[PORT_REG_T0 + stage] = port_plan_sample_lod(state, pt, dots[1], dots[2], lod, bb, stage);
					state->counts->dot_lookups++;
					continue;
				}
				port_sample_lod(state, s, 0, dots[1], dots[2], lod, t);
			}
			else if (mode == 11 && s->on)
			{
				float normal[3];
				memcpy(source, &r[PORT_REG_T0 + state->input_textures[3]], sizeof(source));
				vector = vectors[3];
				port_dot_vector(source, state->dot_mappings[3], vector);
				normal[0] = dots[1];
				normal[1] = dots[2];
				normal[2] = texture[3][0] * vector[0] + texture[3][1] * vector[1] + texture[3][2] * vector[2];
				{
					float lod = port_lookup_lod_with(state, stage, mode, (float const (*)[3])vectors, pt->numbers);
					if (pt->cube_fast)
						port_plan_cube(state, pt, stage, normal, lod, bb, t);
					else
						port_sample_cube(state, stage, normal, lod, t);
				}
			}
			else if (mode == 12 && s->on)
			{
				float normal[3], eye[3], reflection[3], length, along;
				normal[0] = dots[1];
				normal[1] = dots[2];
				normal[2] = dots[3];
				eye[0] = texture[1][3];
				eye[1] = texture[2][3];
				eye[2] = texture[3][3];
				length = normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2];
				along = normal[0] * eye[0] + normal[1] * eye[1] + normal[2] * eye[2];
				along = length > 0.0f ? 2.0f * along * (1.0f / length) : 0.0f;
				for (c = 0; c < 3; c++)
					reflection[c] = normal[c] * along - eye[c];
				{
					float lod = port_lookup_lod_with(state, stage, mode, (float const (*)[3])vectors, pt->numbers);
					if (pt->cube_fast)
						port_plan_cube(state, pt, stage, reflection, lod, bb, t);
					else
						port_sample_cube(state, stage, reflection, lod, t);
				}
			}
			if (mode != 17)
				state->counts->dot_lookups++;
			break;
		}
		default:
			continue;
		}
		r[PORT_REG_T0 + stage] = port_vload(t);
	}
}

/* ---- the plan's combiners ---- */

static inline __attribute__((always_inline)) port_vec port_plan_read(port_vec const *r,
	struct port_plan_stage const *st, int k)
{
	struct port_plan_input in = st->input[k];
	port_vec v;
	if (in.whole == 1)
		v = r[in.color_slot];
	else if (in.whole == 2)
		v = port_vsplat(r[in.color_slot][3]);
	else
	{
		v = in.color_alpha ? port_vsplat(r[in.color_slot][3]) : r[in.color_slot];
		v[3] = r[in.alpha_slot][in.alpha_lane];
	}
	if (in.clamp_all)
		v = port_vclamp(v, 0.0f, 1.0f);
	else if (!in.clamp_none)
		v = port_vselect(st->clamp[k], port_vclamp(v, 0.0f, 1.0f), v);
	if (!in.negate_none)
		v = (port_vec)((port_ivec)v ^ st->negate[k]);
	return v * st->factor[k] + st->bias[k];
}

/* a slot no pixel writes: the zero register, a constant's */
static int port_plan_constant_slot(unsigned slot)
{
	return slot == PORT_REG_ZERO || slot >= PORT_PLAN_C0(0);
}

static inline __attribute__((always_inline)) port_vec port_plan_input_of(port_vec const *r,
	struct port_plan_stage const *st, int k)
{
	return st->known[k] ? st->known_value[k] : port_plan_read(r, st, k);
}

/* a product of two inputs, a dot product's sum in the colour lanes */
static inline __attribute__((always_inline)) port_vec port_plan_product(port_vec x, port_vec y, int dot)
{
	port_vec p = x * y;
	if (dot)
	{
		float sum = p[0] + p[1] + p[2];
		p[0] = p[1] = p[2] = sum;
	}
	return p;
}

static void port_plan_known_of(struct port_plan_stage *st, port_vec const *r)
{
	int k;
	for (k = 0; k < 4; k++)
	{
		st->known[k] = port_plan_constant_slot(st->input[k].color_slot) &&
			port_plan_constant_slot(st->input[k].alpha_slot);
		if (st->known[k])
			st->known_value[k] = port_plan_read(r, st, k);
	}
	st->ab_known = st->known[0] && st->known[1];
	st->cd_known = st->known[2] && st->known[3];
	if (st->ab_known)
		st->ab_value = port_plan_product(st->known_value[0], st->known_value[1], st->ab_dot);
	if (st->cd_known)
		st->cd_value = port_plan_product(st->known_value[2], st->known_value[3], st->cd_dot);
	/* the same values in every lane, for the spans */
	for (k = 0; k < 4; k++)
	{
		int part;
		for (part = 0; part < 4; part++)
			st->span_known[k][part] = port_vsplat(st->known[k] ? st->known_value[k][part] : 0.0f);
		st->span_ab[k] = port_vsplat(st->ab_known ? st->ab_value[k] : 0.0f);
		st->span_cd[k] = port_vsplat(st->cd_known ? st->cd_value[k] : 0.0f);
	}
}

static inline __attribute__((always_inline)) void port_plan_stage_run(struct port_pixel_plan const *plan,
	struct port_plan_stage const *st, port_vec *r)
{
	port_vec ab = port_vsplat(0.0f), cd = port_vsplat(0.0f), sum = port_vsplat(0.0f), value;
	int w;
	if (st->need_ab)
		ab = st->ab_known ? st->ab_value :
			port_plan_product(port_plan_input_of(r, st, 0), port_plan_input_of(r, st, 1), st->ab_dot);
	if (st->need_cd)
		cd = st->cd_known ? st->cd_value :
			port_plan_product(port_plan_input_of(r, st, 2), port_plan_input_of(r, st, 3), st->cd_dot);
	if (st->need_sum)
	{
		sum = ab + cd;
		if (st->muxes)
		{
			/* R0's alpha chooses (as the stage found it): its top bit or
			   its low bit */
			unsigned r0a = (unsigned)port_plan_lrint(plan, port_clamp(r[PORT_REG_R0][3], 0.0f, 1.0f) * 255.0f);
			int choose_cd = plan->mux_msb ? (r0a & 0x80) != 0 : (r0a & 1) != 0;
			sum = port_vselect(st->mux, choose_cd ? cd : ab, sum);
		}
		sum = port_vclamp((sum - st->scale_bias) * st->scale_factor, -1.0f, 1.0f);
	}
	/* AB and CD scaled when a write keeps them (the values no write reads
	   are not worked out) */
	if (st->need_ab && st->keep_ab)
		ab = port_vclamp((ab - st->scale_bias) * st->scale_factor, -1.0f, 1.0f);
	if (st->need_cd && st->keep_cd)
		cd = port_vclamp((cd - st->scale_bias) * st->scale_factor, -1.0f, 1.0f);
	for (w = 0; w < st->writes; w++)
	{
		struct port_plan_write const *write = &st->write[w];
		switch (write->source)
		{
		case PORT_PLAN_AB: value = ab; break;
		case PORT_PLAN_CD: value = cd; break;
		case PORT_PLAN_SUM: value = sum; break;
		case PORT_PLAN_AB_BLUE: value = port_vsplat(ab[2]); break;
		default: value = port_vsplat(cd[2]); break;
		}
		r[write->slot] = port_vselect(write->lanes, value, r[write->slot]);
	}
}

/* port_vfinal_input's */
static inline __attribute__((always_inline)) port_vec port_plan_final_read(port_vec const *r,
	struct port_plan_final_input in, port_vec sum, port_vec ef)
{
	port_vec value;
	switch (in.kind)
	{
	case PORT_PLAN_FINAL_SUM: value = sum; break;
	case PORT_PLAN_FINAL_EF: value = ef; break;
	case PORT_PLAN_FINAL_ZERO: value = port_vsplat(0.0f); break;
	default: value = in.alpha ? port_vsplat(r[in.slot][3]) : r[in.slot]; break;
	}
	value = port_vclamp(value, 0.0f, 1.0f);
	return in.invert ? port_vsplat(1.0f) - value : value;
}

/* a final input that reads a constant alone (the zero register, a final
   constant) or nothing (zero) */
static int port_plan_final_constant(struct port_plan_final_input in)
{
	return in.kind == PORT_PLAN_FINAL_ZERO || (in.kind == PORT_PLAN_FINAL_SLOT && port_plan_constant_slot(in.slot));
}

static void port_plan_final_known_of(struct port_pixel_plan *plan, port_vec const *r)
{
	port_vec zero = port_vsplat(0.0f);
	int k;
	plan->needs_sum = plan->needs_ef = 0;
	for (k = 0; k < 6; k++)
	{
		plan->final_known[k] = port_plan_final_constant(plan->final[k]);
		if (plan->final_known[k])
			plan->final_value[k] = port_plan_final_read(r, plan->final[k], zero, zero);
		if (k >= 2 && plan->final[k].kind == PORT_PLAN_FINAL_SUM)
			plan->needs_sum = 1;
		if (k >= 2 && plan->final[k].kind == PORT_PLAN_FINAL_EF)
			plan->needs_ef = 1;
	}
	plan->abc_known = plan->final_known[2] && plan->final_known[3] && plan->final_known[4];
	if (plan->abc_known)
	{
		port_vec a = plan->final_value[2], b = plan->final_value[3], c = plan->final_value[4];
		plan->abc_value = a * b + (port_vsplat(1.0f) - a) * c;
	}
	/* the same values in every lane, for the spans */
	for (k = 0; k < 6; k++)
	{
		int part;
		for (part = 0; part < 4; part++)
			plan->span_final[k][part] = port_vsplat(plan->final_known[k] ? plan->final_value[k][part] : 0.0f);
	}
	for (k = 0; k < 4; k++)
		plan->span_abc[k] = port_vsplat(plan->abc_known ? plan->abc_value[k] : 0.0f);
}

static inline __attribute__((always_inline)) port_vec port_plan_final_input(struct port_pixel_plan const *plan,
	port_vec const *r, int k, port_vec sum, port_vec ef)
{
	return plan->final_known[k] ? plan->final_value[k] : port_plan_final_read(r, plan->final[k], sum, ef);
}

static void port_plan_combine(struct port_pixel_plan const *plan, port_vec *r, float out[4])
{
	port_vec zero = port_vsplat(0.0f), e, f, v1, r0, sum = zero, ef = zero, a, b, c, d, rgb;
	float g;
	DWORD i;
	for (i = 0; i < plan->count; i++)
		port_plan_stage_run(plan, &plan->stages[i], r);
	/* V1 + R0 and E times F where an input reads them (an input reads
	   either or neither) */
	if (plan->needs_ef)
	{
		e = port_plan_final_input(plan, r, 0, zero, zero);
		f = port_plan_final_input(plan, r, 1, zero, zero);
		ef = e * f;
	}
	if (plan->needs_sum)
	{
		v1 = port_vclamp(r[PORT_REG_V1], 0.0f, 1.0f);
		r0 = port_vclamp(r[PORT_REG_R0], 0.0f, 1.0f);
		if (plan->v1_invert)
			v1 = port_vsplat(1.0f) - v1;
		if (plan->r0_invert)
			r0 = port_vsplat(1.0f) - r0;
		sum = v1 + r0;
		if (plan->sum_clamp)
			sum = port_vclamp(sum, 0.0f, 1.0f);
	}
	d = port_plan_final_input(plan, r, 5, sum, ef);
	g = port_clamp(r[plan->g_slot][plan->g_lane], 0.0f, 1.0f);
	if (plan->g_invert)
		g = 1.0f - g;
	if (plan->abc_known)
		rgb = port_vclamp(plan->abc_value + d, 0.0f, 1.0f);
	else
	{
		a = port_plan_final_input(plan, r, 2, sum, ef);
		b = port_plan_final_input(plan, r, 3, sum, ef);
		c = port_plan_final_input(plan, r, 4, sum, ef);
		rgb = port_vclamp(a * b + (port_vsplat(1.0f) - a) * c + d, 0.0f, 1.0f);
	}
	out[0] = rgb[0];
	out[1] = rgb[1];
	out[2] = rgb[2];
	out[3] = port_clamp(g, 0.0f, 1.0f);
}

/* ---- the check's reports ---- */

static unsigned long port_code_totals[2];   /* spans run both ways, different */
static int port_pixel_code_mode(void);
static unsigned long port_plan_totals[6];   /* compared, colour, level of detail, alpha test and blend, bytes, bytes compared */
static unsigned port_plan_reported;

static void port_plan_report_difference(char const *what, struct port_pixel_state const *state, float const plan_value[4],
	float const reference[4])
{
	unsigned a[4], b[4];
	if (__sync_fetch_and_add(&port_plan_reported, 1) >= 20)
		return;
	memcpy(a, plan_value, sizeof(a));
	memcpy(b, reference, sizeof(b));
	fprintf(stderr, "graphics: pixel plan check: %s differs: plan %08x %08x %08x %08x, interpreter %08x %08x %08x %08x "
		"(program %d, stages %u, modes %u %u %u %u)\n", what, a[0], a[1], a[2], a[3], b[0], b[1], b[2], b[3], state->program,
		(unsigned)(state->definition.PSCombinerCount & 0xff), (unsigned)state->texture_modes[0],
		(unsigned)state->texture_modes[1], (unsigned)state->texture_modes[2], (unsigned)state->texture_modes[3]);
}

/* under the plan's check, the spans whose levels of detail were worked out
   at once, and those handed back to be worked out pixel by pixel (a value
   that was not a number: port_pixel_plan_span_lods) */
static void port_plan_span_lods_report(char const *when)
{
	unsigned long spans = 0, redone = 0;
	DWORD band;
	for (band = 0; band < PORT_PLAN_BANDS; band++)
	{
		spans += port_plan_waits[band].spans;
		redone += port_plan_waits[band].redone;
	}
	fprintf(stderr, "graphics: pixel span levels: %s%lu spans worked out at once, %lu of them redone pixel by pixel\n",
		when, spans, redone);
}

/* the checks' totals, the sums of the bands' counts (each count grows
   only, written by the thread that holds its band; a sum taken while bands
   draw may lack their last counts, and the next has them) */
static void port_plan_sum_totals(void)
{
	unsigned long plan_sums[6] = { 0, 0, 0, 0, 0, 0 }, code_sums[2] = { 0, 0 };
	DWORD band;
	for (band = 0; band < PORT_PLAN_BANDS; band++)
	{
		struct port_plan_band const *b = &port_plan_bands[band];
		plan_sums[0] += __atomic_load_n(&b->compared, __ATOMIC_RELAXED);
		plan_sums[1] += __atomic_load_n(&b->colour_different, __ATOMIC_RELAXED);
		plan_sums[2] += __atomic_load_n(&b->lod_different, __ATOMIC_RELAXED);
		plan_sums[3] += __atomic_load_n(&b->finish_different, __ATOMIC_RELAXED);
		plan_sums[4] += __atomic_load_n(&b->bytes_different, __ATOMIC_RELAXED);
		plan_sums[5] += __atomic_load_n(&b->bytes_compared, __ATOMIC_RELAXED);
		code_sums[0] += __atomic_load_n(&b->code_compared, __ATOMIC_RELAXED);
		code_sums[1] += __atomic_load_n(&b->code_different, __ATOMIC_RELAXED);
	}
	memcpy(port_plan_totals, plan_sums, sizeof(port_plan_totals));
	memcpy(port_code_totals, code_sums, sizeof(port_code_totals));
}

void port_pixel_plan_end(struct port_pixel_plan *plan)
{
	if (!plan)
		return;
	if (plan->check)
	{
		static unsigned long last_different, printed_draws;
		unsigned long different;
		port_plan_sum_totals();
		different = port_plan_totals[1] + port_plan_totals[2] + port_plan_totals[3] + port_plan_totals[4];
		if (different != last_different || plan->draws - printed_draws >= 500 || printed_draws == 0)
		{
			fprintf(stderr, "graphics: pixel plan check: %lu draws, %lu pixels shaded both ways, %lu different "
				"(colour %lu, level of detail %lu, alpha test and blend %lu); %lu pixels' bytes compared, %lu different\n",
				plan->draws, port_plan_totals[0], port_plan_totals[1] + port_plan_totals[2] + port_plan_totals[3],
				port_plan_totals[1], port_plan_totals[2], port_plan_totals[3], port_plan_totals[5], port_plan_totals[4]);
			port_plan_span_lods_report("");
			last_different = different;
			printed_draws = plan->draws;
		}
	}
	/* the machine code's check */
	if (plan->code_check)
	{
		static unsigned long last_different, printed_draws;
		port_plan_sum_totals();
		if (port_code_totals[1] != last_different || port_code_draws_all - printed_draws >= 500 || printed_draws == 0)
		{
			fprintf(stderr, "graphics: pixel code check: %lu draws with code (%lu left to the combiners), "
				"%lu spans run both ways, %lu different\n", port_code_draws_all, port_code_refused_all,
				port_code_totals[0], port_code_totals[1]);
			last_different = port_code_totals[1];
			printed_draws = port_code_draws_all;
		}
	}
	__sync_lock_release(&plan->busy);
}

/* the check's last counts when the program ends normally (a run stopped
   by a signal it cannot take ends without them: the lines above every 500 draws
   and at each difference stand) */
static void port_plan_last_report(void)
{
	/* the plans' draws over every plan (the pool's too) */
	int checked = port_pixel_plan_mode() == 2;
	port_plan_sum_totals();   /* the bands' counts as they stand at the end */
	if (checked && port_plan_draws_all)
		fprintf(stderr, "graphics: pixel plan check: at the end, %lu draws, %lu pixels shaded both ways, %lu different "
			"(colour %lu, level of detail %lu, alpha test and blend %lu); %lu pixels' bytes compared, %lu different\n",
			port_plan_draws_all, port_plan_totals[0], port_plan_totals[1] + port_plan_totals[2] + port_plan_totals[3],
			port_plan_totals[1], port_plan_totals[2], port_plan_totals[3], port_plan_totals[5], port_plan_totals[4]);
	if (checked && port_plan_draws_all)
		port_plan_span_lods_report("at the end, ");
	if (port_pixel_code_mode() == 2 && port_plan_draws_all)
		fprintf(stderr, "graphics: pixel code check: at the end, %lu draws with code (%lu left to the combiners), "
			"%lu spans run both ways, %lu different\n", port_code_draws_all, port_code_refused_all, port_code_totals[0],
			port_code_totals[1]);
}

void port_pixel_plan_bytes(struct port_pixel_plan *plan, unsigned band, int same)
{
	(void)plan;   /* (the band's part is not the plan's) */
	port_plan_bands[band].bytes_compared++;
	if (!same)
		port_plan_bands[band].bytes_different++;
}

/* ---- the plan's pixel: port_pixel_shade's steps ---- */

int port_pixel_plan_shade(struct port_pixel_plan *plan, unsigned band, struct port_pixel_state const *state,
	float const diffuse[4], float const specular[4], float const texture[4][4], float fog, float out[4])
{
	struct port_plan_band *b = &port_plan_bands[band];
	port_vec *r = b->r;
	DWORD i;
	if (!plan->program)
		memcpy(out, diffuse, 4 * sizeof(float));
	else
	{
		for (i = 0; i < 16; i++)
			r[i] = port_vsplat(0.0f);
		r[PORT_REG_V0] = port_vclamp(port_vload(diffuse), 0.0f, 1.0f);
		r[PORT_REG_V1] = port_vclamp(port_vload(specular), 0.0f, 1.0f);
		r[PORT_REG_FOG] = plan->fog_color;
		if (plan->fog)
			r[PORT_REG_FOG][3] = port_clamp(fog, 0.0f, 1.0f);
		if (plan->flat)
			port_plan_textures_flat(plan, b, state, texture, r);
		else
			port_plan_textures(plan, b, state, texture, r);
		/* R0 starts with stage 0's alpha */
		r[PORT_REG_R0][3] = r[PORT_REG_T0][3];
		port_plan_combine(plan, r, out);
		state->counts->shaded++;
	}
	if (plan->check)
	{
		float reference[4];
		memcpy(b->shadow.lods, state->lods, sizeof(b->shadow.lods));
		memcpy(b->shadow.point, state->point, sizeof(b->shadow.point));
		b->shadow.point_set = state->point_set;
		port_pixel_shade(&b->shadow, diffuse, specular, texture, fog, reference);
		b->compared++;
		if (memcmp(reference, out, sizeof(reference)) != 0)
		{
			b->colour_different++;
			port_plan_report_difference("a colour", state, out, reference);
		}
	}
	return 1;
}

/* ---- spans: PORT_SPAN pixels through the combiners together ----

   port_pixel_plan_shade takes a pixel through the combiners with the four
   parts of a register (red, green, blue, alpha) in the four lanes of a
   vector, and decides each of the plan's choices (which slot and part an
   input reads, a clamp, a sign, a write's lanes) again at every pixel. A
   span turns that round: the four lanes are four pixels of a row, a
   register is four vectors (its parts), and each choice is made once for
   the span's pixels. Each pixel's value in each lane goes through exactly
   the steps port_plan_stage_run and port_plan_combine give it, on the
   same values, in the same order (a lane step of the plan is the same
   step on the part's vector of pixels; a dot product's sum is the red
   plus the green, plus the blue, as there), so every pixel's colour is
   the plan's, bit for bit, which the check compares with the
   interpreter's at every pixel.

   graphics_raster.c gives each pixel of a span to
   port_pixel_plan_span_pixel right after the pixel's level of detail, in
   the pixel's turn: its textures are read and its inputs kept (the
   textures read the level of detail and the places the raster stage set
   for that pixel). After the span's last pixel, or at the end of a row,
   port_pixel_plan_span_shade runs the combiners on the span and gives
   each pixel's colour back; the raster stage then finishes the pixels in
   their order (the alpha test, the blend, the tests and writes after:
   the span's pixels are different pixels of one triangle, so none of
   these reads what another of them writes). A span of fewer pixels fills
   its other lanes with its first pixel's inputs, worked out and never
   kept. */

int port_pixel_plan_spans(struct port_pixel_plan const *plan)
{
	return plan->spans;
}

void port_pixel_plan_span_pixel(struct port_pixel_plan *plan, unsigned band, unsigned lane,
	struct port_pixel_state const *state, float const diffuse[4], float const specular[4], float const texture[4][4],
	float fog)
{
	struct port_plan_band *b = &port_plan_bands[band];
	port_vec t[16], fog_register;
	DWORD stage;
	/* port_pixel_shade's registers before the combiners: the texture
	   stages read and set only T0 to T3, which start at 0 */
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		t[PORT_REG_T0 + stage] = port_vsplat(0.0f);
	b->span_in[0][lane] = port_vclamp(port_vload(diffuse), 0.0f, 1.0f);
	b->span_in[1][lane] = port_vclamp(port_vload(specular), 0.0f, 1.0f);
	fog_register = plan->fog_color;
	if (plan->fog)
		fog_register[3] = port_clamp(fog, 0.0f, 1.0f);
	b->span_in[2][lane] = fog_register;
	if (plan->flat)
		port_plan_textures_flat(plan, b, state, texture, t);
	else
		port_plan_textures(plan, b, state, texture, t);
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		b->span_in[3 + stage][lane] = t[PORT_REG_T0 + stage];
	state->counts->shaded++;
	if (plan->check)
	{
		/* the interpreter at the pixel's own level of detail and places */
		memcpy(b->shadow.lods, state->lods, sizeof(b->shadow.lods));
		memcpy(b->shadow.point, state->point, sizeof(b->shadow.point));
		b->shadow.point_set = state->point_set;
		port_pixel_shade(&b->shadow, diffuse, specular, texture, fog, b->span_reference[lane]);
	}
}

/* four pixels' four parts (a vector a pixel) as four parts' pixels (a
   vector a part), and back: moves only */
static inline __attribute__((always_inline)) void port_span_turn(port_vec const in[4], port_vec out[4])
{
	port_vec t0 = __builtin_shufflevector(in[0], in[1], 0, 4, 1, 5);
	port_vec t1 = __builtin_shufflevector(in[2], in[3], 0, 4, 1, 5);
	port_vec t2 = __builtin_shufflevector(in[0], in[1], 2, 6, 3, 7);
	port_vec t3 = __builtin_shufflevector(in[2], in[3], 2, 6, 3, 7);
	out[0] = __builtin_shufflevector(t0, t1, 0, 1, 4, 5);
	out[1] = __builtin_shufflevector(t0, t1, 2, 3, 6, 7);
	out[2] = __builtin_shufflevector(t2, t3, 0, 1, 4, 5);
	out[3] = __builtin_shufflevector(t2, t3, 2, 3, 6, 7);
}

/* port_plan_read's steps on one part (its lane) for the span's pixels */
static inline __attribute__((always_inline)) port_vec port_span_read(port_vec (*s)[4], struct port_plan_stage const *st,
	int k, int lane)
{
	struct port_span_part part = st->span[k][lane];
	port_vec v = s[part.slot][part.part];
	if (part.clamp)
		v = port_vclamp(v, 0.0f, 1.0f);
	if (part.negate)
		v = (port_vec)((port_ivec)v ^ (port_ivec){ (int)0x80000000u, (int)0x80000000u, (int)0x80000000u,
			(int)0x80000000u });
	return v * st->span_factor[k][lane] + st->span_bias[k][lane];
}

/* port_plan_input_of's: an input's four parts */
static inline __attribute__((always_inline)) void port_span_input(port_vec (*s)[4], struct port_plan_stage const *st,
	int k, port_vec out[4])
{
	int part;
	if (st->known[k])
		for (part = 0; part < 4; part++)
			out[part] = st->span_known[k][part];
	else
		for (part = 0; part < 4; part++)
			out[part] = port_span_read(s, st, k, part);
}

/* port_plan_product's: the parts' products, a dot product's sum (red
   plus green, plus blue) in the colour parts */
static inline __attribute__((always_inline)) void port_span_product(port_vec const x[4], port_vec const y[4], int dot,
	port_vec out[4])
{
	int part;
	for (part = 0; part < 4; part++)
		out[part] = x[part] * y[part];
	if (dot)
	{
		port_vec sum = out[0] + out[1] + out[2];
		out[0] = out[1] = out[2] = sum;
	}
}

/* port_plan_stage_run's steps, part by part */
static inline __attribute__((always_inline)) void port_span_stage_run(struct port_pixel_plan const *plan,
	struct port_plan_stage const *st, port_vec (*s)[4])
{
	port_vec ab[4], cd[4], sum[4], x[4], y[4];
	int part, w;
	if (st->need_ab)
	{
		if (st->ab_known)
			for (part = 0; part < 4; part++)
				ab[part] = st->span_ab[part];
		else
		{
			port_span_input(s, st, 0, x);
			port_span_input(s, st, 1, y);
			port_span_product(x, y, st->ab_dot, ab);
		}
	}
	if (st->need_cd)
	{
		if (st->cd_known)
			for (part = 0; part < 4; part++)
				cd[part] = st->span_cd[part];
		else
		{
			port_span_input(s, st, 2, x);
			port_span_input(s, st, 3, y);
			port_span_product(x, y, st->cd_dot, cd);
		}
	}
	if (st->need_sum)
	{
		for (part = 0; part < 4; part++)
			sum[part] = ab[part] + cd[part];
		if (st->muxes)
		{
			/* each pixel's R0 alpha chooses, as the stage found it */
			port_ivec choose;
			int pixel;
			for (pixel = 0; pixel < PORT_SPAN; pixel++)
			{
				unsigned r0a = (unsigned)port_plan_lrint(plan, port_clamp(s[PORT_REG_R0][3][pixel], 0.0f, 1.0f) * 255.0f);
				int choose_cd = plan->mux_msb ? (r0a & 0x80) != 0 : (r0a & 1) != 0;
				choose[pixel] = choose_cd ? -1 : 0;
			}
			for (part = 0; part < 4; part++)
				if (st->mux[part])
					sum[part] = port_vselect(choose, cd[part], ab[part]);
		}
		for (part = 0; part < 4; part++)
			sum[part] = port_vclamp((sum[part] - st->span_scale_bias[part]) * st->span_scale_factor[part], -1.0f, 1.0f);
	}
	/* as port_plan_stage_run, AB and CD scaled when a write keeps them */
	if (st->need_ab && st->keep_ab)
		for (part = 0; part < 4; part++)
			ab[part] = port_vclamp((ab[part] - st->span_scale_bias[part]) * st->span_scale_factor[part], -1.0f, 1.0f);
	if (st->need_cd && st->keep_cd)
		for (part = 0; part < 4; part++)
			cd[part] = port_vclamp((cd[part] - st->span_scale_bias[part]) * st->span_scale_factor[part], -1.0f, 1.0f);
	for (w = 0; w < st->writes; w++)
	{
		struct port_plan_write const *write = &st->write[w];
		for (part = 0; part < 4; part++)
		{
			port_vec value;
			if (!write->lanes[part])
				continue;
			switch (write->source)
			{
			case PORT_PLAN_AB: value = ab[part]; break;
			case PORT_PLAN_CD: value = cd[part]; break;
			case PORT_PLAN_SUM: value = sum[part]; break;
			case PORT_PLAN_AB_BLUE: value = ab[2]; break;
			default: value = cd[2]; break;
			}
			s[write->slot][part] = value;
		}
	}
}

/* port_plan_final_read's and port_plan_final_input's, on one part */
static inline __attribute__((always_inline)) port_vec port_span_final_input(struct port_pixel_plan const *plan,
	port_vec (*s)[4], int k, int part, port_vec sum, port_vec ef)
{
	struct port_plan_final_input in = plan->final[k];
	port_vec value;
	if (plan->final_known[k])
		return plan->span_final[k][part];
	switch (in.kind)
	{
	case PORT_PLAN_FINAL_SUM: value = sum; break;
	case PORT_PLAN_FINAL_EF: value = ef; break;
	case PORT_PLAN_FINAL_ZERO: value = port_vsplat(0.0f); break;
	default: value = s[in.slot][in.alpha ? 3 : part]; break;
	}
	value = port_vclamp(value, 0.0f, 1.0f);
	return in.invert ? port_vsplat(1.0f) - value : value;
}

/* port_plan_combine's steps, part by part: the colour's three parts and
   the alpha */
static void port_span_combine(struct port_pixel_plan const *plan, port_vec (*s)[4], port_vec out[4])
{
	port_vec zero = port_vsplat(0.0f), g;
	DWORD i;
	int part;
	for (i = 0; i < plan->count; i++)
		port_span_stage_run(plan, &plan->stages[i], s);
	for (part = 0; part < 3; part++)
	{
		port_vec sum = zero, ef = zero, d;
		if (plan->needs_ef)
		{
			port_vec e = port_span_final_input(plan, s, 0, part, zero, zero);
			port_vec f = port_span_final_input(plan, s, 1, part, zero, zero);
			ef = e * f;
		}
		if (plan->needs_sum)
		{
			port_vec v1 = port_vclamp(s[PORT_REG_V1][part], 0.0f, 1.0f);
			port_vec r0 = port_vclamp(s[PORT_REG_R0][part], 0.0f, 1.0f);
			if (plan->v1_invert)
				v1 = port_vsplat(1.0f) - v1;
			if (plan->r0_invert)
				r0 = port_vsplat(1.0f) - r0;
			sum = v1 + r0;
			if (plan->sum_clamp)
				sum = port_vclamp(sum, 0.0f, 1.0f);
		}
		d = port_span_final_input(plan, s, 5, part, sum, ef);
		if (plan->abc_known)
			out[part] = port_vclamp(plan->span_abc[part] + d, 0.0f, 1.0f);
		else
		{
			port_vec a = port_span_final_input(plan, s, 2, part, sum, ef);
			port_vec b = port_span_final_input(plan, s, 3, part, sum, ef);
			port_vec c = port_span_final_input(plan, s, 4, part, sum, ef);
			out[part] = port_vclamp(a * b + (port_vsplat(1.0f) - a) * c + d, 0.0f, 1.0f);
		}
	}
	g = port_vclamp(s[plan->g_slot][plan->g_lane], 0.0f, 1.0f);
	if (plan->g_invert)
		g = port_vsplat(1.0f) - g;
	out[3] = port_vclamp(g, 0.0f, 1.0f);
}

/* ---- the plan's combiners as machine code ----

   port_span_combine reads each stage's description at every span: each
   input part's slot, part, clamp and sign, which products, sums and
   writes the stage has, each a test. A draw's description does not
   change while it is drawn, so port_plan_code_of writes, once a draw,
   the host's own instructions for port_span_combine's steps with every
   one of those decided: straight-line code that does only the
   arithmetic. Each step is the same operation on the same values in the
   same order as port_span_combine's (the packed SSE operations a vector
   expression compiles to: multiply, add, subtract, exclusive or for the
   sign, and port_vclamp's two choices, which are exactly the packed
   minimum with the bound first and then the packed maximum with the
   bound first, the not-a-number and zero cases included), so the parts
   it gives are the same bits.

   The code works on the span's registers (b->s) and keeps its working
   values right after them (b->span_work), both from the one address it
   is given; it reads the stage's numbers (factors, addends, scales,
   known values) where the plan keeps them, at their own addresses (the
   plan is one static object). Only on a 32-bit x86 host. Elsewhere, where
   the host gives no memory to run, and for a draw whose stages choose by
   R0's alpha (the multiplexer) when the plan does not round to the nearest
   (its lrintf then rounds through the x87 unit's mode), the span runs
   port_span_combine.

   The code for a draw goes into its plan's own region of one mapping, so a
   region is written again only when its plan is given to another draw
   (each draw's bands have all finished before that: port_pixel_plan_end).

   HALO2_PORT_PIXEL_CODE: unset or 1, the code runs; 0, never (every span
   through port_span_combine); check, each span runs both, from the same
   registers, takes port_span_combine's parts and counts the spans whose
   parts differ (a line on the error output at a difference and every
   500 draws, like the plan's check). */

static int port_pixel_code_mode(void)
{
	static int mode = -1;
	if (mode < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_CODE");
		int got = asked && strcmp(asked, "0") == 0 ? 0 : asked && strcmp(asked, "check") == 0 ? 2 : 1;
		if (got == 2)
			port_pixel_at_end(port_plan_last_report, &port_plan_last_told);
		mode = got;
	}
	return mode;
}

/* the memory is the runtime's (port_host_code_memory), which gives it on
   both hosts, so the Windows image runs the draws' code too */
#if defined(__i386__)
#include "../runtime/host_memory.h"
#define PORT_CODE_HOST 1
#else
#define PORT_CODE_HOST 0
#endif

/* (a region's first part is the code for four pixels', the rest the one
   for eight's) */
#define PORT_CODE_REGION_BYTES 49152
#define PORT_CODE_FOUR_BYTES 24576
/* a region for each plan, its own (the pool's plans in order, then the one
   plan of a draw drawn at once): a plan's code is written only when the
   plan is begun, after the draw that had it before is done
   (port_pixel_plan_end), so no thread is in it; and two plans begun at the
   same time on two threads (graphics_raster.c sets queued draws up ahead
   on its drawing threads) write two regions. */
#define PORT_CODE_REGIONS (PORT_PLAN_POOL + 1)

#if PORT_CODE_HOST

/* the numbers the code reads that are no stage's: each in every lane */
static port_vec const port_code_zero = { 0.0f, 0.0f, 0.0f, 0.0f };
static port_vec const port_code_one = { 1.0f, 1.0f, 1.0f, 1.0f };
static port_vec const port_code_minus_one = { -1.0f, -1.0f, -1.0f, -1.0f };
static port_ivec const port_code_sign = { (int)0x80000000u, (int)0x80000000u, (int)0x80000000u, (int)0x80000000u };
static port_vec const port_code_255 = { 255.0f, 255.0f, 255.0f, 255.0f };
static port_vec const port_code_2_23 = { 8388608.0f, 8388608.0f, 8388608.0f, 8388608.0f };
static port_ivec const port_code_bit_msb = { 0x80, 0x80, 0x80, 0x80 };
static port_ivec const port_code_bit_lsb = { 1, 1, 1, 1 };
static port_ivec const port_code_int_zero = { 0, 0, 0, 0 };

/* the packed operations (the second byte after 0x0f) */
enum
{
	PORT_CODE_LOAD = 0x28, PORT_CODE_STORE = 0x29, PORT_CODE_ADD = 0x58, PORT_CODE_MUL = 0x59, PORT_CODE_SUB = 0x5c,
	PORT_CODE_MIN = 0x5d, PORT_CODE_MAX = 0x5f, PORT_CODE_XOR = 0x57, PORT_CODE_AND = 0x54, PORT_CODE_AND_NOT = 0x55,
	PORT_CODE_OR = 0x56,
	/* with a prefix byte (the second byte below; 0 for none): the
	   truncating conversion to whole numbers (f3), and the whole numbers'
	   and and equality (66) */
	PORT_CODE_TRUNCATE = 0xf35b, PORT_CODE_INT_AND = 0x66db, PORT_CODE_INT_EQUAL = 0x6676
};

/* where a value is: at an address of its own (a constant, a number of
   the plan's), or at an offset from the span's registers (a register's
   part, a working value) */
struct port_code_place
{
	void const *address;
	long offset;
};

struct port_code
{
	unsigned char *at, *end;
	int failed;
};

static inline void port_code_byte(struct port_code *c, unsigned value)
{
	if (c->at < c->end)
		*c->at++ = (unsigned char)value;
	else
		c->failed = 1;
}

static void port_code_word(struct port_code *c, uint32_t value)
{
	port_code_byte(c, value & 0xff);
	port_code_byte(c, (value >> 8) & 0xff);
	port_code_byte(c, (value >> 16) & 0xff);
	port_code_byte(c, (value >> 24) & 0xff);
}

/* operation xmm, place (a store: place, xmm). An address of its own is
   given whole (mod 00, r/m 101); an offset is from eax (mod 10, r/m 000) */
static void port_code_op(struct port_code *c, unsigned op, unsigned xmm, struct port_code_place place)
{
	if (op > 0xff)
		port_code_byte(c, op >> 8);
	port_code_byte(c, 0x0f);
	port_code_byte(c, op & 0xff);
	if (place.address)
	{
		port_code_byte(c, 0x05 | (xmm << 3));
		port_code_word(c, (uint32_t)(uintptr_t)place.address);
	}
	else
	{
		port_code_byte(c, 0x80 | (xmm << 3));
		port_code_word(c, (uint32_t)place.offset);
	}
}

/* operation xmm, from (two registers) */
static void port_code_ops(struct port_code *c, unsigned op, unsigned xmm, unsigned from)
{
	if (op > 0xff)
		port_code_byte(c, op >> 8);
	port_code_byte(c, 0x0f);
	port_code_byte(c, op & 0xff);
	port_code_byte(c, 0xc0 | (xmm << 3) | from);
}

static struct port_code_place port_code_at(void const *address)
{
	struct port_code_place place;
	place.address = address;
	place.offset = 0;
	return place;
}

/* a slot's part of the span's registers, and a working value */
static struct port_code_place port_code_slot(unsigned slot, unsigned part)
{
	struct port_code_place place;
	place.address = NULL;
	place.offset = (long)((slot * 4 + part) * sizeof(port_vec));
	return place;
}

static struct port_code_place port_code_work(unsigned index)
{
	struct port_code_place place;
	place.address = NULL;
	place.offset = (long)(offsetof(struct port_plan_band, span_work) - offsetof(struct port_plan_band, s) +
		index * sizeof(port_vec));
	return place;
}

/* port_vclamp(xmm, low, high), through spare: high < v ? high : v is the
   packed minimum with high first; low > kept ? low : kept the packed
   maximum with low first (each takes its second operand on a not-a-number
   or two equal values, as the choice does) */
static void port_code_clamp(struct port_code *c, unsigned xmm, unsigned spare, void const *low, void const *high)
{
	port_code_op(c, PORT_CODE_LOAD, spare, port_code_at(high));
	port_code_ops(c, PORT_CODE_MIN, spare, xmm);
	port_code_op(c, PORT_CODE_LOAD, xmm, port_code_at(low));
	port_code_ops(c, PORT_CODE_MAX, xmm, spare);
}

/* 1 - xmm, through spare (the result back in xmm) */
static void port_code_invert(struct port_code *c, unsigned xmm, unsigned spare)
{
	port_code_op(c, PORT_CODE_LOAD, spare, port_code_at(&port_code_one));
	port_code_ops(c, PORT_CODE_SUB, spare, xmm);
	port_code_ops(c, PORT_CODE_LOAD, xmm, spare);
}

/* port_span_input's part into xmm (spare: a register it may use) */
static void port_code_input(struct port_code *c, struct port_plan_stage const *st, int k, int part, unsigned xmm,
	unsigned spare)
{
	struct port_span_part sp;
	if (st->known[k])
	{
		port_code_op(c, PORT_CODE_LOAD, xmm, port_code_at(&st->span_known[k][part]));
		return;
	}
	sp = st->span[k][part];
	port_code_op(c, PORT_CODE_LOAD, xmm, port_code_slot(sp.slot, sp.part));
	if (sp.clamp)
		port_code_clamp(c, xmm, spare, &port_code_zero, &port_code_one);
	if (sp.negate)
		port_code_op(c, PORT_CODE_XOR, xmm, port_code_at(&port_code_sign));
	port_code_op(c, PORT_CODE_MUL, xmm, port_code_at(&st->span_factor[k][part]));
	port_code_op(c, PORT_CODE_ADD, xmm, port_code_at(&st->span_bias[k][part]));
}

/* port_span_input twice and port_span_product, into the working values
   from first on (four parts) */
static void port_code_product(struct port_code *c, struct port_plan_stage const *st, int k, int dot, unsigned first)
{
	int part;
	for (part = 0; part < 4; part++)
	{
		port_code_input(c, st, k, part, 0, 1);
		port_code_input(c, st, k + 1, part, 2, 3);
		port_code_ops(c, PORT_CODE_MUL, 0, 2);
		port_code_ops(c, PORT_CODE_LOAD, 4 + part, 0);
	}
	if (dot)
	{
		/* (red + green) + blue, in the three colour parts */
		port_code_ops(c, PORT_CODE_ADD, 4, 5);
		port_code_ops(c, PORT_CODE_ADD, 4, 6);
		port_code_ops(c, PORT_CODE_LOAD, 5, 4);
		port_code_ops(c, PORT_CODE_LOAD, 6, 4);
	}
	for (part = 0; part < 4; part++)
		port_code_op(c, PORT_CODE_STORE, 4 + part, port_code_work(first + part));
}

/* the outputs' scale on a working value's four parts:
   clamp((value - scale_bias) * scale_factor, -1, 1) */
static void port_code_scale(struct port_code *c, struct port_plan_stage const *st, unsigned first)
{
	int part;
	for (part = 0; part < 4; part++)
	{
		port_code_op(c, PORT_CODE_LOAD, 0, port_code_work(first + part));
		port_code_op(c, PORT_CODE_SUB, 0, port_code_at(&st->span_scale_bias[part]));
		port_code_op(c, PORT_CODE_MUL, 0, port_code_at(&st->span_scale_factor[part]));
		port_code_clamp(c, 0, 1, &port_code_minus_one, &port_code_one);
		port_code_op(c, PORT_CODE_STORE, 0, port_code_work(first + part));
	}
}

/* port_span_stage_run's steps; 0 for a stage the code leaves to
   port_span_combine */
static int port_code_stage(struct port_code *c, struct port_pixel_plan const *plan, struct port_plan_stage const *st)
{
	enum { AB = 0, CD = 4, SUM = 8 };
	int part, w;
	if (st->need_sum && (!st->need_ab || !st->need_cd || (st->muxes && !plan->nearest)))
		return 0;
	for (w = 0; w < st->writes; w++)
	{
		unsigned source = st->write[w].source;
		if (st->write[w].slot >= PORT_PLAN_SLOTS)
			return 0;
		if (((source == PORT_PLAN_AB || source == PORT_PLAN_AB_BLUE) && !st->need_ab) ||
			((source == PORT_PLAN_CD || source == PORT_PLAN_CD_BLUE) && !st->need_cd) ||
			(source == PORT_PLAN_SUM && !st->need_sum))
			return 0;
	}
	for (w = 0; w < 4; w++)
		for (part = 0; part < 4; part++)
			if (!st->known[w] && st->span[w][part].slot >= PORT_PLAN_SLOTS)
				return 0;
	if (st->need_ab)
	{
		if (st->ab_known)
			for (part = 0; part < 4; part++)
			{
				port_code_op(c, PORT_CODE_LOAD, 0, port_code_at(&st->span_ab[part]));
				port_code_op(c, PORT_CODE_STORE, 0, port_code_work(AB + part));
			}
		else
			port_code_product(c, st, 0, st->ab_dot, AB);
	}
	if (st->need_cd)
	{
		if (st->cd_known)
			for (part = 0; part < 4; part++)
			{
				port_code_op(c, PORT_CODE_LOAD, 0, port_code_at(&st->span_cd[part]));
				port_code_op(c, PORT_CODE_STORE, 0, port_code_work(CD + part));
			}
		else
			port_code_product(c, st, 2, st->cd_dot, CD);
	}
	if (st->need_sum)
	{
		for (part = 0; part < 4; part++)
		{
			port_code_op(c, PORT_CODE_LOAD, 0, port_code_work(AB + part));
			port_code_op(c, PORT_CODE_ADD, 0, port_code_work(CD + part));
			port_code_op(c, PORT_CODE_STORE, 0, port_code_work(SUM + part));
		}
		if (st->muxes)
		{
			/* each pixel's R0 alpha chooses (port_span_stage_run's
			   steps, with the plan rounding to the nearest: the clamped
			   alpha times 255, added to 2^23 and taken off again, then
			   truncated, the same whole number; a not-a-number truncates
			   to 0x80000000 both ways). xmm0 is all ones where the bit is
			   clear (AB kept) and 0 where it is set (CD) */
			port_code_op(c, PORT_CODE_LOAD, 0, port_code_slot(PORT_REG_R0, 3));
			port_code_clamp(c, 0, 1, &port_code_zero, &port_code_one);
			port_code_op(c, PORT_CODE_MUL, 0, port_code_at(&port_code_255));
			port_code_op(c, PORT_CODE_ADD, 0, port_code_at(&port_code_2_23));
			port_code_op(c, PORT_CODE_SUB, 0, port_code_at(&port_code_2_23));
			port_code_ops(c, PORT_CODE_TRUNCATE, 0, 0);
			port_code_op(c, PORT_CODE_INT_AND, 0, port_code_at(plan->mux_msb ? &port_code_bit_msb : &port_code_bit_lsb));
			port_code_op(c, PORT_CODE_INT_EQUAL, 0, port_code_at(&port_code_int_zero));
			for (part = 0; part < 4; part++)
			{
				if (!st->mux[part])
					continue;
				port_code_ops(c, PORT_CODE_LOAD, 1, 0);
				port_code_op(c, PORT_CODE_AND, 1, port_code_work(AB + part));
				port_code_ops(c, PORT_CODE_LOAD, 2, 0);
				port_code_op(c, PORT_CODE_AND_NOT, 2, port_code_work(CD + part));
				port_code_ops(c, PORT_CODE_OR, 1, 2);
				port_code_op(c, PORT_CODE_STORE, 1, port_code_work(SUM + part));
			}
		}
		port_code_scale(c, st, SUM);
	}
	if (st->need_ab && st->keep_ab)
		port_code_scale(c, st, AB);
	if (st->need_cd && st->keep_cd)
		port_code_scale(c, st, CD);
	for (w = 0; w < st->writes; w++)
	{
		struct port_plan_write const *write = &st->write[w];
		for (part = 0; part < 4; part++)
		{
			unsigned from;
			if (!write->lanes[part])
				continue;
			switch (write->source)
			{
			case PORT_PLAN_AB: from = AB + part; break;
			case PORT_PLAN_CD: from = CD + part; break;
			case PORT_PLAN_SUM: from = SUM + part; break;
			case PORT_PLAN_AB_BLUE: from = AB + 2; break;
			default: from = CD + 2; break;
			}
			port_code_op(c, PORT_CODE_LOAD, 0, port_code_work(from));
			port_code_op(c, PORT_CODE_STORE, 0, port_code_slot(write->slot, part));
		}
	}
	return 1;
}

/* port_span_final_input's part into xmm (spare: a register it may use;
   sum and ef: where V1 + R0 and E times F are) */
static void port_code_final_input(struct port_code *c, struct port_pixel_plan const *plan, int k, int part,
	struct port_code_place sum, struct port_code_place ef, unsigned xmm, unsigned spare)
{
	struct port_plan_final_input in = plan->final[k];
	if (plan->final_known[k])
	{
		port_code_op(c, PORT_CODE_LOAD, xmm, port_code_at(&plan->span_final[k][part]));
		return;
	}
	switch (in.kind)
	{
	case PORT_PLAN_FINAL_SUM: port_code_op(c, PORT_CODE_LOAD, xmm, sum); break;
	case PORT_PLAN_FINAL_EF: port_code_op(c, PORT_CODE_LOAD, xmm, ef); break;
	case PORT_PLAN_FINAL_ZERO: port_code_op(c, PORT_CODE_LOAD, xmm, port_code_at(&port_code_zero)); break;
	default: port_code_op(c, PORT_CODE_LOAD, xmm, port_code_slot(in.slot, in.alpha ? 3 : (unsigned)part)); break;
	}
	port_code_clamp(c, xmm, spare, &port_code_zero, &port_code_one);
	if (in.invert)
		port_code_invert(c, xmm, spare);
}

/* port_span_combine's final combiner, its parts into the working values
   12 to 15 */
static int port_code_final(struct port_code *c, struct port_pixel_plan const *plan)
{
	enum { SUM = 0, EF = 1, OUT = 12 };
	int part;
	if (plan->g_slot >= PORT_PLAN_SLOTS || plan->g_lane > 3)
		return 0;
	for (part = 0; part < 6; part++)
		if (!plan->final_known[part] && plan->final[part].kind == PORT_PLAN_FINAL_SLOT &&
			plan->final[part].slot >= PORT_PLAN_SLOTS)
			return 0;
	for (part = 0; part < 3; part++)
	{
		struct port_code_place zero = port_code_at(&port_code_zero), sum = zero, ef = zero;
		if (plan->needs_ef)
		{
			port_code_final_input(c, plan, 0, part, zero, zero, 0, 1);
			port_code_final_input(c, plan, 1, part, zero, zero, 2, 3);
			port_code_ops(c, PORT_CODE_MUL, 0, 2);
			ef = port_code_work(EF);
			port_code_op(c, PORT_CODE_STORE, 0, ef);
		}
		if (plan->needs_sum)
		{
			port_code_op(c, PORT_CODE_LOAD, 0, port_code_slot(PORT_REG_V1, part));
			port_code_clamp(c, 0, 1, &port_code_zero, &port_code_one);
			port_code_op(c, PORT_CODE_LOAD, 2, port_code_slot(PORT_REG_R0, part));
			port_code_clamp(c, 2, 3, &port_code_zero, &port_code_one);
			if (plan->v1_invert)
				port_code_invert(c, 0, 1);
			if (plan->r0_invert)
				port_code_invert(c, 2, 3);
			port_code_ops(c, PORT_CODE_ADD, 0, 2);
			if (plan->sum_clamp)
				port_code_clamp(c, 0, 1, &port_code_zero, &port_code_one);
			sum = port_code_work(SUM);
			port_code_op(c, PORT_CODE_STORE, 0, sum);
		}
		/* d in xmm6, then a, b and c in xmm0, xmm2 and xmm4; each sum and
		   product with its operands in the order the C build (clang -O1)
		   gives them, d + (b * a + (1 - a) * c) and d + abc, since when
		   both operands are NaNs the first one's sign and payload are
		   the result's */
		port_code_final_input(c, plan, 5, part, sum, ef, 6, 7);
		if (plan->abc_known)
		{
			port_code_op(c, PORT_CODE_LOAD, 0, port_code_at(&plan->span_abc[part]));
			port_code_ops(c, PORT_CODE_ADD, 6, 0);
		}
		else
		{
			port_code_final_input(c, plan, 2, part, sum, ef, 0, 1);
			port_code_final_input(c, plan, 3, part, sum, ef, 2, 3);
			port_code_final_input(c, plan, 4, part, sum, ef, 4, 5);
			port_code_op(c, PORT_CODE_LOAD, 1, port_code_at(&port_code_one));
			port_code_ops(c, PORT_CODE_SUB, 1, 0);
			port_code_ops(c, PORT_CODE_MUL, 1, 4);
			port_code_ops(c, PORT_CODE_MUL, 2, 0);
			port_code_ops(c, PORT_CODE_ADD, 2, 1);
			port_code_ops(c, PORT_CODE_ADD, 6, 2);
		}
		port_code_clamp(c, 6, 7, &port_code_zero, &port_code_one);
		port_code_op(c, PORT_CODE_STORE, 6, port_code_work(OUT + part));
	}
	port_code_op(c, PORT_CODE_LOAD, 0, port_code_slot(plan->g_slot, plan->g_lane));
	port_code_clamp(c, 0, 1, &port_code_zero, &port_code_one);
	if (plan->g_invert)
		port_code_invert(c, 0, 1);
	port_code_clamp(c, 0, 1, &port_code_zero, &port_code_one);
	port_code_op(c, PORT_CODE_STORE, 0, port_code_work(OUT + 3));
	return 1;
}

#endif

#if PORT_CODE_HOST
/* the plan's own region (above), or NULL when the host gives no memory */
static unsigned char *port_code_region(struct port_pixel_plan const *plan)
{
	static unsigned char *memory;
	static int failed;
	size_t region = plan >= port_plan_pool && plan < port_plan_pool + PORT_PLAN_POOL ?
		(size_t)(plan - port_plan_pool) : PORT_PLAN_POOL;
	unsigned char *mapping = __atomic_load_n(&memory, __ATOMIC_ACQUIRE);
	if (failed)
		return NULL;
	if (!mapping)
	{
		/* the block's name in the process's map tells a profile this
		   code from the host device's (port/speed) */
		void *mapped = port_host_code_memory((size_t)PORT_CODE_REGION_BYTES * PORT_CODE_REGIONS, "port pixel code");
		if (!mapped)
		{
			failed = 1;
			return NULL;
		}
		/* two threads may come here at once: the first block put in place is
		   everyone's, the other goes back */
		if (__atomic_compare_exchange_n(&memory, &mapping, (unsigned char *)mapped, 0, __ATOMIC_ACQ_REL,
				__ATOMIC_ACQUIRE))
			mapping = (unsigned char *)mapped;
		else
			port_host_code_memory_free(mapped);
	}
	return mapping + region * PORT_CODE_REGION_BYTES;
}
#endif

/* the draw's code (plan->code), or none */
static void port_plan_code_of(struct port_pixel_plan *plan)
{
	plan->code = NULL;
	plan->code_check = 0;
#if PORT_CODE_HOST
	{
		struct port_code c;
		unsigned char *start;
		DWORD i;
		int mode = port_pixel_code_mode(), ok = 1;
		if (!mode || !plan->spans)
			return;
		start = port_code_region(plan);
		if (!start)
			return;
		c.at = start;
		c.end = c.at + PORT_CODE_FOUR_BYTES;
		c.failed = 0;
		/* mov eax, [esp + 4]: the span's registers */
		port_code_byte(&c, 0x8b);
		port_code_byte(&c, 0x44);
		port_code_byte(&c, 0x24);
		port_code_byte(&c, 0x04);
		for (i = 0; ok && i < plan->count; i++)
			ok = port_code_stage(&c, plan, &plan->stages[i]);
		ok = ok && port_code_final(&c, plan);
		port_code_byte(&c, 0xc3);
		/* (the counts added as one step each, since plans are begun on
		   several threads) */
		if (!ok || c.failed)
		{
			__atomic_add_fetch(&port_code_refused_all, 1, __ATOMIC_RELAXED);
			return;
		}
		plan->code = (void (*)(port_vec (*)[4]))(void *)start;
		plan->code_check = mode == 2;
		__atomic_add_fetch(&port_code_draws_all, 1, __ATOMIC_RELAXED);
	}
#endif
}

void port_pixel_plan_span_shade(struct port_pixel_plan *plan, unsigned band, unsigned lanes,
	struct port_pixel_state const *state, float out[][4])
{
	struct port_plan_band *b = &port_plan_bands[band];
	port_vec (*s)[4] = b->s, parts[4], pixels[4];
	unsigned k, lane;
	int part;
	(void)state;
	/* the lanes past the span's pixels take its first pixel's inputs */
	for (lane = lanes; lane < PORT_SPAN; lane++)
		for (k = 0; k < PORT_SPAN_INPUTS; k++)
			b->span_in[k][lane] = b->span_in[k][0];
	/* port_pixel_plan_shade's registers: 0 (those the program reads
	   before the inputs set them: the plan's span_zero), then the inputs */
	for (k = 0; k < 16; k++)
		if (plan->span_zero & (1u << k))
			for (part = 0; part < 4; part++)
				s[k][part] = port_vsplat(0.0f);
	port_span_turn(b->span_in[0], s[PORT_REG_V0]);
	port_span_turn(b->span_in[1], s[PORT_REG_V1]);
	port_span_turn(b->span_in[2], s[PORT_REG_FOG]);
	for (k = 0; k < PORT_TEXTURE_STAGES; k++)
		port_span_turn(b->span_in[3 + k], s[PORT_REG_T0 + k]);
	/* R0 starts with stage 0's alpha */
	s[PORT_REG_R0][3] = s[PORT_REG_T0][3];
	/* the draw's machine code, when it has one; under its check both, from
	   the same registers, port_span_combine's parts kept */
	if (!plan->code)
		port_span_combine(plan, s, parts);
	else if (!plan->code_check)
	{
		plan->code(s);
		memcpy(parts, &b->span_work[12], sizeof(parts));
	}
	else
	{
		memcpy(b->span_saved, s, sizeof(b->span_saved));
		plan->code(s);
		memcpy(pixels, &b->span_work[12], sizeof(pixels));
		memcpy(s, b->span_saved, sizeof(b->span_saved));
		port_span_combine(plan, s, parts);
		b->code_compared++;
		if (memcmp(pixels, parts, sizeof(parts)) != 0)
			b->code_different++;
	}
	port_span_turn(parts, pixels);
	/* all four rows (the caller's array has four and reads LANES of
	   them): a copy of a known size, made in line */
	memcpy(out, pixels, sizeof(pixels));
	if (plan->check)
		for (lane = 0; lane < lanes; lane++)
		{
			b->compared++;
			if (memcmp(b->span_reference[lane], out[lane], 4 * sizeof(float)) != 0)
			{
				b->colour_different++;
				port_plan_report_difference("a colour (span)", state, out[lane], b->span_reference[lane]);
			}
		}
}

/* ---- the plan's alpha test and blend: port_pixel_finish's steps, the
   blend colour converted once ---- */

/* port_factor's four parts at once, a part a lane (each lane the value
   port_factor gives that part: the same steps on the same numbers; a value
   of one part, as the source's alpha, worked out once and given to every
   lane) */
static inline __attribute__((always_inline)) port_vec port_plan_factor(DWORD factor, port_vec s, port_vec d, port_vec k)
{
	port_vec one = port_vsplat(1.0f);
	switch (factor)
	{
	case 0: return port_vsplat(0.0f);
	case 1: return one;
	case 0x300: return s;
	case 0x301: return one - s;
	case 0x302: return port_vsplat(s[3]);
	case 0x303: return port_vsplat(1.0f - s[3]);
	case 0x304: return port_vsplat(d[3]);
	case 0x305: return port_vsplat(1.0f - d[3]);
	case 0x306: return d;
	case 0x307: return one - d;
	case 0x308:
	{
		float rest = 1.0f - d[3], v = s[3] < rest ? s[3] : rest;
		return (port_vec){ v, v, v, 1.0f };
	}
	case 0x8001: return k;
	case 0x8002: return one - k;
	case 0x8003: return port_vsplat(k[3]);
	case 0x8004: return port_vsplat(1.0f - k[3]);
	default: return one;
	}
}

static int port_plan_finish_run(struct port_pixel_plan const *plan, struct port_pixel_state const *state,
	float color[4], DWORD destination)
{
	if (state->alpha_test)
	{
		DWORD alpha = (DWORD)port_plan_lrint(plan, port_clamp(color[3], 0.0f, 1.0f) * 255.0f);
		if (!port_compare(state->alpha_function, alpha, state->alpha_reference))
		{
			state->counts->alpha_tested_out++;
			return 0;
		}
	}
	/* the blend's four parts at once, each part the steps port_pixel_finish
	   takes on it (the products, the operation, port_clamp's two choices) */
	if (state->blend)
	{
		float d[4];
		port_vec c, dv, v;
		port_word_color(destination, d);
		c = port_vload(color);
		dv = port_vload(d);
		switch (state->operation)
		{
		case 0x8007: v = port_vselect(c < dv, c, dv); break;
		case 0x8008: v = port_vselect(c > dv, c, dv); break;
		default:
		{
			port_vec s = c * port_plan_factor(state->source_factor, c, dv, plan->blend_color);
			port_vec t = dv * port_plan_factor(state->destination_factor, c, dv, plan->blend_color);
			v = state->operation == 0x800a ? s - t : state->operation == 0x800b ? t - s : s + t;
			break;
		}
		}
		v = port_vclamp(v, 0.0f, 1.0f);
		memcpy(color, &v, sizeof(v));
		state->counts->blended++;
	}
	return 1;
}

int port_pixel_plan_finish(struct port_pixel_plan *plan, unsigned band, struct port_pixel_state const *state,
	float color[4], DWORD destination)
{
	float before[4];
	int kept;
	if (plan->check)
		memcpy(before, color, sizeof(before));
	kept = port_plan_finish_run(plan, state, color, destination);
	if (plan->check)
	{
		struct port_plan_band *b = &port_plan_bands[band];
		int reference_kept = port_pixel_finish(&b->shadow, before, destination);
		if (reference_kept != kept || memcmp(before, color, sizeof(before)) != 0)
		{
			b->finish_different++;
			port_plan_report_difference("an alpha test or blend", state, color, before);
		}
	}
	return kept;
}

/* ---- the plan's level of detail at a pixel: port_pixel_lods_at's steps,
   each stage's numbers worked out once a draw ---- */

#pragma STDC FP_CONTRACT OFF

/* port_log2 on each lane (the same steps: the exponent's bits as a whole
   number converted exactly, the mantissa's polynomial) */
static inline __attribute__((always_inline)) port_vec port_vlog2(port_vec x)
{
	port_ivec bits = (port_ivec)x, mantissa_bits;
	port_vec exponent, x1, p;
	exponent = __builtin_convertvector(((bits >> 23) & 0xff) - 127, port_vec);
	mantissa_bits = (bits & 0x7fffff) | 0x3f800000;
	x1 = (port_vec)mantissa_bits - port_vsplat(1.0f);
	p = port_vsplat(PORT_LOG2_P6);
	p = p * x1 + port_vsplat(PORT_LOG2_P5);
	p = p * x1 + port_vsplat(PORT_LOG2_P4);
	p = p * x1 + port_vsplat(PORT_LOG2_P3);
	p = p * x1 + port_vsplat(PORT_LOG2_P2);
	p = p * x1 + port_vsplat(PORT_LOG2_P1);
	p = p * x1 + port_vsplat(PORT_LOG2_P0);
	return exponent + x1 * p;
}

/* the plan's check of a pixel's levels of detail and places for a span's
   pixels (port_pixel_plan_lods_at has its own written out): the
   interpreter's steps (port_pixel_lods_at) on its own copy of the state,
   compared bit for bit with what the plan left */
static void port_plan_lods_check(struct port_pixel_plan *plan, unsigned band, struct port_pixel_state const *state,
	struct port_lod_planes const *planes, float column, float row, float const lods[PORT_TEXTURE_STAGES])
{
	struct port_plan_band *bb = &port_plan_bands[band];
	DWORD stage;
	int differs = 0;
	(void)plan;   /* (the band's part is not the plan's) */
	port_pixel_lods_at(&bb->shadow, planes, column, row, bb->shadow.lods);
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if ((planes->stages & (1u << stage)) && memcmp(&bb->shadow.lods[stage], &lods[stage], sizeof(float)) != 0)
			differs = 1;
	if (bb->shadow.point_set != state->point_set)
		differs = 1;
	if (planes->needs)
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if ((planes->needs & (1u << stage)) &&
				memcmp(bb->shadow.point[stage], state->point[stage], sizeof(state->point[stage])) != 0)
				differs = 1;
	if (differs)
	{
		bb->lod_different++;
		port_plan_report_difference("a level of detail", state, lods, bb->shadow.lods);
	}
}

/* the triangle's planes set out for port_pixel_plan_lods_at once a
   triangle (graphics_raster.c calls it where it takes the triangle's
   planes), so no pixel gathers them into the vectors again */
void port_pixel_plan_lods_triangle(struct port_pixel_plan *plan, unsigned band, struct port_lod_planes const *planes)
{
	struct port_plan_band *b = &port_plan_bands[band];
	DWORD stage;
	int k, c;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		int on = (planes->stages >> stage) & 1;
		for (k = 0; k < 2; k++)
		{
			b->lod_p0[k][stage] = on ? planes->p[stage][k][0] : 0.0f;
			b->lod_p1[k][stage] = on ? planes->p[stage][k][1] : 0.0f;
			b->lod_p2[k][stage] = on ? planes->p[stage][k][2] : 0.0f;
		}
		b->lod_n0[stage] = plan->textures[stage].numbers[0];
		b->lod_n1[stage] = plan->textures[stage].numbers[1];
		if (planes->needs & (1u << stage))
			for (k = 0; k < 3; k++)
				for (c = 0; c < 4; c++)
					b->need_p[stage][k][c] = planes->p[stage][c][k];
	}
}

void port_pixel_plan_lods_at(struct port_pixel_plan *plan, unsigned band, struct port_pixel_state *state,
	struct port_lod_planes const *planes, float column, float row, float lods[PORT_TEXTURE_STAGES])
{
	float across = column - planes->q[3], down = row - planes->q[4];
	float w = 1.0f / ((planes->q[0] + planes->q[1] * across) + planes->q[2] * down);
	struct port_plan_band *b = &port_plan_bands[band];
	DWORD stage, cubes = plan->cube_lods & planes->needs;
	state->point_set = 0;
	/* port_lodc_value's steps on a stage's four coordinates at once, a
	   coordinate a lane (each lane the same steps on the same numbers in
	   the same order: the value, then its changes in x and in y) */
	if (planes->needs)
	{
		port_vec va = port_vsplat(across), vd = port_vsplat(down), vw = port_vsplat(w);
		port_vec vqx = port_vsplat(planes->q[1]), vqy = port_vsplat(planes->q[2]);
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		{
			port_vec p, v0, v1, v2;
			if (!(planes->needs & (1u << stage)))
				continue;
			p = (b->need_p[stage][0] + b->need_p[stage][1] * va) + b->need_p[stage][2] * vd;
			v0 = p * vw;
			v1 = (b->need_p[stage][1] - v0 * vqx) * vw;
			v2 = (b->need_p[stage][2] - v0 * vqy) * vw;
			memcpy(state->point[stage][0], &v0, sizeof(v0));
			memcpy(state->point[stage][1], &v1, sizeof(v1));
			memcpy(state->point[stage][2], &v2, sizeof(v2));
		}
		state->point_set = 1;
		/* each cube map stage's rho from those coordinates (port_plan_cube_rho:
	   port_lookup_lod_with's for mode 3), worked out here so that its
	   logarithm takes the stage's own lane below, which no flat stage
	   uses */
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if (cubes & (1u << stage))
				b->cube_rho[stage] = port_plan_cube_rho((float const (*)[4])state->point[stage],
					plan->textures[stage].numbers[0], plan->textures[stage].numbers[1]);
	}
	/* the stages side by side, a stage a lane: each lane takes the steps
	   port_pixel_lods_at takes for the stage alone, on the same values in
	   the same order; a stage the triangle has no planes for reads planes
	   of 0 and is not kept */
	if (planes->stages)
	{
		port_vec change[2][2], ux, vx, uy, vy, a, b2, rho, half;
		port_vec vw = port_vsplat(w), vq1 = port_vsplat(planes->q[1]), vq2 = port_vsplat(planes->q[2]);
		port_vec va = port_vsplat(across), vd = port_vsplat(down);
		int k;
		/* the planes as the triangle's setting out left them
		   (port_pixel_plan_lods_triangle) */
		for (k = 0; k < 2; k++)
		{
			port_vec p = (b->lod_p0[k] + b->lod_p1[k] * va) + b->lod_p2[k] * vd;
			port_vec t = p * vw;
			change[k][0] = (b->lod_p1[k] - t * vq1) * vw;
			change[k][1] = (b->lod_p2[k] - t * vq2) * vw;
		}
		ux = change[0][0] * b->lod_n0;
		vx = change[1][0] * b->lod_n1;
		uy = change[0][1] * b->lod_n0;
		vy = change[1][1] * b->lod_n1;
		a = ux * ux + vx * vx;
		b2 = uy * uy + vy * vy;
		rho = port_vselect(a > b2, a, b2);
		/* a cube map stage's rho in its own lane (a stage that looks up has no
		   flat planes: planes->stages leaves it out), so one logarithm
		   serves both; each lane's steps are port_log2's */
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if (cubes & (1u << stage))
				rho[stage] = b->cube_rho[stage];
		half = port_vsplat(0.5f) * port_vlog2(rho);
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if (planes->stages & (1u << stage))
				lods[stage] = port_stage_lod(rho[stage], half[stage], plan->textures[stage].numbers);
			else if (cubes & (1u << stage))
				b->cube_half[stage] = half[stage];
	}
	else
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if (cubes & (1u << stage))
				b->cube_half[stage] = 0.5f * port_log2(b->cube_rho[stage]);
	if (plan->check)
	{
		struct port_plan_band *bb = &port_plan_bands[band];
		int differs = 0;
		/* the interpreter's steps on its own copy of the state */
		port_pixel_lods_at(&bb->shadow, planes, column, row, bb->shadow.lods);
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if ((planes->stages & (1u << stage)) && memcmp(&bb->shadow.lods[stage], &lods[stage], sizeof(float)) != 0)
				differs = 1;
		if (bb->shadow.point_set != state->point_set)
			differs = 1;
		if (planes->needs)
			for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
				if ((planes->needs & (1u << stage)) &&
					memcmp(bb->shadow.point[stage], state->point[stage], sizeof(state->point[stage])) != 0)
					differs = 1;
		if (differs)
		{
			bb->lod_different++;
			port_plan_report_difference("a level of detail", state, lods, bb->shadow.lods);
		}
	}
}

#pragma STDC FP_CONTRACT DEFAULT

/* ---- a span's levels of detail at once, a pixel a lane ----

   port_pixel_plan_lods_at works out one pixel's levels with its stages
   side by side (a stage a lane), and the pixel's textures are read right
   after. Here graphics_raster.c gives each pixel of a span to
   port_pixel_plan_span_wait, which keeps its inputs and reads nothing;
   when the span's last pixel has come, or its row ends,
   port_pixel_plan_span_lods works out the levels of all its pixels at
   once, a pixel a lane:
     - each flat stage: its planes over w, rho, the logarithm and the
       stage's rule (port_stage_lod's steps on each lane);
     - each cube map stage that reads at its own coordinates (mode 3): its
       rho (graphics_lod.h's cube_rho, compiled once more with each step
       on four pixels) and the logarithm;
     - the coordinates the dot-product and cube map reads need, pixel by
       pixel as port_pixel_plan_lods_at works them out.
   Each lane takes the steps its pixel took alone, on the same numbers in
   the same order, so each level is the same number. Then each pixel's
   textures are read in the pixel's turn (port_pixel_plan_span_pixel),
   with its own levels and places, and the span goes on to its
   combiners. A span of fewer pixels fills its other lanes with its first
   pixel's, worked out and never kept. A draw with only one stage pays a
   quarter of the steps a pixel; one with four, the
   same, without the per-pixel rule's branches. */

#pragma STDC FP_CONTRACT OFF

/* graphics_lod.h's steps with each value a vector of four pixels and
   each condition a vector of lane masks (all bits set where it holds);
   port_lodv_cube_rho is the one taken here */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#undef LOD_T
#undef LOD_B
#undef LOD_PARAM
#undef LOD_ARG
#undef LOD_FN
#undef LOD_CONST
#undef LOD_ADD
#undef LOD_SUB
#undef LOD_MUL
#undef LOD_OVER
#undef LOD_NEG
#undef LOD_ABS
#undef LOD_GT
#undef LOD_GE
#undef LOD_AND
#undef LOD_SEL
#define LOD_T port_vec
#define LOD_B port_ivec
#define LOD_PARAM
#define LOD_ARG
#define LOD_FN(name) port_lodv_##name
#define LOD_CONST(x) port_vsplat(x)
#define LOD_ADD(a, b) ((a) + (b))
#define LOD_SUB(a, b) ((a) - (b))
#define LOD_MUL(a, b) ((a) * (b))
#define LOD_OVER(a) (port_vsplat(1.0f) / (a))
#define LOD_NEG(a) (-(a))
#define LOD_ABS(a) ((port_vec)((port_ivec)(a) & 0x7fffffff))
#define LOD_GT(a, b) ((a) > (b))
#define LOD_GE(a, b) ((a) >= (b))
#define LOD_AND(a, b) ((a) & (b))
#define LOD_SEL(condition, a, b) port_vselect((condition), (a), (b))
#include "graphics_lod.h"
#pragma GCC diagnostic pop

/* port_stage_lod's steps on four pixels of one stage: the stage's numbers
   choose the same branch for every lane, and each pixel's own values
   choose among the outcomes lane by lane */
static inline __attribute__((always_inline)) port_vec port_stage_vlod(port_vec rho, port_vec half,
	float const numbers[8])
{
	port_vec zero = port_vsplat(0.0f), quarter = port_vsplat(0.25f), exact = half + port_vsplat(numbers[2]);
	port_vec last, largest, x, whole, nearest;
	port_ivec minified, small;
	if (numbers[6] > 0.5f)
		minified = (port_ivec){ -1, -1, -1, -1 };
	else if (numbers[2] != 0.0f)
		minified = exact > zero;
	else
		minified = rho > port_vsplat(1.0f);
	if (!(numbers[5] > 0.5f))
		return port_vselect(minified, quarter, zero);
	last = port_vsplat(numbers[3]);
	largest = port_vsplat(numbers[4]);
	exact = port_vselect(exact < last, exact, last);
	exact = port_vselect(exact < largest, largest, exact);
	if (numbers[7] > 0.5f)
		return port_vselect(minified, exact, zero);
	/* port_floorf's value wherever it can be 1 or more: within 2^23 of 0
	   the truncation (the same whole number for 1 or more, and below 1
	   for anything below 1), the number itself elsewhere (whole already,
	   or not a number, which is not 1 or more either way); the lanes
	   outside are converted as 0, never as themselves */
	x = exact + port_vsplat(0.5f);
	small = (x < port_vsplat(8388608.0f)) & (x > port_vsplat(-8388608.0f));
	whole = __builtin_convertvector(__builtin_convertvector(port_vselect(small, x, zero), port_ivec), port_vec);
	nearest = port_vselect(small, whole, x);
	return port_vselect(minified, port_vselect(nearest >= port_vsplat(1.0f), nearest, quarter), zero);
}

int port_pixel_plan_span_waits(struct port_pixel_plan const *plan)
{
	return plan->span_lods;
}

void port_pixel_plan_span_wait(struct port_pixel_plan *plan, unsigned band, unsigned lane, float const diffuse[4],
	float const specular[4], float const texture[4][4], float fog)
{
	struct port_plan_wait *w = &port_plan_waits[band];
	(void)plan;
	memcpy(w->diffuse[lane], diffuse, sizeof(w->diffuse[lane]));
	memcpy(w->specular[lane], specular, sizeof(w->specular[lane]));
	memcpy(w->texture[lane], texture, sizeof(w->texture[lane]));
	w->fog[lane] = fog;
}

/* the span's levels: lods[stage] for each flat stage, cube_rho[stage]
   and cube_half[stage] for each cube map stage, a pixel a lane; and
   each pixel's coordinates for the reads that need them, into the band's
   waiting span. 1 when every rho and every coordinate of the span's
   pixels is a number; 0 when one is not.

   Why that test makes the span exact: a sum or a product of two numbers
   is the same number whichever operand comes first, and each lane takes
   its pixel's steps on its pixel's numbers. Only where both operands are
   not numbers does the order count (the first one's is kept), and the
   port's C build orders each function's operands its own way. A value
   that is not a number in any step reaches the rho or the coordinate it
   goes into (a select between the two directions' sizes keeps the larger
   by a test, and the test is the same in both), so when none of them is
   not a number, none of the steps had one either way, and every kept
   value is the same bits as port_pixel_plan_lods_at's. When one is not,
   port_pixel_plan_span_lods does the span pixel by pixel with
   port_pixel_plan_lods_at itself. */
static int port_plan_span_levels(struct port_pixel_plan *plan, unsigned band, unsigned lanes,
	struct port_lod_planes const *planes, long const columns[], long row, float lods[][PORT_SPAN],
	float cube_rho[][PORT_SPAN], float cube_half[][PORT_SPAN])
{
	struct port_plan_band *b = &port_plan_bands[band];
	struct port_plan_wait *w = &port_plan_waits[band];
	DWORD stage, cubes = plan->cube_lods & planes->needs;
	float down = (float)row - planes->q[4];
	port_ivec column_bits, odd = { 0, 0, 0, 0 }, live;
	port_vec across, vd = port_vsplat(down), vw, vq1 = port_vsplat(planes->q[1]), vq2 = port_vsplat(planes->q[2]);
	unsigned lane;
	/* each lane's column (the first pixel's in a lane past the span's
	   end), as the raster stage hands a column over: a float of it */
	for (lane = 0; lane < PORT_SPAN; lane++)
		column_bits[lane] = (int)columns[lane < lanes ? lane : 0];
	across = __builtin_convertvector(column_bits, port_vec) - port_vsplat(planes->q[3]);
	live = (port_ivec){ 0, lanes > 1 ? -1 : 0, lanes > 2 ? -1 : 0, lanes > 3 ? -1 : 0 };
	live[0] = -1;
	vw = port_vsplat(1.0f) / ((port_vsplat(planes->q[0]) + vq1 * across) + vq2 * vd);
	/* the coordinates the dot-product and cube map reads need, pixel by
	   pixel: port_pixel_plan_lods_at's steps, a coordinate a lane */
	if (planes->needs)
		for (lane = 0; lane < lanes; lane++)
		{
			port_vec va = port_vsplat(across[lane]), w1 = port_vsplat(vw[lane]);
			for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			{
				port_vec p, v0;
				if (!(planes->needs & (1u << stage)))
					continue;
				port_vec v1, v2;
				p = (b->need_p[stage][0] + b->need_p[stage][1] * va) + b->need_p[stage][2] * vd;
				v0 = p * w1;
				v1 = (b->need_p[stage][1] - v0 * vq1) * w1;
				v2 = (b->need_p[stage][2] - v0 * vq2) * w1;
				w->point[lane][stage][0] = v0;
				w->point[lane][stage][1] = v1;
				w->point[lane][stage][2] = v2;
				odd |= (v0 != v0) | (v1 != v1) | (v2 != v2);
			}
		}
	/* each cube map stage's rho and its logarithm at the four pixels:
	   the coordinates turned to a coordinate a vector (the lanes past the
	   span's end as its first pixel's) */
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		port_vec in[4], d[3][4], rho, half;
		int k;
		if (!(cubes & (1u << stage)))
			continue;
		for (k = 0; k < 3; k++)
		{
			for (lane = 0; lane < PORT_SPAN; lane++)
				in[lane] = w->point[lane < lanes ? lane : 0][stage][k];
			port_span_turn(in, d[k]);
		}
		{
			port_vec dd[3][3];
			int c;
			for (k = 0; k < 3; k++)
				for (c = 0; c < 3; c++)
					dd[k][c] = d[k][c];
			rho = port_lodv_cube_rho((port_vec const (*)[3])dd, port_vsplat(plan->textures[stage].numbers[0]),
				port_vsplat(plan->textures[stage].numbers[1]));
		}
		odd |= (rho != rho) & live;
		half = port_vsplat(0.5f) * port_vlog2(rho);
		memcpy(cube_rho[stage], &rho, sizeof(rho));
		memcpy(cube_half[stage], &half, sizeof(half));
	}
	/* each flat stage's level at the four pixels: port_pixel_plan_lods_at's
	   steps for its lane, in each of the four */
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		port_vec change[2][2], ux, vx, uy, vy, a, b2, rho, half, lod;
		int k;
		if (!(planes->stages & (1u << stage)))
			continue;
		for (k = 0; k < 2; k++)
		{
			port_vec p0 = port_vsplat(planes->p[stage][k][0]), p1 = port_vsplat(planes->p[stage][k][1]);
			port_vec p2 = port_vsplat(planes->p[stage][k][2]);
			port_vec p = (p0 + p1 * across) + p2 * vd;
			port_vec t = p * vw;
			change[k][0] = (p1 - t * vq1) * vw;
			change[k][1] = (p2 - t * vq2) * vw;
		}
		ux = change[0][0] * port_vsplat(plan->textures[stage].numbers[0]);
		vx = change[1][0] * port_vsplat(plan->textures[stage].numbers[1]);
		uy = change[0][1] * port_vsplat(plan->textures[stage].numbers[0]);
		vy = change[1][1] * port_vsplat(plan->textures[stage].numbers[1]);
		a = ux * ux + vx * vx;
		b2 = uy * uy + vy * vy;
		rho = port_vselect(a > b2, a, b2);
		odd |= (rho != rho) & live;
		/* the logarithm only where the stage's rule reads it: a stage
		   that reads its levels, or one that has a bias and is not
		   minified always (otherwise port_stage_lod's value comes from
		   rho alone, and the half it is given goes unread) */
		{
			float const *n = plan->textures[stage].numbers;
			if (n[5] > 0.5f || (!(n[6] > 0.5f) && n[2] != 0.0f))
				half = port_vsplat(0.5f) * port_vlog2(rho);
			else
				half = port_vsplat(0.0f);
		}
		lod = port_stage_vlod(rho, half, plan->textures[stage].numbers);
		memcpy(lods[stage], &lod, sizeof(lod));
	}
	return !(odd[0] | odd[1] | odd[2] | odd[3]);
}

void port_pixel_plan_span_lods(struct port_pixel_plan *plan, unsigned band, unsigned lanes,
	struct port_pixel_state *state, struct port_lod_planes const *planes, long const columns[], long row)
{
	struct port_plan_band *b = &port_plan_bands[band];
	DWORD stage, cubes = plan->cube_lods & planes->needs;
	float lods[PORT_TEXTURE_STAGES][PORT_SPAN], cube_rho[PORT_TEXTURE_STAGES][PORT_SPAN];
	float cube_half[PORT_TEXTURE_STAGES][PORT_SPAN];
	struct port_plan_wait *w = &port_plan_waits[band];
	unsigned lane;
	w->spans++;
	if (!port_plan_span_levels(plan, band, lanes, planes, columns, row, lods, cube_rho, cube_half))
	{
		/* a value that is not a number: pixel by pixel */
		w->redone++;
		for (lane = 0; lane < lanes; lane++)
		{
			port_pixel_plan_lods_at(plan, band, state, planes, (float)columns[lane], (float)row, state->lods);
			port_pixel_plan_span_pixel(plan, band, lane, state, w->diffuse[lane], w->specular[lane],
				(float const (*)[4])w->texture[lane], w->fog[lane]);
		}
		return;
	}
	/* each pixel in its turn: its levels and places where
	   port_pixel_plan_lods_at leaves them, then its textures */
	for (lane = 0; lane < lanes; lane++)
	{
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		{
			if (planes->stages & (1u << stage))
				state->lods[stage] = lods[stage][lane];
			if (cubes & (1u << stage))
			{
				b->cube_rho[stage] = cube_rho[stage][lane];
				b->cube_half[stage] = cube_half[stage][lane];
			}
		}
		state->point_set = 0;
		if (planes->needs)
		{
			for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
				if (planes->needs & (1u << stage))
					memcpy(state->point[stage], w->point[lane][stage], sizeof(state->point[stage]));
			state->point_set = 1;
		}
		if (plan->check)
			port_plan_lods_check(plan, band, state, planes, (float)columns[lane], (float)row, state->lods);
		port_pixel_plan_span_pixel(plan, band, lane, state, w->diffuse[lane], w->specular[lane],
			(float const (*)[4])w->texture[lane], w->fog[lane]);
	}
}

#pragma STDC FP_CONTRACT DEFAULT

/* ---- a span's pixels side by side from end to end ----

   The steps above work a span's levels of detail and its combiners four
   pixels at once, but between them each pixel goes alone: its inputs are
   copied into a waiting span, each stage's read is a call with one
   pixel's place, and the four texels it weighs are turned to floats a
   texel at a time. Here graphics_raster.c hands over the span's inputs a
   part a vector (a pixel a lane: port_wide4_span, port_wide8_span), and
   every step until the colour keeps that shape, four pixels at once or,
   on a processor with AVX2 and FMA, eight (port_pixel_wide_lanes; the
   part of this file after its last #else, compiled once for each):

   - each stage's level, place and weights for the span's pixels at once,
     the clamp, the border and the wrap on a power of two among them (the
     other address modes: port_wide_edges);
   - each texel as one 32-bit word (alpha, red, green, blue from the top
     byte), whatever the format: every format read here has parts of whole
     255ths (four-bit parts are n * 17 255ths, the same fraction as n
     15ths; a compressed block's colours and alphas are made as bytes by
     the public rules), so a compressed block is sixteen words, kept in a
     small tile of blocks a stage (struct port_wide_tile);
   - the parts of the pixels' texels side by side: a part's byte to its
     value (port_wide_part), then the same two weighings along the row and
     one between the rows as port_plan_bilinear_of's (two slices of them
     for a volume), for the parts the combiners read;
   - the combiners for eight pixels from their values, not register by
     register (port_mix_of, in the part headed "the combiners as machine
     code for eight pixels").

   Each lane takes its pixel's own steps on its own numbers in the same
   order, so each part is the same bits. Three steps are written another
   way:

   - a byte's value, the division by 255: n times (1/256 + 1/65536), which
     a float holds whole, plus n times the rest of 1/255, whose own
     rounding is far below the sum's; port_wide_exact checks all 256
     against port_over_255 at the start, in the rounding the draws need
     (plan->nearest), and without it nothing here is used. Eight at a time
     the first product and the sum are one fused step: the product has at
     most 16 bits, so it had no rounding of its own to lose. No other step
     is fused;
   - a weight of 0 is weighed like any other (the lines above leave the
     other texels unread): t + (other - t) * 0 is t, for finite texels
     never -0;
   - a level of detail is not worked out where every level gives the same
     texels (any_level).

   A stage the words do not cover (the dot-product modes, depth textures,
   5-5-5 and 5-6-5 texels) or a level of detail that is not a number sends
   the span through the steps above, pixel by pixel, from the same inputs;
   the checks of those steps turn this part off.
   HALO2_PORT_PIXEL_WIDE: unset or 1 this; 0, never; 4, four pixels at
   once on any processor; check: graphics_raster.c draws every band both
   ways, the steps above and these, and compares the bytes and the
   counts; check4, the same with four. */

#pragma STDC FP_CONTRACT OFF

typedef unsigned port_uvec __attribute__((vector_size(16)));

static int port_wide_exact;
#define PORT_WIDE_MOST (1.0f / 256.0f + 1.0f / 65536.0f)
static float const port_wide_rest = (float)(1.0 / 255.0 - (1.0 / 256.0 + 1.0 / 65536.0));

int port_pixel_wide_mode(void)
{
	static int mode = -1;
	int got = __atomic_load_n(&mode, __ATOMIC_RELAXED);
	if (got < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_WIDE");
		got = asked && strcmp(asked, "0") == 0 ? 0 : asked && strncmp(asked, "check", 5) == 0 ? 2 : 1;
		__atomic_store_n(&mode, got, __ATOMIC_RELAXED);
	}
	return got;
}

/* the pixels side by side: 8 where the processor has AVX2 and FMA (and the
   system keeps its registers); 8 by halves, with registers of four, where
   it has SSE4.1 alone; else 4. HALO2_PORT_PIXEL_WIDE=4 holds it at 4 and
   halves at the halves; check4 and checkhalves are the checks of those */
static int port_wide_lanes_kept, port_wide_halves_kept;
int port_pixel_wide_lanes(void)
{
	int got = __atomic_load_n(&port_wide_lanes_kept, __ATOMIC_ACQUIRE);
	if (!got)
	{
		got = 4;
#if PORT_WIDE_EIGHT
		{
			char const *asked = getenv("HALO2_PORT_PIXEL_WIDE"), *form = asked && !strncmp(asked, "check", 5) ? asked + 5 : asked;
			unsigned a, b, c, d, low, high;
			int halves = form && !strcmp(form, "halves");
			if (!(form && !strcmp(form, "4")) && __get_cpuid(1, &a, &b, &c, &d))
			{
				int const steps = (c & (1u << 19)) != 0;   /* SSE4.1 */
				if (!halves && (c & (1u << 27)) && (c & (1u << 28)) && (c & (1u << 23)) && (c & (1u << 12)))
				{
					__asm__ volatile("xgetbv" : "=a"(low), "=d"(high) : "c"(0));
					if ((low & 6) == 6 && __get_cpuid_count(7, 0, &a, &b, &c, &d) && (b & (1u << 5)))
						got = 8;
				}
				if (got != 8 && steps)
				{
					__atomic_store_n(&port_wide_halves_kept, 1, __ATOMIC_RELAXED);
					got = 8;
				}
			}
		}
#endif
		__atomic_store_n(&port_wide_lanes_kept, got, __ATOMIC_RELEASE);
	}
	return got;
}

/* whether the eight are done by halves */
int port_pixel_wide_halves(void)
{
	return port_pixel_wide_lanes() == 8 && __atomic_load_n(&port_wide_halves_kept, __ATOMIC_RELAXED);
}

/* 2^-24, and each part's byte of a word three times over, in the low 24
   bits (port_wide8_weigh_large) */
#define PORT_WIDE_SMALL (1.0f / 16777216.0f)
#define PORT_WIDE_THRICE(b) { (b) * 0x010101 | (int)0x80000000, ((b) + 4) * 0x010101 | (int)0x80000000, \
	((b) + 8) * 0x010101 | (int)0x80000000, ((b) + 12) * 0x010101 | (int)0x80000000 }
static port_ivec const port_wide_thrice_of[4] = { PORT_WIDE_THRICE(2), PORT_WIDE_THRICE(1), PORT_WIDE_THRICE(0),
	PORT_WIDE_THRICE(3) };
#define port_wide_thrice ((__m128i const *)(void const *)port_wide_thrice_of)

/* four bytes (a lane each, 0 to 255) as their parts' values */
static inline __attribute__((always_inline)) port_vec port_wide_part(port_ivec bytes)
{
	port_vec n = (port_vec)_mm_cvtepi32_ps((__m128i)bytes);
	return n * port_vsplat(PORT_WIDE_MOST) + n * port_vsplat(port_wide_rest);
}

/* a swizzled coordinate's low bits (12 at most) spread to the even ones */
static uint32_t port_wide_spread[4096];

__attribute__((constructor)) static void port_wide_begin(void)
{
	int i, ok = !(_mm_getcsr() & 0x6000);
	for (i = 0; i < 4096; i++)
		port_wide_spread[i] = (uint32_t)port_spread_bits((DWORD)i);
	for (i = 0; i < 256; i += 4)
	{
		port_vec v = port_wide_part((port_ivec){ i, i + 1, i + 2, i + 3 });
		int k;
		for (k = 0; k < 4; k++)
		{
			float a = v[k], b = (float)(i + k) / 255.0f;
			if (memcmp(&a, &b, sizeof(a)) != 0)
				ok = 0;
			/* the same, 2^24 times over, from the byte three times over (the
			   sum has at most 48 bits: a double's) */
			a = (float)((double)((i + k) * 0x010101) * (1.0 + 1.0 / 16777216.0));
			b *= 16777216.0f;
			if (memcmp(&a, &b, sizeof(a)) != 0)
				ok = 0;
		}
	}
	port_wide_exact = ok;
}

/* a band's compressed blocks as words, for a stage's even levels or its
   odd ones: 32 blocks across and four down, each in its place by the low
   bits of its column and row, the texels in rows as the level has them, so
   two side by side are side by side here too: the first column again after
   the last. With each block its own bytes (eight for DXT1, the rest 0;
   sixteen for the others) and its kind (0: a place never filled): what a
   place holds depends on those alone, and a read compares them all, so it
   needs no clearing between draws, and a block the game writes over is
   worked out again. The eight-pixel reads compare a block's bytes once a
   draw and band. The tile's window says which: the level it is on (none at
   a band's start), the 32 columns and four rows of the level's blocks from
   LEFT and TOP, and a bit (a word a row of places) for each place that
   holds its block of the window, compared or worked out since. A place
   given another block loses its bit. */
#define PORT_WIDE_TILE_COLUMNS 32
#define PORT_WIDE_TILE_ROWS 4
#define PORT_WIDE_TILE_ROW (4 * PORT_WIDE_TILE_COLUMNS + 4)
#define PORT_WIDE_TILE_PLACES (PORT_WIDE_TILE_COLUMNS * PORT_WIDE_TILE_ROWS)
struct port_plan_level;
struct __attribute__((aligned(64))) port_wide_tile
{
	uint32_t valid[PORT_WIDE_TILE_ROWS];
	struct port_plan_level const *level;
	int left, top;
	/* (a load that starts two texels before a row's first stays inside) */
	uint32_t before[9];
	uint32_t texels[4 * PORT_WIDE_TILE_ROWS][PORT_WIDE_TILE_ROW];
	uint32_t bytes[PORT_WIDE_TILE_PLACES][4];
	unsigned char kinds[PORT_WIDE_TILE_PLACES];
};

/* a block's four colours and eight alphas as words */
struct __attribute__((aligned(32))) port_wide_parts
{
	uint32_t alphas[8], colors[4];
};

static struct port_wide_tile port_wide_tiles[PORT_PLAN_BANDS][PORT_TEXTURE_STAGES][2];

/* a block's sixteen texels put in their place of the tile */
static inline __attribute__((always_inline)) void port_wide_tile_put(struct port_wide_tile *p, unsigned place,
	uint32_t const texels[16])
{
	unsigned column = place % PORT_WIDE_TILE_COLUMNS, k;
	uint32_t *to = &p->texels[place / PORT_WIDE_TILE_COLUMNS * 4][column * 4];
	p->valid[place / PORT_WIDE_TILE_COLUMNS] &= ~(1u << column);
	for (k = 0; k < 4; k++, to += PORT_WIDE_TILE_ROW)
	{
		__m128i row = _mm_load_si128((__m128i const *)(void const *)(texels + 4 * k));
		_mm_store_si128((__m128i *)(void *)to, row);
		if (!column)
			_mm_store_si128((__m128i *)(void *)(to + 4 * PORT_WIDE_TILE_COLUMNS), row);
	}
}

/* port_plan_palette_of's colours: each end's 5, 6 and 5 bits moved to the
   top of a 16-bit lane (blue, green, red, nothing), then widened to 8 bits
   by one product's high half (t * 0x108 for five bits, t * 0x104 for six:
   the bits and their top ones again below); the two between them a third
   of the way (the high half of the sum times 21846 is the sum over 3 for
   every sum up to 765), or half way */
static inline __attribute__((always_inline)) void port_wide_colors_of(struct port_wide_parts *p, uint32_t ends, int form)
{
	__m128i two = _mm_cvtsi32_si128((int)ends), end, turned, between, words;
	two = _mm_unpacklo_epi16(two, two);
	two = _mm_shuffle_epi32(two, 0x50);
	end = _mm_mullo_epi16(_mm_and_si128(two, _mm_setr_epi16(0x1f, 0x7e0, (short)0xf800, 0, 0x1f, 0x7e0, (short)0xf800, 0)),
		_mm_setr_epi16(2048, 32, 1, 0, 2048, 32, 1, 0));
	end = _mm_mulhi_epu16(end, _mm_setr_epi16(0x108, 0x104, 0x108, 0, 0x108, 0x104, 0x108, 0));
	turned = _mm_shuffle_epi32(end, 0x4e);
	if (form == 2 || (ends & 0xffff) > (ends >> 16))
	{
		between = _mm_mulhi_epu16(_mm_add_epi16(_mm_add_epi16(end, end), turned), _mm_set1_epi16(21846));
		words = _mm_packus_epi16(end, between);
		if (form == 1)
			words = _mm_or_si128(words, _mm_set1_epi32((int)0xff000000u));
	}
	else
	{
		between = _mm_move_epi64(_mm_srli_epi16(_mm_add_epi16(end, turned), 1));
		words = _mm_or_si128(_mm_packus_epi16(end, between), _mm_setr_epi32((int)0xff000000u, (int)0xff000000u,
			(int)0xff000000u, 0));
	}
	_mm_store_si128((__m128i *)p->colors, words);
}

/* port_plan_alphas_of's values, each in its word's top byte: the two ends
   weighed in sevenths or fifths (the high half of a sum times 9363 is the
   sum over 7 for every sum up to 1785, times 13108 over 5 up to 1275) */
static inline __attribute__((always_inline)) void port_wide_alphas_of(struct port_wide_parts *p, uint32_t ends)
{
	unsigned a0 = ends & 255, a1 = ends >> 8;
	__m128i first = _mm_set1_epi16((short)a0), second = _mm_set1_epi16((short)a1), v;
	if (a0 > a1)
		v = _mm_mulhi_epu16(_mm_add_epi16(_mm_mullo_epi16(first, _mm_setr_epi16(7, 0, 6, 5, 4, 3, 2, 1)),
			_mm_mullo_epi16(second, _mm_setr_epi16(0, 7, 1, 2, 3, 4, 5, 6))), _mm_set1_epi16(9363));
	else
		v = _mm_or_si128(_mm_mulhi_epu16(_mm_add_epi16(_mm_mullo_epi16(first, _mm_setr_epi16(5, 0, 4, 3, 2, 1, 0, 0)),
			_mm_mullo_epi16(second, _mm_setr_epi16(0, 5, 1, 2, 3, 4, 0, 0))), _mm_set1_epi16(13108)),
			_mm_setr_epi16(0, 0, 0, 0, 0, 0, 0, 255));
	v = _mm_slli_epi16(v, 8);
	_mm_store_si128((__m128i *)p->alphas, _mm_unpacklo_epi16(_mm_setzero_si128(), v));
	_mm_store_si128((__m128i *)(p->alphas + 4), _mm_unpackhi_epi16(_mm_setzero_si128(), v));
}

/* the sixteen texels of the block at BLOCK: each texel's two bits choose its
   colour (the low bits the first), and for the two kinds whose alpha is a
   value of its own (whose colours carry alpha 0) four bits are its 17th
   part, or three bits choose among the eight */
static inline __attribute__((always_inline)) void port_wide_block_texels(uint32_t texels[16], BYTE const *block,
	int kind, int red_first)
{
	struct port_wide_parts parts;
	uint32_t ends, bits, bytes[4];
	unsigned k;
	memcpy(bytes, block, kind == PORT_TEXEL_DXT1 ? 8 : 16);
	ends = bytes[kind == PORT_TEXEL_DXT1 ? 0 : 2];
	bits = bytes[kind == PORT_TEXEL_DXT1 ? 1 : 3];
	port_wide_colors_of(&parts, ends, kind == PORT_TEXEL_DXT1 ? 1 : 2);
	/* The image wants red first. Turn the four colours once before the
	   sixteen choices, then take one byte of choices per row. Alpha
	   stays in the high byte. */
	if (red_first)
	{
		_mm_store_si128((__m128i *)parts.colors, port_bytes_red_first(_mm_load_si128((__m128i const *)parts.colors)));
		for (k = 0; k < 16; k += 4, bits >>= 8)
		{
			texels[k] = parts.colors[bits & 3];
			texels[k + 1] = parts.colors[bits >> 2 & 3];
			texels[k + 2] = parts.colors[bits >> 4 & 3];
			texels[k + 3] = parts.colors[bits >> 6 & 3];
		}
	}
	else
		for (k = 0; k < 16; k++, bits >>= 2)
			texels[k] = parts.colors[bits & 3];
	if (kind == PORT_TEXEL_DXT3)
		for (k = 0; k < 16; k++)
			texels[k] |= ((bytes[k >> 3] >> (4 * (k & 7))) & 15) * (17u << 24);
	else if (kind == PORT_TEXEL_DXT5)
	{
		port_wide_alphas_of(&parts, bytes[0] & 0xffff);
		bits = (bytes[0] >> 16) | (bytes[1] << 16);
		for (k = 0; k < 8; k++, bits >>= 3)
			texels[k] |= parts.alphas[bits & 7];
		bits = bytes[1] >> 8;
		for (k = 8; k < 16; k++, bits >>= 3)
			texels[k] |= parts.alphas[bits & 7];
	}
}

/* a place filled from the block at BLOCK */
static __attribute__((noinline)) void port_wide_block_fill(struct port_wide_tile *p, unsigned place, BYTE const *block,
	int kind)
{
	uint32_t __attribute__((aligned(16))) texels[16];
	uint32_t *bytes = p->bytes[place];
	memcpy(bytes, block, kind == PORT_TEXEL_DXT1 ? 8 : 16);
	if (kind == PORT_TEXEL_DXT1)
		bytes[2] = bytes[3] = 0;
	p->kinds[place] = (unsigned char)kind;
	port_wide_block_texels(texels, block, kind, 0);
	port_wide_tile_put(p, place, texels);
}

#if PORT_WIDE_EIGHT
/* the same eight texels at a time */
__attribute__((noinline, target("avx2"))) static void port_wide_block_fill_eight(struct port_wide_tile *p,
	unsigned place, BYTE const *block, int kind)
{
	struct port_wide_parts parts;
	uint32_t __attribute__((aligned(32))) texels[16];
	uint32_t *bytes = p->bytes[place];
	__m256i two = _mm256_setr_epi32(0, 2, 4, 6, 8, 10, 12, 14), first, second;
	__m256 colors;
	uint32_t bits;
	if (kind == PORT_TEXEL_DXT3)
	{
		port_wide_block_fill(p, place, block, kind);
		return;
	}
	memcpy(bytes, block, kind == PORT_TEXEL_DXT1 ? 8 : 16);
	if (kind == PORT_TEXEL_DXT1)
		bytes[2] = bytes[3] = 0;
	p->kinds[place] = (unsigned char)kind;
	port_wide_colors_of(&parts, bytes[kind == PORT_TEXEL_DXT1 ? 0 : 2], kind == PORT_TEXEL_DXT1 ? 1 : 2);
	bits = bytes[kind == PORT_TEXEL_DXT1 ? 1 : 3];
	colors = _mm256_broadcast_ps((__m128 const *)(void const *)parts.colors);
	first = _mm256_castps_si256(_mm256_permutevar_ps(colors, _mm256_srlv_epi32(_mm256_set1_epi32((int)bits), two)));
	second = _mm256_castps_si256(_mm256_permutevar_ps(colors, _mm256_srlv_epi32(_mm256_set1_epi32((int)(bits >> 16)), two)));
	if (kind == PORT_TEXEL_DXT5)
	{
		__m256i three = _mm256_setr_epi32(0, 3, 6, 9, 12, 15, 18, 21), alphas;
		port_wide_alphas_of(&parts, bytes[0] & 0xffff);
		alphas = _mm256_load_si256((__m256i const *)(void const *)parts.alphas);
		first = _mm256_or_si256(first, _mm256_permutevar8x32_epi32(alphas, _mm256_srlv_epi32(
			_mm256_set1_epi32((int)((bytes[0] >> 16) | (bytes[1] << 16))), three)));
		second = _mm256_or_si256(second, _mm256_permutevar8x32_epi32(alphas, _mm256_srlv_epi32(
			_mm256_set1_epi32((int)(bytes[1] >> 8)), three)));
	}
	_mm256_store_si256((__m256i *)(void *)texels, first);
	_mm256_store_si256((__m256i *)(void *)(texels + 8), second);
	port_wide_tile_put(p, place, texels);
}
#endif

/* the block at BLOCK in its PLACE of the tile, worked out again where the
   place holds another's */
static inline __attribute__((always_inline)) void port_wide_block_at(BYTE const *block, int kind, unsigned place,
	struct port_wide_tile *p)
{
	__m128i own = kind == PORT_TEXEL_DXT1 ? _mm_loadl_epi64((__m128i const *)(void const *)block) :
		_mm_loadu_si128((__m128i const *)(void const *)block);
	if (__builtin_expect(_mm_movemask_epi8(_mm_cmpeq_epi32(own, _mm_load_si128((__m128i const *)(void const *)
			p->bytes[place]))) != 0xffff || p->kinds[place] != kind, 0))
	{
#if PORT_WIDE_EIGHT
		if (__atomic_load_n(&port_wide_lanes_kept, __ATOMIC_RELAXED) == 8 &&
			!__atomic_load_n(&port_wide_halves_kept, __ATOMIC_RELAXED))
			port_wide_block_fill_eight(p, place, block, kind);
		else
#endif
			port_wide_block_fill(p, place, block, kind);
	}
}

/* the same, by the block's column and row (X and Y over 4): its first
   texel, a row PORT_WIDE_TILE_ROW words after the last */
static inline __attribute__((always_inline)) uint32_t const *port_wide_block_of(BYTE const *block, int kind, DWORD x,
	DWORD y, struct port_wide_tile *p)
{
	port_wide_block_at(block, kind, ((x >> 2) % PORT_WIDE_TILE_COLUMNS) | ((y >> 2) % PORT_WIDE_TILE_ROWS) *
		PORT_WIDE_TILE_COLUMNS, p);
	return &p->texels[y & (4 * PORT_WIDE_TILE_ROWS - 4)][x & (4 * PORT_WIDE_TILE_COLUMNS - 4)];
}

/* a level kept worked out (the part headed "levels kept worked out",
   below) */
struct port_kept_level
{
	uint32_t *texels;                    /* the first row's first texel; NULL: not worked out */
	unsigned row;                        /* the texels from a row to the next: the width, one more, and to a line's end */
	/* what it is of */
	BYTE const *bits;
	DWORD const *palette;
	DWORD width, height, pitch;
	int kind, read;
	size_t bytes;                        /* the level's own */
	unsigned long hash;
	/* what it was worked out from */
	BYTE *from;
	size_t room;                         /* the memory of both, 0: none */
	void *memory;
	unsigned long checked;               /* the time it was last found right (0: ask again) */
	unsigned long seen, last;            /* the beats a band last asked for it, and its last read that counted */
	unsigned times, changes;
	int busy, written, retired;
	int alike;                           /* every texel is the first one's word */
};

static struct port_kept_level const port_kept_nothing;
#define port_kept_none (&port_kept_nothing)
static struct port_kept_level const *port_kept_of(struct port_plan_level const *l);

/* the kept level to read L from, NULL for none */
static inline __attribute__((always_inline)) struct port_kept_level const *port_kept_at(struct port_plan_level const *l)
{
	struct port_kept_level const *kept = __atomic_load_n(&l->kept, __ATOMIC_ACQUIRE);
	if (__builtin_expect(!kept, 0))
		kept = port_kept_of(l);
	return kept == port_kept_none ? NULL : kept;
}

/* the places a span's lanes read of their levels: columns x0 and x1, rows
   y0 and y1 and (a volume's) slices z0 and z1, inside the level */
struct __attribute__((aligned(32))) port_wide_places
{
	DWORD x0[PORT_WIDE_MOST_LANES], x1[PORT_WIDE_MOST_LANES], y0[PORT_WIDE_MOST_LANES], y1[PORT_WIDE_MOST_LANES];
	DWORD z0[PORT_WIDE_MOST_LANES], z1[PORT_WIDE_MOST_LANES];
};

/* the lanes of OUT_OF, whose texels are not all inside their levels, each
   coordinate through the address mode; the lanes of ODD (read by
   themselves later) are given place 0. The answer: a bit for each texel
   the border mode leaves out, eight a lane */
static __attribute__((noinline)) unsigned long long port_wide_edges(struct port_plan_level const *const levels[],
	struct port_wide_places *at, unsigned out_of, unsigned odd, int volume)
{
	unsigned long long border = 0;
	for (; out_of; out_of &= out_of - 1)
	{
		unsigned lane = (unsigned)__builtin_ctz(out_of), k;
		struct port_sampler const *s = &levels[lane]->s;
		long x = (long)at->x0[lane], y = (long)at->y0[lane], z = volume ? (long)at->z0[lane] : 0;
		int in_x[2], in_y[2], in_z[2] = { 1, 1 };
		at->x0[lane] = at->x1[lane] = at->y0[lane] = at->y1[lane] = at->z0[lane] = at->z1[lane] = 0;
		if (odd & (1u << lane))
			continue;
		in_x[0] = port_address(s->address_u, x, s->width, &at->x0[lane]);
		in_x[1] = port_address(s->address_u, x + 1, s->width, &at->x1[lane]);
		in_y[0] = port_address(s->address_v, y, s->height, &at->y0[lane]);
		in_y[1] = port_address(s->address_v, y + 1, s->height, &at->y1[lane]);
		if (volume)
		{
			in_z[0] = port_address(s->address_w, z, s->depth, &at->z0[lane]);
			in_z[1] = port_address(s->address_w, z + 1, s->depth, &at->z1[lane]);
		}
		if (!(in_x[0] & in_x[1] & in_y[0] & in_y[1] & in_z[0] & in_z[1]))
			for (k = 0; k < 8; k++)
				if (!(in_x[k & 1] & in_y[(k >> 1) & 1] & in_z[k >> 2]))
					border |= 1ull << (8 * lane + k);
	}
	return border;
}

/* a pixel's four texels (x0 y0, x1 y0, x0 y1, x1 y1) in its place of T */
static inline __attribute__((always_inline)) void port_wide_quad(uint32_t *t, uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
	_mm_store_si128((__m128i *)(void *)t, _mm_setr_epi32((int)a, (int)b, (int)c, (int)d));
}

/* a lane's texels from a kept level */
static inline __attribute__((always_inline)) void port_wide_quad_kept(struct port_kept_level const *kept,
	struct port_wide_places const *at, int point, uint32_t *t, unsigned lane)
{
	uint32_t const *above = kept->texels + (size_t)at->y0[lane] * kept->row, *below;
	if (point)
	{
		t[0] = above[at->x0[lane]];
		return;
	}
	below = kept->texels + (size_t)at->y1[lane] * kept->row;
	port_wide_quad(t, above[at->x0[lane]], above[at->x1[lane]], below[at->x0[lane]], below[at->x1[lane]]);
}

static inline __attribute__((always_inline)) void port_wide_fetch_blocks(struct port_plan_level const *const levels[],
	struct port_wide_places const *at, int point, struct port_wide_tile *tiles, uint32_t t[][4], unsigned lanes, int kind)
{
	DWORD block_bytes = kind == PORT_TEXEL_DXT1 ? 8 : 16;
	unsigned lane;
	for (lane = 0; lane < lanes; lane++)
	{
		struct port_plan_level const *l = levels[lane];
		struct port_kept_level const *kept = port_kept_at(l);
		DWORD x0 = at->x0[lane], x1 = at->x1[lane], y0 = at->y0[lane], y1 = at->y1[lane];
		struct port_wide_tile *own = tiles + (l->slots >> 2);
		BYTE const *row = l->s.bits + (y0 >> 2) * l->s.pitch, *block = row + (x0 >> 2) * block_bytes;
		uint32_t const *p;
		unsigned k = PORT_WIDE_TILE_ROW * (y0 & 3) + (x0 & 3);
		if (kept)
		{
			port_wide_quad_kept(kept, at, point, t[lane], lane);
			continue;
		}
		p = port_wide_block_of(block, kind, x0, y0, own);
		if (point)
		{
			t[lane][0] = p[k];
			continue;
		}
		if (x1 == x0 + 1 && y1 == y0 + 1 && (x0 & 3) != 3 && (y0 & 3) != 3)
		{
			/* the four in one block */
			_mm_store_si128((__m128i *)(void *)t[lane], _mm_castps_si128(_mm_loadh_pi(_mm_castsi128_ps(
				_mm_loadl_epi64((__m128i const *)(void const *)(p + k))), (__m64 const *)(void const *)(p + k + PORT_WIDE_TILE_ROW))));
			continue;
		}
		/* across blocks: each texel's word taken before the next block is
		   looked up (two blocks may share a place) */
		{
			unsigned k1 = PORT_WIDE_TILE_ROW * (y0 & 3) + (x1 & 3);
			BYTE const *across = row + (x1 >> 2) * block_bytes;
			uint32_t a = p[k], b, c;
			if (across != block)
				p = port_wide_block_of(across, kind, x1, y0, own);
			b = p[k1];
			row = l->s.bits + (y1 >> 2) * l->s.pitch;
			block = row + (x0 >> 2) * block_bytes;
			across = row + (x1 >> 2) * block_bytes;
			p = port_wide_block_of(block, kind, x0, y1, own);
			k = PORT_WIDE_TILE_ROW * (y1 & 3) + (x0 & 3);
			k1 = PORT_WIDE_TILE_ROW * (y1 & 3) + (x1 & 3);
			c = p[k];
			if (across != block)
				p = port_wide_block_of(across, kind, x1, y1, own);
			port_wide_quad(t[lane], a, b, c, p[k1]);
		}
	}
}

/* a texel's bytes as a word */
static inline __attribute__((always_inline)) uint32_t port_wide_word(struct port_sampler const *s, int kind,
	BYTE const *p)
{
	uint32_t v;
	switch (kind)
	{
	case PORT_TEXEL_ARGB8888:
		memcpy(&v, p, sizeof(v));
		return v;
	case PORT_TEXEL_XRGB8888:
		memcpy(&v, p, sizeof(v));
		return v | 0xff000000u;
	case PORT_TEXEL_ARGB4444:
		v = p[0] | ((uint32_t)p[1] << 8);
		return ((v & 0xf) | ((v & 0xf0) << 4) | ((v & 0xf00) << 8) | ((v & 0xf000) << 12)) * 17;
	case PORT_TEXEL_Y8: return p[0] * 0x010101u | 0xff000000u;
	case PORT_TEXEL_AY8: return p[0] * 0x01010101u;
	case PORT_TEXEL_A8: return ((uint32_t)p[0] << 24) | 0xffffffu;
	case PORT_TEXEL_A8Y8: return p[0] * 0x010101u | ((uint32_t)p[1] << 24);
	default: return s->palette ? s->palette[p[0]] : 0;   /* PORT_TEXEL_P8 */
	}
}

static inline __attribute__((always_inline)) DWORD port_wide_bytes(int kind)
{
	return kind == PORT_TEXEL_ARGB8888 || kind == PORT_TEXEL_XRGB8888 ? 4 : kind == PORT_TEXEL_ARGB4444 ||
		kind == PORT_TEXEL_A8Y8 ? 2 : 1;
}

static inline __attribute__((always_inline)) void port_wide_fetch_rows(struct port_plan_level const *const levels[],
	struct port_wide_places const *at, int point, uint32_t t[][4], unsigned lanes, int kind)
{
	DWORD bytes = port_wide_bytes(kind);
	unsigned lane;
	for (lane = 0; lane < lanes; lane++)
	{
		struct port_sampler const *s = &levels[lane]->s;
		BYTE const *row = s->bits + at->y0[lane] * s->pitch;
		DWORD x0 = at->x0[lane] * bytes, x1 = at->x1[lane] * bytes;
		BYTE const *below;
		if (point)
		{
			t[lane][0] = port_wide_word(s, kind, row + x0);
			continue;
		}
		below = s->bits + at->y1[lane] * s->pitch;
		if (bytes == 4 && x1 == x0 + 4)
		{
			/* two words side by side, twice */
			__m128i four = _mm_castps_si128(_mm_loadh_pi(_mm_castsi128_ps(
				_mm_loadl_epi64((__m128i const *)(void const *)(row + x0))), (__m64 const *)(void const *)(below + x0)));
			if (kind == PORT_TEXEL_XRGB8888)
				four = _mm_or_si128(four, _mm_set1_epi32((int)0xff000000u));
			_mm_store_si128((__m128i *)(void *)t[lane], four);
			continue;
		}
		port_wide_quad(t[lane], port_wide_word(s, kind, row + x0), port_wide_word(s, kind, row + x1),
			port_wide_word(s, kind, below + x0), port_wide_word(s, kind, below + x1));
	}
}

static inline __attribute__((always_inline)) void port_wide_fetch_swizzled(
	struct port_plan_level const *const levels[], struct port_wide_places const *at, int point,
	uint32_t t[][4], unsigned lanes, int kind)
{
	DWORD bytes = port_wide_bytes(kind);
	unsigned lane;
	for (lane = 0; lane < lanes; lane++)
	{
		struct port_plan_level const *l = levels[lane];
		struct port_sampler const *s = &l->s;
		struct port_kept_level const *kept = port_kept_at(l);
		DWORD mask = l->swizzle_mask, common = l->swizzle_common;
		DWORD x0 = at->x0[lane], y0 = at->y0[lane], x1, y1;
		/* port_plan_fetch's offsets: the common bits spread, a longer
		   side's other bits (the shorter side has none) above them: from
		   bit common to bit 2 * common */
		DWORD sx0 = port_wide_spread[x0 & mask] | ((x0 & ~mask) << common);
		DWORD sy0 = (port_wide_spread[y0 & mask] << 1) | ((y0 & ~mask) << common);
		DWORD sx1, sy1;
		if (kept)
		{
			port_wide_quad_kept(kept, at, point, t[lane], lane);
			continue;
		}
		if (point)
		{
			t[lane][0] = port_wide_word(s, kind, s->bits + (sx0 | sy0) * bytes);
			continue;
		}
		x1 = at->x1[lane];
		y1 = at->y1[lane];
		sx1 = port_wide_spread[x1 & mask] | ((x1 & ~mask) << common);
		sy1 = (port_wide_spread[y1 & mask] << 1) | ((y1 & ~mask) << common);
		port_wide_quad(t[lane], port_wide_word(s, kind, s->bits + (sx0 | sy0) * bytes),
			port_wide_word(s, kind, s->bits + (sx1 | sy0) * bytes), port_wide_word(s, kind, s->bits + (sx0 | sy1) * bytes),
			port_wide_word(s, kind, s->bits + (sx1 | sy1) * bytes));
	}
}

/* ---- levels kept worked out ----

   A tile a band (port_wide_tile) compares each compressed block with the
   memory once a draw and band and works it out again where the tile lost
   it, and a swizzled level's texels are read one by one, each at its place
   in the swizzled order: work done again and again for textures that do
   not change.

   So a level that draws keep reading is worked out whole, once, as rows of
   32-bit texels, which every band and every later draw reads. With it go
   the bytes it was worked out from (and a palette's 256 colours), and the
   place in time it was last found equal to the memory. The game writes a
   texture's memory only after a wait that comes through graphics_raster.c
   (a lock, a busy test, the device's waits), or without one in a place
   where the device moves the memory's epoch (graphics.h), so there:

   - port_pixel_kept_moved (every wait for all, every move of the epoch but
     the software's own draws and clears) moves the time on: each kept
     level is compared with the memory again before its next use;
   - port_pixel_kept_changes (a wait for some memory alone) marks the
     levels over that memory for the same;
   - port_pixel_kept_written (the memory a queued draw, clear or copy
     writes) puts the levels over it out of use: such memory changes in the
     queue's order, with no wait, so its readers read the memory itself.

   A queued draw's textures do not change while it waits in the queue (the
   game waits first), so what the first band to ask finds right stays right
   for the draw's other bands. The levels read lately are compared when the
   draw is set up, before any band has it (port_kept_ahead), so bands
   seldom meet at one level; any other by the first band to ask, alone, and
   bands that ask meanwhile read the memory and ask again. A level is
   worked out when draws some way apart have read it and only up to
   PORT_KEPT_BYTES in all; one whose bytes keep changing is left alone.
   Levels are given up in port_pixel_kept_tidy, once no draw can read them.

   How often and how lately a level is read is counted in beats: one a
   draw, clear or copy of the device's thread (port_pixel_kept_beat), and
   as many as PORT_KEPT_MOVE a move of the time. The time alone says too
   little there: a loading screen draws the same pictures for hundreds of
   frames without one wait that moves it. Beats say nothing about what is
   right: a level is stale by the time and the marks alone.

   HALO2_PORT_PIXEL_KEPT: unset or 1, this; 0, every draw reads the memory;
   check: every draw's first use compares the level with the memory
   whatever the time says, and the levels found stale are counted. */
#define PORT_KEPT_LEVELS 8192            /* a power of two; at most three quarters of them used */
#define PORT_KEPT_BYTES ((size_t)128 << 20)
#define PORT_KEPT_MOVE 256u              /* the beats of a move of the time */
#define PORT_KEPT_APART 16u              /* reads so many beats apart count as two */
#define PORT_KEPT_TIMES 4                /* a level is worked out when so many reads counted */
#define PORT_KEPT_AHEAD (64 * PORT_KEPT_MOVE)       /* a level a band asked for within so many beats is compared ahead */
#define PORT_KEPT_WRITES 48              /* the ranges of memory draws write that are kept */
#define PORT_KEPT_UNREAD (256 * PORT_KEPT_MOVE)     /* a level not read for so many beats may be given up */
#define PORT_KEPT_WRITTEN (2048 * PORT_KEPT_MOVE)   /* memory no draw wrote for so many beats is a texture's again */

static struct port_kept_level port_kept_levels[PORT_KEPT_LEVELS];
/* the memory of each level known (and of its palette), one after another,
   for the waits for some memory: a hundred and more a frame ask, and
   thousands while the game brings in a new part of a level. So the spans'
   ends lie in rows of their own, looked at four at a time, each address
   with its top bit turned over: the processor compares signed numbers */
static struct __attribute__((aligned(16))) port_kept_spans
{
	int32_t from[2 * PORT_KEPT_LEVELS], to[2 * PORT_KEPT_LEVELS];
	struct port_kept_level *level[2 * PORT_KEPT_LEVELS];
} port_kept_spans;
static unsigned port_kept_span_count;
static size_t port_kept_most = PORT_KEPT_BYTES, port_kept_bytes;
static unsigned port_kept_count;
static int port_kept_lock, port_kept_crowded;
static unsigned long port_kept_now = 1;          /* the time: moved on by the device's thread */
static unsigned long port_kept_beats = PORT_KEPT_MOVE;   /* and the beats, by it too */
static struct port_kept_write
{
	BYTE const *from, *to;
	unsigned long at;
} port_kept_writes[PORT_KEPT_WRITES];
/* asked, found right at the time, compared, their bytes, worked out,
   changed, left to the memory as draws write it, stale (the check's), left
   as read too seldom, for want of room, as they keep changing, while
   another thread is at them. Each thread has counts of its own (one shared
   count was a third of an ask's time); the threads past the last share it,
   and may lose some */
#define PORT_KEPT_TALLIES 96
static struct port_kept_tally
{
	unsigned long long n[12];
	char apart[32];
} __attribute__((aligned(64))) port_kept_tallies[PORT_KEPT_TALLIES];
static unsigned port_kept_tally_threads;
static __thread struct port_kept_tally *port_kept_tally_own;

static inline __attribute__((always_inline)) void port_kept_tell(unsigned which, size_t by)
{
	struct port_kept_tally *own = port_kept_tally_own;
	if (!own)
	{
		unsigned at = __atomic_fetch_add(&port_kept_tally_threads, 1, __ATOMIC_RELAXED);
		own = port_kept_tally_own = &port_kept_tallies[at < PORT_KEPT_TALLIES ? at : PORT_KEPT_TALLIES - 1];
	}
	__atomic_store_n(&own->n[which], __atomic_load_n(&own->n[which], __ATOMIC_RELAXED) + by, __ATOMIC_RELAXED);
}

static unsigned long long port_kept_told(unsigned which)
{
	unsigned long long all = 0;
	unsigned i;
	for (i = 0; i < PORT_KEPT_TALLIES; i++)
		all += __atomic_load_n(&port_kept_tallies[i].n[which], __ATOMIC_RELAXED);
	return all;
}

static void port_kept_last_report(void);

static int port_kept_mode(void)
{
	static int told;
	static int mode = -1;
	int got = __atomic_load_n(&mode, __ATOMIC_RELAXED);
	if (got < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_KEPT");
		got = asked && strcmp(asked, "0") == 0 ? 0 : asked && strcmp(asked, "check") == 0 ? 2 : 1;
		if (got == 2)
			port_pixel_at_end(port_kept_last_report, &told);
		__atomic_store_n(&mode, got, __ATOMIC_RELAXED);
	}
	return got;
}

static void port_kept_take(void)
{
	while (__atomic_exchange_n(&port_kept_lock, 1, __ATOMIC_ACQUIRE))
		_mm_pause();
}

static void port_kept_leave(void)
{
	__atomic_store_n(&port_kept_lock, 0, __ATOMIC_RELEASE);
}

static int port_kept_over(struct port_kept_level const *k, BYTE const *from, BYTE const *to)
{
	return (from < k->bits + k->bytes && k->bits < to) ||
		(k->palette && from < (BYTE const *)(k->palette + 256) && (BYTE const *)k->palette < to);
}

/* an address as the list of spans has it */
static int32_t port_kept_place(void const *at)
{
	return (int32_t)((uint32_t)(uintptr_t)at ^ 0x80000000u);
}

/* a level just known into the list of spans (with the lock, or with no draw queued) */
static void port_kept_list(struct port_kept_level *k)
{
	unsigned n = port_kept_span_count;
	port_kept_spans.from[n] = port_kept_place(k->bits);
	port_kept_spans.to[n] = port_kept_place(k->bits + k->bytes);
	port_kept_spans.level[n++] = k;
	if (k->palette)
	{
		port_kept_spans.from[n] = port_kept_place(k->palette);
		port_kept_spans.to[n] = port_kept_place(k->palette + 256);
		port_kept_spans.level[n++] = k;
	}
	__atomic_store_n(&port_kept_span_count, n, __ATOMIC_RELEASE);
}

/* 1 when draws write some of the level's memory, or did lately (with the lock).
   The device's thread may count beats and write a range's AT between this
   look at the beats and the one at the range (it takes no lock for a range it
   knows): AT is then the later of the two, and that is lately too */
static int port_kept_is_written(struct port_kept_level const *k)
{
	unsigned long beats = __atomic_load_n(&port_kept_beats, __ATOMIC_ACQUIRE);
	unsigned i;
	for (i = 0; i < PORT_KEPT_WRITES; i++)
		if (port_kept_writes[i].from &&
			(long)(beats - __atomic_load_n(&port_kept_writes[i].at, __ATOMIC_RELAXED)) < (long)PORT_KEPT_WRITTEN &&
			port_kept_over(k, port_kept_writes[i].from, port_kept_writes[i].to))
			return 1;
	return 0;
}

/* the device's thread: the memory may have changed anywhere (the time
   leaves out 0 when it goes round, the mark of a level that is not
   compared yet) */
void port_pixel_kept_moved(void)
{
	__atomic_store_n(&port_kept_now, port_kept_now + 1 ? port_kept_now + 1 : 1, __ATOMIC_RELEASE);
	__atomic_store_n(&port_kept_beats, port_kept_beats + PORT_KEPT_MOVE, __ATOMIC_RELEASE);
}

/* the device's thread: a draw, a clear or a copy of its own comes */
void port_pixel_kept_beat(void)
{
	__atomic_store_n(&port_kept_beats, port_kept_beats + 1, __ATOMIC_RELEASE);
}

/* the device's thread: the memory of BYTES from BITS on may change, and no queued draw reads it any more */
void port_pixel_kept_changes(void const *bits, size_t bytes)
{
	int32_t from = port_kept_place(bits), to = port_kept_place((BYTE const *)bits + bytes);
	__m128i first = _mm_set1_epi32(from), last = _mm_set1_epi32(to);
	unsigned i, count = __atomic_load_n(&port_kept_span_count, __ATOMIC_ACQUIRE);
	/* (whole fours only: past COUNT a drawing thread may be adding one) */
	for (i = 0; i + 4 <= count; i += 4)
	{
		__m128i over = _mm_and_si128(_mm_cmpgt_epi32(_mm_load_si128((__m128i const *)&port_kept_spans.to[i]), first),
			_mm_cmpgt_epi32(last, _mm_load_si128((__m128i const *)&port_kept_spans.from[i])));
		int found = _mm_movemask_ps(_mm_castsi128_ps(over));
		for (; found; found &= found - 1)
			__atomic_store_n(&port_kept_spans.level[i + (unsigned)__builtin_ctz((unsigned)found)]->checked, 0, __ATOMIC_RELEASE);
	}
	for (; i < count; i++)
		if (from < port_kept_spans.to[i] && port_kept_spans.from[i] < to)
			__atomic_store_n(&port_kept_spans.level[i]->checked, 0, __ATOMIC_RELEASE);
}

/* the device's thread: a draw, a clear or a copy about to be queued (or
   drawn) writes the memory of BYTES from BITS on */
void port_pixel_kept_written(void const *bits, size_t bytes)
{
	BYTE const *from = (BYTE const *)bits, *to;
	unsigned i, oldest = 0;
	if (!bits || !bytes || !port_kept_mode())
		return;
	to = from + bytes;
	/* (this thread alone changes the ranges) */
	for (i = 0; i < PORT_KEPT_WRITES; i++)
	{
		if (port_kept_writes[i].from && port_kept_writes[i].from <= from && to <= port_kept_writes[i].to)
		{
			/* known, and lately enough that no level over it is in use */
			if (port_kept_beats - port_kept_writes[i].at < PORT_KEPT_WRITTEN / 2)
			{
				__atomic_store_n(&port_kept_writes[i].at, port_kept_beats, __ATOMIC_RELAXED);
				return;
			}
			oldest = i;
			break;
		}
		if (port_kept_writes[i].at < port_kept_writes[oldest].at)
			oldest = i;
	}
	port_kept_take();
	port_kept_writes[oldest].from = from;
	port_kept_writes[oldest].to = to;
	port_kept_writes[oldest].at = port_kept_beats;
	for (i = 0; i < PORT_KEPT_LEVELS; i++)
		if (port_kept_levels[i].hash && port_kept_over(&port_kept_levels[i], from, to))
			__atomic_store_n(&port_kept_levels[i].written, 1, __ATOMIC_RELEASE);
	port_kept_leave();
}

/* the device's thread, once a frame and at each wait for every draw: of
   the draws ever queued (QUEUED) DRAWN are drawn. When room was short, the
   levels no draw has read lately are put out of use, and their memory is
   given back once every draw queued before that is drawn. The table itself
   is made anew, without the levels given up, only when no draw is queued */
void port_pixel_kept_tidy(unsigned long queued, unsigned long drawn)
{
	static unsigned long looked, until;
	static int retiring;
	struct port_kept_level *copy;
	unsigned i, at, left = 0;
	if (retiring && (long)(drawn - until) >= 0)
	{
		retiring = 0;
		for (i = 0; i < PORT_KEPT_LEVELS; i++)
		{
			struct port_kept_level *k = &port_kept_levels[i];
			if (!k->retired)
				continue;
			port_kept_take();
			port_kept_bytes -= k->room;
			port_kept_leave();
			free(k->memory);
			k->memory = NULL;
			k->texels = NULL;
			k->room = 0;
			k->times = k->changes = 0;
			k->checked = 0;
			__atomic_store_n(&k->retired, 0, __ATOMIC_RELEASE);
		}
	}
	if (retiring || !__atomic_load_n(&port_kept_crowded, __ATOMIC_ACQUIRE) ||
		port_kept_beats - looked < 32 * PORT_KEPT_MOVE)
		return;
	looked = port_kept_beats;
	port_kept_crowded = 0;
	for (i = 0; i < PORT_KEPT_LEVELS; i++)
		if (port_kept_levels[i].texels && port_kept_beats - __atomic_load_n(&port_kept_levels[i].seen, __ATOMIC_RELAXED) > PORT_KEPT_UNREAD)
		{
			__atomic_store_n(&port_kept_levels[i].retired, 1, __ATOMIC_RELEASE);
			retiring = 1;
		}
	until = queued;
	if (queued != drawn || port_kept_count < PORT_KEPT_LEVELS / 2)
		return;
	copy = (struct port_kept_level *)malloc(sizeof(port_kept_levels));
	if (!copy)
		return;
	memcpy(copy, port_kept_levels, sizeof(port_kept_levels));
	memset(port_kept_levels, 0, sizeof(port_kept_levels));
	port_kept_span_count = 0;
	retiring = 0;
	for (i = 0; i < PORT_KEPT_LEVELS; i++)
	{
		if (!copy[i].hash)
			continue;
		if (port_kept_beats - copy[i].seen > PORT_KEPT_UNREAD)
		{
			port_kept_bytes -= copy[i].room;
			free(copy[i].memory);
			continue;
		}
		for (at = (unsigned)copy[i].hash % PORT_KEPT_LEVELS; port_kept_levels[at].hash; at = (at + 1) % PORT_KEPT_LEVELS)
			;
		port_kept_levels[at] = copy[i];
		port_kept_list(&port_kept_levels[at]);
		left++;
	}
	port_kept_count = left;
	free(copy);
}

void port_pixel_kept_report(FILE *out)
{
	fprintf(out, "raster kept levels: %u known, %u million bytes; asked %llu times, %llu of them found right at the time, "
		"%llu compared (%llu million bytes), %llu worked out, %llu changed; left to the memory: %llu as draws write it, %llu read "
		"too seldom, %llu for want of room, %llu changing, %llu while another thread was at them; time %lu; %llu stale\n",
		port_kept_count, (unsigned)(port_kept_bytes / 1000000), port_kept_told(0), port_kept_told(1), port_kept_told(2),
		port_kept_told(3) / 1000000ull, port_kept_told(4), port_kept_told(5), port_kept_told(6), port_kept_told(8),
		port_kept_told(9), port_kept_told(10), port_kept_told(11), port_kept_now, port_kept_told(7));
}

static void port_kept_last_report(void)
{
	if (port_kept_told(7) || (port_kept_told(0) && port_kept_mode() == 2))
		port_pixel_kept_report(stderr);
}

/* where a level's copy keeps its palette: after its BYTES, at the next whole
   colour (a small level's bytes can be an odd number) */
static size_t port_kept_palette_at(size_t bytes)
{
	return (bytes + 3) & ~(size_t)3;
}

/* the texels worked out from the bytes kept */
static void port_kept_work_out(struct port_kept_level *k)
{
	DWORD x, y;
	if (k->read == PORT_PLAN_READ_BLOCKS)
	{
		DWORD block_bytes = k->kind == PORT_TEXEL_DXT1 ? 8 : 16, across = (k->width + 3) / 4, down = (k->height + 3) / 4;
		for (y = 0; y < down; y++)
			for (x = 0; x < across; x++)
			{
				uint32_t __attribute__((aligned(16))) texels[16];
				uint32_t *to = k->texels + (size_t)(4 * y) * k->row + 4 * x;
				BYTE const *block = k->from + (size_t)y * k->pitch + (size_t)x * block_bytes;
				unsigned row;
				if (k->kind == PORT_TEXEL_DXT1)
					port_wide_block_texels(texels, block, PORT_TEXEL_DXT1, 0);
				else
					port_wide_block_texels(texels, block, k->kind, 0);
				for (row = 0; row < 4; row++)
					memcpy(to + (size_t)row * k->row, texels + 4 * row, 16);
			}
	}
	else
	{
		struct port_sampler s;
		DWORD bytes = port_wide_bytes(k->kind);
		memset(&s, 0, sizeof(s));
		s.palette = k->palette ? (void *)(k->from + port_kept_palette_at(k->bytes)) : NULL;
		for (y = 0; y < k->height; y++)
		{
			uint32_t *to = k->texels + (size_t)y * k->row;
			/* (the two coordinates' bits lie apart) */
			DWORD down = port_swizzle(0, y, k->width, k->height), across = 0, side = port_swizzle(k->width - 1, 0, k->width, k->height);
			for (x = 0; x < k->width; x++)
			{
				to[x] = port_wide_word(&s, k->kind, k->from + (size_t)(down | across) * bytes);
				across = (across - side) & side;
			}
		}
	}
	/* the first column again after the last, for a pixel between the two */
	for (y = 0; y < k->height; y++)
		k->texels[(size_t)y * k->row + k->width] = k->texels[(size_t)y * k->row];
	/* whether the level is one colour (port_plan_alike_of) */
	k->alike = 1;
	for (y = 0; y < k->height && k->alike; y++)
		for (x = 0; x < k->width; x++)
			if (k->texels[(size_t)y * k->row + x] != k->texels[0])
			{
				k->alike = 0;
				break;
			}
}

/* ---- a whole level as bytes, for the drawing backend's images ----

   The backend's image of a texture holds each channel as the whole number it
   is over its channel's divisor (graphics_vulkan.c, "textures as images of
   bytes"). Taken from port_sampler_decode's numbers, that is a division's
   table, a product and a compare for every channel of every texel: 50 to 150
   ms in the frame a level's new textures come in, on the game's own thread.
   Here the whole numbers are taken as the texture has them, blocks as the
   eight-pixel reads take theirs (port_wide_block_texels), and nothing is
   rounded. HALO2_PORT_PIXEL_DECODE=0 turns it off (0 is answered, and the
   caller goes the long way); check also decodes each level the long way and
   compares the two. host/bytes_test.c holds every kind against it */

/* a word's four bytes in the image's order: red first */
static inline __attribute__((always_inline)) uint32_t port_bytes_turned(uint32_t word)
{
	return (word & 0xff00ff00u) | (word >> 16 & 0xff) | (word & 0xff) << 16;
}

/* a texel of 16 bits whose channels are fewer than 8 bits wide */
static inline __attribute__((always_inline)) uint32_t port_bytes_narrow(int kind, uint32_t v)
{
	switch (kind)
	{
	case PORT_TEXEL_ARGB4444:
		return (v >> 8 & 15) | (v >> 4 & 15) << 8 | (v & 15) << 16 | (v >> 12 & 15) << 24;
	case PORT_TEXEL_RGB565:
		return (v >> 11 & 31) | (v >> 5 & 63) << 8 | (v & 31) << 16 | 0xff000000u;
	default:   /* PORT_TEXEL_ARGB1555, PORT_TEXEL_XRGB1555 */
		return (v >> 10 & 31) | (v >> 5 & 31) << 8 | (v & 31) << 16 |
			(kind == PORT_TEXEL_XRGB1555 || (v & 0x8000) ? 0xff000000u : 0);
	}
}

/* a level's rows, for one kind */
static inline __attribute__((always_inline)) void port_bytes_rows(struct port_sampler const *s, int kind, int narrow,
	uint32_t *out)
{
	DWORD bytes = narrow ? 2 : port_wide_bytes(kind), x, y, side = 0;
	if (s->swizzled)
		side = port_swizzle(s->width - 1, 0, s->width, s->height);
	for (y = 0; y < s->height; y++, out += s->width)
	{
		BYTE const *row = s->bits + (s->swizzled ? port_swizzle(0, y, s->width, s->height) * bytes : y * s->pitch);
		DWORD across = 0;
		for (x = 0; x < s->width; x++)
		{
			BYTE const *p = row + (s->swizzled ? across : x) * bytes;
			out[x] = narrow ? port_bytes_narrow(kind, p[0] | (uint32_t)p[1] << 8) :
				port_bytes_turned(port_wide_word(s, kind, p));
			across = (across - side) & side;   /* (the next column's bits, the row's lying apart) */
		}
	}
}

/* Four 32-bit texels are contiguous in a linear row. In swizzled order
   they come in pairs. The column bits of width - 4 leave the two low
   bits out, so across advances by four columns. */
static void port_bytes_words(struct port_sampler const *s, uint32_t *out)
{
	__m128i const alpha = _mm_set1_epi32(s->kind == PORT_TEXEL_XRGB8888 ? (int)0xff000000u : 0);
	DWORD x, y, side = port_swizzle(s->width - 4, 0, s->width, s->height);
	DWORD second = port_swizzle(2, 0, s->width, s->height);
	for (y = 0; y < s->height; y++, out += s->width)
	{
		BYTE const *row = s->bits + (s->swizzled ? port_swizzle(0, y, s->width, s->height) * 4 : y * s->pitch);
		DWORD across = 0;
		for (x = 0; x < s->width; x += 4)
		{
			__m128i v;
			if (s->swizzled)
			{
				BYTE const *pair = row + 4 * across;
				v = _mm_unpacklo_epi64(_mm_loadl_epi64((__m128i const *)(void const *)pair),
					_mm_loadl_epi64((__m128i const *)(void const *)(pair + 4 * second)));
				across = (across - side) & side;
			}
			else
				v = _mm_loadu_si128((__m128i const *)(void const *)(row + 4 * x));
			_mm_storeu_si128((__m128i *)(void *)(out + x), _mm_or_si128(port_bytes_red_first(v), alpha));
		}
	}
}

/* Whole blocks have four complete rows to write. Keep the edge copies
   of the other reader for a short last row or column, including the
   smallest levels. */
static inline __attribute__((always_inline)) void port_bytes_blocks(struct port_sampler const *s, int kind, uint32_t *out)
{
	DWORD x, y, width = s->width;
	if ((width | s->height) & 3)
	{
		port_block_bytes(s, kind, out);
		return;
	}
	for (y = 0; y < s->height; y += 4)
	{
		BYTE const *block = s->bits + (size_t)(y / 4) * s->pitch;
		for (x = 0; x < width; x += 4, block += kind == PORT_TEXEL_DXT1 ? 8 : 16)
		{
			uint32_t texels[16], *to = out + (size_t)y * width + x;
			port_wide_block_texels(texels, block, kind, 1);
			memcpy(to, texels, 16);
			memcpy(to + width, texels + 4, 16);
			memcpy(to + 2 * width, texels + 8, 16);
			memcpy(to + 3 * width, texels + 12, 16);
		}
	}
}

/* the check: the level the long way, each channel's whole number the
   nearest to its value times its divisor */
static void port_bytes_checked(struct port_sampler const *sampler, DWORD level, DWORD face, size_t texels,
	float const divisors[4], BYTE const *got)
{
	static unsigned long levels, wrong;
	float *values = (float *)malloc(texels * 4 * sizeof(float));
	size_t i;
	if (!values)
		return;
	port_sampler_decode(sampler, level, face, values);
	for (i = 0; i < 4 * texels; i++)
		if ((float)got[i] / divisors[i & 3] != values[i])
			break;
	levels++;
	if (i < 4 * texels)
		wrong++;
	if (i < 4 * texels ? wrong <= 20 : !(levels & (levels - 1)))
		fprintf(stderr, "pixel bytes check: %lu levels compared, %lu different\n", levels, wrong);
	free(values);
}

/* one level's face of a texture into OUT, four bytes a texel (red, green,
   blue, alpha), each the whole number that over its channel's of DIVISORS is
   port_sampler_decode's value. 0, with nothing written, for a texture it
   does not take, including signed parts and other divisors than the kind's */
int port_sampler_bytes(struct port_sampler const *sampler, DWORD level, DWORD face, float const divisors[4], BYTE *out)
{
	struct port_sampler s;
	float red = 255.0f, green = 255.0f, blue = 255.0f, alpha = 255.0f;
	int on = port_decode_blocks();
	uint32_t *to = (uint32_t *)(void *)out;
	if (!on || sampler->volume || sampler->signs)
		return 0;
	port_sampler_level_of(sampler, level, &s);
	if (s.kind == PORT_TEXEL_ARGB4444)
		red = green = blue = alpha = 15.0f;
	else if (s.kind == PORT_TEXEL_ARGB1555 || s.kind == PORT_TEXEL_XRGB1555 || s.kind == PORT_TEXEL_RGB565)
	{
		red = blue = 31.0f;
		green = s.kind == PORT_TEXEL_RGB565 ? 63.0f : 31.0f;
	}
	/* The column mask needs every column bit set in width - 1. */
	if (divisors[0] != red || divisors[1] != green || divisors[2] != blue || divisors[3] != alpha ||
		(s.swizzled && (s.depth > 1 || (s.width & (s.width - 1)))))
		return 0;
	s.bits += (size_t)face * s.face_bytes;
	switch (s.kind)
	{
	case PORT_TEXEL_ARGB8888: case PORT_TEXEL_XRGB8888:
		if (!(s.width & 3))
			port_bytes_words(&s, to);
		else
			port_bytes_rows(&s, s.kind, 0, to);
		break;
	case PORT_TEXEL_Y8: port_bytes_rows(&s, PORT_TEXEL_Y8, 0, to); break;
	case PORT_TEXEL_AY8: port_bytes_rows(&s, PORT_TEXEL_AY8, 0, to); break;
	case PORT_TEXEL_A8: port_bytes_rows(&s, PORT_TEXEL_A8, 0, to); break;
	case PORT_TEXEL_A8Y8: port_bytes_rows(&s, PORT_TEXEL_A8Y8, 0, to); break;
	case PORT_TEXEL_P8: port_bytes_rows(&s, PORT_TEXEL_P8, 0, to); break;
	case PORT_TEXEL_ARGB4444: port_bytes_rows(&s, PORT_TEXEL_ARGB4444, 1, to); break;
	case PORT_TEXEL_ARGB1555: port_bytes_rows(&s, PORT_TEXEL_ARGB1555, 1, to); break;
	case PORT_TEXEL_XRGB1555: port_bytes_rows(&s, PORT_TEXEL_XRGB1555, 1, to); break;
	case PORT_TEXEL_RGB565: port_bytes_rows(&s, PORT_TEXEL_RGB565, 1, to); break;
	case PORT_TEXEL_DXT1: port_bytes_blocks(&s, PORT_TEXEL_DXT1, to); break;
	case PORT_TEXEL_DXT3: port_bytes_blocks(&s, PORT_TEXEL_DXT3, to); break;
	case PORT_TEXEL_DXT5: port_bytes_blocks(&s, PORT_TEXEL_DXT5, to); break;
	default: return 0;
	}
	if (on == 2)
		port_bytes_checked(sampler, level, face, (size_t)s.width * s.height, divisors, out);
	return 1;
}

/* a level's texels four together for an image of fours: each with the one
   after it, the one below and the one below and after (the last column's
   after it the first's, the last row's below it the first's) */
void port_texels_fours(uint32_t const *texels, DWORD width, DWORD height, BYTE *out)
{
	DWORD x, y;
	for (y = 0; y < height; y++)
	{
		uint32_t const *row = texels + (size_t)y * width, *below = y + 1 < height ? row + width : texels;
		for (x = 0; x + 5 <= width; x += 4, out += 64)
		{
			__m128i a = _mm_loadu_si128((__m128i const *)(void const *)(row + x));
			__m128i b = _mm_loadu_si128((__m128i const *)(void const *)(row + x + 1));
			__m128i c = _mm_loadu_si128((__m128i const *)(void const *)(below + x));
			__m128i d = _mm_loadu_si128((__m128i const *)(void const *)(below + x + 1));
			__m128i top = _mm_unpacklo_epi32(a, b), bottom = _mm_unpacklo_epi32(c, d);
			_mm_storeu_si128((__m128i *)(void *)out, _mm_unpacklo_epi64(top, bottom));
			_mm_storeu_si128((__m128i *)(void *)(out + 16), _mm_unpackhi_epi64(top, bottom));
			top = _mm_unpackhi_epi32(a, b);
			bottom = _mm_unpackhi_epi32(c, d);
			_mm_storeu_si128((__m128i *)(void *)(out + 32), _mm_unpacklo_epi64(top, bottom));
			_mm_storeu_si128((__m128i *)(void *)(out + 48), _mm_unpackhi_epi64(top, bottom));
		}
		for (; x < width; x++, out += 16)
		{
			DWORD after = x + 1 < width ? x + 1 : 0;
			uint32_t four[4];
			four[0] = row[x];
			four[1] = row[after];
			four[2] = below[x];
			four[3] = below[after];
			memcpy(out, four, sizeof(four));
		}
	}
}

/* the kept level of L, right for the draw L is of, and L's from here on;
   port_kept_none where the draw reads the memory; NULL where another
   thread is at work on it (then too, this time). In the draw's bands; or
   AHEAD, where the draw is set up: a level known, worked out and asked for
   lately alone, any other left for the bands to ask */
static __attribute__((noinline)) struct port_kept_level const *port_kept_ask(struct port_plan_level const *l, int ahead)
{
	struct port_kept_level const *answer = port_kept_none, **own = &((struct port_plan_level *)l)->kept;
	struct port_kept_level *k;
	DWORD const *palette = l->s.kind == PORT_TEXEL_P8 ? (DWORD const *)l->s.palette : NULL;
	DWORD pitch = l->read == PORT_PLAN_READ_BLOCKS ? l->s.pitch : 0;
	size_t bytes = l->read == PORT_PLAN_READ_BLOCKS ? (size_t)pitch * ((l->s.height + 3) / 4) :
		(size_t)l->s.width * l->s.height * port_wide_bytes(l->s.kind);
	unsigned long now = __atomic_load_n(&port_kept_now, __ATOMIC_ACQUIRE), hash;
	unsigned long beats = __atomic_load_n(&port_kept_beats, __ATOMIC_ACQUIRE);
	unsigned at, tries;
	int mode = port_kept_mode(), right, why = 6;
	port_kept_tell(0, 1);
	if (!mode || (l->read != PORT_PLAN_READ_BLOCKS && l->read != PORT_PLAN_READ_SWIZZLED) || l->s.width > 2048 ||
		l->s.height > 2048 || !bytes || (l->read == PORT_PLAN_READ_SWIZZLED && ((l->s.width & (l->s.width - 1)) ||
		(l->s.height & (l->s.height - 1)))))
		goto none;
	hash = (unsigned long)(((size_t)l->s.bits >> 4) * 2654435761u ^ (size_t)palette * 40503u ^ l->s.width * 65599u ^
		l->s.height * 257u ^ pitch * 31u ^ (unsigned)l->s.kind);
	hash ^= hash >> 15;
	hash |= 1ul << 31;   /* (never 0: a free place's) */
	for (at = (unsigned)hash % PORT_KEPT_LEVELS, tries = 0; ; at = (at + 1) % PORT_KEPT_LEVELS)
	{
		unsigned long held;
		k = &port_kept_levels[at];
		held = __atomic_load_n(&k->hash, __ATOMIC_ACQUIRE);
		if (held == hash && k->bits == l->s.bits && k->palette == palette && k->width == l->s.width &&
			k->height == l->s.height && k->pitch == pitch && k->kind == l->s.kind && k->read == l->read)
			break;
		if (!held && ahead)
			return NULL;
		if (!held)
		{
			/* not known: put here, unless another thread took the place */
			port_kept_take();
			if (k->hash)
			{
				port_kept_leave();
				at = (at + PORT_KEPT_LEVELS - 1) % PORT_KEPT_LEVELS;
				continue;
			}
			if (port_kept_count >= PORT_KEPT_LEVELS / 4 * 3)
			{
				port_kept_crowded = 1;
				port_kept_leave();
				goto none;
			}
			k->bits = l->s.bits;
			k->palette = palette;
			k->width = l->s.width;
			k->height = l->s.height;
			k->pitch = pitch;
			k->kind = l->s.kind;
			k->read = l->read;
			k->bytes = bytes;
			k->written = port_kept_is_written(k);
			port_kept_list(k);
			port_kept_count++;
			__atomic_store_n(&k->hash, hash, __ATOMIC_RELEASE);
			port_kept_leave();
			break;
		}
		if (++tries >= PORT_KEPT_LEVELS)
			goto none;
	}
	if (ahead && (!__atomic_load_n(&k->checked, __ATOMIC_ACQUIRE) && !k->room))
		return NULL;
	/* (a band may have asked since this thread looked at the beats) */
	if (ahead && (long)(beats - __atomic_load_n(&k->seen, __ATOMIC_RELAXED)) >= (long)PORT_KEPT_AHEAD)
		return NULL;
	if (__atomic_load_n(&k->retired, __ATOMIC_ACQUIRE))
	{
		why = 9;
		goto none;
	}
	if (__atomic_load_n(&k->written, __ATOMIC_ACQUIRE))
	{
		/* (looked at again now and then: memory drawn to long ago) */
		if (beats - __atomic_load_n(&k->seen, __ATOMIC_RELAXED) < PORT_KEPT_UNREAD)
			goto none;
		port_kept_take();
		__atomic_store_n(&k->seen, beats, __ATOMIC_RELAXED);
		__atomic_store_n(&k->checked, 0, __ATOMIC_RELEASE);
		__atomic_store_n(&k->written, port_kept_is_written(k), __ATOMIC_RELEASE);
		port_kept_leave();
		goto none;
	}
	if (mode != 2 && __atomic_load_n(&k->checked, __ATOMIC_ACQUIRE) == now)
	{
		port_kept_tell(1, 1);
		answer = k;
		goto none;
	}
	if (__atomic_exchange_n(&k->busy, 1, __ATOMIC_ACQUIRE))
	{
		port_kept_tell(11, 1);
		return NULL;
	}
	right = __atomic_load_n(&k->checked, __ATOMIC_ACQUIRE) == now;
	if (!k->times || beats - k->last >= PORT_KEPT_APART)
	{
		k->times++;
		k->last = beats;
	}
	if (!ahead)
		__atomic_store_n(&k->seen, beats, __ATOMIC_RELAXED);
	if (mode == 2 || !right)
	{
		if (!k->texels)
		{
			/* worked out the first time: the texels (32 before the first
			   and after the last are inside, for a load that starts or
			   ends off a row), then the bytes and the palette */
			unsigned row = (((k->width + 3) & ~3u) + 1 + 15) & ~15u;
			size_t rows = (k->height + 3) & ~3u, room = (rows * row + 64) * 4 + 64 + port_kept_palette_at(bytes) +
				(palette ? 1024 : 0);
			why = 8;
			if (k->times < PORT_KEPT_TIMES)
				goto leave;
			why = 9;
			port_kept_take();
			if (port_kept_bytes + room > port_kept_most)
			{
				port_kept_crowded = 1;
				port_kept_leave();
				goto leave;
			}
			port_kept_bytes += room;
			port_kept_leave();
			k->memory = calloc(1, room);
			if (!k->memory)
			{
				port_kept_take();
				port_kept_bytes -= room;
				port_kept_leave();
				k->times = 0;
				goto leave;
			}
			k->room = room;
			k->row = row;
			k->from = (BYTE *)k->memory + (room - port_kept_palette_at(bytes) - (palette ? 1024 : 0));
			k->texels = (uint32_t *)(((size_t)k->memory + 63) & ~(size_t)63) + 32;
		}
		else if (memcmp(k->from, k->bits, bytes) == 0 && (!palette || memcmp(k->from + port_kept_palette_at(bytes), palette, 1024) == 0))
		{
			port_kept_tell(2, 1);
			port_kept_tell(3, bytes);
			goto same;
		}
		else
		{
			port_kept_tell(5, 1);
			if (right)
				port_kept_tell(7, 1);
			if (right && port_kept_told(7) <= 5)
				fprintf(stderr, "raster kept levels: a level of %lu by %lu (kind %d) changed in the memory with no wait\n",
					(unsigned long)k->width, (unsigned long)k->height, k->kind);
			/* one that changes at more than every eighth time is left alone */
			if (++k->changes * 8 > k->times + 64)
			{
				__atomic_store_n(&k->checked, 0, __ATOMIC_RELEASE);
				why = 10;
				goto leave;
			}
		}
		memcpy(k->from, k->bits, bytes);
		if (palette)
			memcpy(k->from + port_kept_palette_at(bytes), palette, 1024);
		port_kept_work_out(k);
		port_kept_tell(4, 1);
same:
		__atomic_store_n(&k->checked, now, __ATOMIC_RELEASE);
	}
	answer = k;
leave:
	__atomic_store_n(&k->busy, 0, __ATOMIC_RELEASE);
none:
	if (answer == port_kept_none)
		port_kept_tell(why, 1);
	__atomic_store_n(own, answer, __ATOMIC_RELEASE);
	return answer;
}

static struct port_kept_level const *port_kept_of(struct port_plan_level const *l)
{
	return port_kept_ask(l, 0);
}

/* a plan just made: the kept levels its stages read */
static void port_kept_ahead(struct port_pixel_plan *plan, struct port_pixel_state const *state)
{
	DWORD u, level, levels, face;
	if (!port_kept_mode())
		return;
	for (u = 0; u < plan->used_count; u++)
	{
		struct port_plan_texture *t = &plan->textures[plan->used[u]];
		if (!t->fast && !t->cube_fast)
			continue;
		levels = state->samplers[plan->used[u]].mip_levels;
		if (levels > PORT_SAMPLER_LEVELS)
			levels = PORT_SAMPLER_LEVELS;
		if (t->fast)
			for (level = 0; level < levels; level++)
				port_kept_ask(&t->level[level], 1);
		else
			for (face = 0; face < 6; face++)
				for (level = 0; level < levels; level++)
					port_kept_ask(&t->faces[face][level], 1);
	}
}

/* the stages whose texture is one colour (the game binds a texture of a
   few white, black or grey texels where a program asks for one more than
   the material has): every level the stage can read is kept and each of
   its texels is the same word. Whatever the place, the filter and the
   level of detail, a read then weighs that word with itself, which gives
   its parts back exactly, as long as the place is a number
   (graphics_raster.c asks that of each triangle:
   port_raster_alike_holds). So the stage is a constant of the draw: its
   coordinates are not weighed, no level of detail is worked out for it
   and no texel is read, and the program's code is written with its value.
   HALO2_PORT_PIXEL_ALIKE=0: every stage is read */
static int port_pixel_alike_value = -1;

static void port_plan_alike_of(struct port_pixel_plan *plan, struct port_pixel_state const *state)
{
	DWORD u, level;
	if (port_pixel_alike_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_ALIKE");
		port_pixel_alike_value = !(asked && strcmp(asked, "0") == 0);
	}
	if (!port_pixel_alike_value || plan->wide != 1)
		return;
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD stage = plan->used[u], levels = state->samplers[stage].mip_levels;
		struct port_plan_texture const *t = &plan->textures[stage];
		uint32_t word = 0;
		if (state->texture_modes[stage] != 1 || !state->samplers[stage].on || (t->flat != 1 && t->flat != 2) || !levels)
			continue;
		if (levels > PORT_SAMPLER_LEVELS)
			levels = PORT_SAMPLER_LEVELS;
		for (level = 0; level < levels; level++)
		{
			struct port_kept_level const *kept = __atomic_load_n(&t->level[level].kept, __ATOMIC_ACQUIRE);
			/* (the levels past one of one colour are asked for here: the
			   bands may never read them) */
			if (!kept && level)
				kept = port_kept_ask(&t->level[level], 0);
			if (!kept || kept == port_kept_none || !kept->alike || (level && kept->texels[0] != word))
				break;
			word = kept->texels[0];
			/* (no band reads it now: it is in use all the same) */
			__atomic_store_n(&((struct port_kept_level *)kept)->seen, __atomic_load_n(&port_kept_beats, __ATOMIC_RELAXED),
				__ATOMIC_RELAXED);
		}
		if (level < levels)
			continue;
		plan->alike |= 1u << stage;
		plan->alike_value[stage][0] = (float)((word >> 16) & 0xff) / 255.0f;
		plan->alike_value[stage][1] = (float)((word >> 8) & 0xff) / 255.0f;
		plan->alike_value[stage][2] = (float)(word & 0xff) / 255.0f;
		plan->alike_value[stage][3] = t->alpha_one ? 1.0f : (float)(word >> 24) / 255.0f;
	}
}

unsigned port_pixel_plan_alike(struct port_pixel_plan const *plan)
{
	return plan->alike;
}

/* whether a span of the draw side by side asks a triangle's planes for a
   cube map's or a dot-product read's level (port_lod_planes' NEEDS) */
int port_pixel_plan_points(struct port_pixel_plan const *plan)
{
	return plan->points || plan->cube_lods || plan->wide == 2;
}

/* a swizzled volume: each coordinate's bits from the texture's tables
   (port_wide_volume_of) */
static inline __attribute__((always_inline)) void port_wide_fetch_slices(struct port_plan_texture const *texture,
	struct port_plan_level const *const levels[], struct port_wide_places const *at, int point,
	uint32_t t[][4], unsigned lanes, int kind)
{
	DWORD bytes = port_wide_bytes(kind);
	unsigned lane;
	for (lane = 0; lane < lanes; lane++)
	{
		struct port_plan_level const *l = levels[lane];
		struct port_sampler const *s = &l->s;
		uint32_t const *x = texture->volume[0] + l->volume_at[0], *y = texture->volume[1] + l->volume_at[1];
		uint32_t const *z = texture->volume[2] + l->volume_at[2];
		DWORD x0 = x[at->x0[lane]], y0 = y[at->y0[lane]], z0 = z[at->z0[lane]], x1, y1, z1;
		if (point)
		{
			t[lane][0] = port_wide_word(s, kind, s->bits + (x0 | y0 | z0) * bytes);
			continue;
		}
		x1 = x[at->x1[lane]];
		y1 = y[at->y1[lane]];
		z1 = z[at->z1[lane]];
		port_wide_quad(t[lane], port_wide_word(s, kind, s->bits + (x0 | y0 | z0) * bytes),
			port_wide_word(s, kind, s->bits + (x1 | y0 | z0) * bytes), port_wide_word(s, kind, s->bits + (x0 | y1 | z0) * bytes),
			port_wide_word(s, kind, s->bits + (x1 | y1 | z0) * bytes));
		port_wide_quad(t[PORT_WIDE_MOST_LANES + lane], port_wide_word(s, kind, s->bits + (x0 | y0 | z1) * bytes),
			port_wide_word(s, kind, s->bits + (x1 | y0 | z1) * bytes), port_wide_word(s, kind, s->bits + (x0 | y1 | z1) * bytes),
			port_wide_word(s, kind, s->bits + (x1 | y1 | z1) * bytes));
	}
}

/* HOW: 1, each lane reads one texel; 2, every lane reads the same level */
#define PORT_WIDE_TAKES struct port_plan_level const *const levels[], struct port_wide_places const *at, int how, \
	struct port_wide_tile *tiles, uint32_t t[][4], unsigned lanes
#define PORT_WIDE_BLOCKS(name, kind) \
	static void port_wide_blocks_##name(PORT_WIDE_TAKES) \
	{ \
		if (how & 1) \
			port_wide_fetch_blocks(levels, at, 1, tiles, t, lanes, kind); \
		else \
			port_wide_fetch_blocks(levels, at, 0, tiles, t, lanes, kind); \
	}
#define PORT_WIDE_TEXELS(name, kind) \
	static void port_wide_rows_##name(PORT_WIDE_TAKES) \
	{ \
		(void)tiles; \
		if (how & 1) \
			port_wide_fetch_rows(levels, at, 1, t, lanes, kind); \
		else \
			port_wide_fetch_rows(levels, at, 0, t, lanes, kind); \
	} \
	static void port_wide_swizzled_##name(PORT_WIDE_TAKES) \
	{ \
		(void)tiles; \
		if (how & 1) \
			port_wide_fetch_swizzled(levels, at, 1, t, lanes, kind); \
		else \
			port_wide_fetch_swizzled(levels, at, 0, t, lanes, kind); \
	} \
	static void port_wide_slices_##name(struct port_plan_texture const *texture, \
		struct port_plan_level const *const levels[], struct port_wide_places const *at, int point, \
		uint32_t t[][4], unsigned lanes) \
	{ \
		if (point) \
			port_wide_fetch_slices(texture, levels, at, 1, t, lanes, kind); \
		else \
			port_wide_fetch_slices(texture, levels, at, 0, t, lanes, kind); \
	}
PORT_WIDE_BLOCKS(dxt1, PORT_TEXEL_DXT1)
PORT_WIDE_BLOCKS(dxt3, PORT_TEXEL_DXT3)
PORT_WIDE_BLOCKS(dxt5, PORT_TEXEL_DXT5)
PORT_WIDE_TEXELS(argb8888, PORT_TEXEL_ARGB8888)
PORT_WIDE_TEXELS(xrgb8888, PORT_TEXEL_XRGB8888)
PORT_WIDE_TEXELS(argb4444, PORT_TEXEL_ARGB4444)
PORT_WIDE_TEXELS(y8, PORT_TEXEL_Y8)
PORT_WIDE_TEXELS(ay8, PORT_TEXEL_AY8)
PORT_WIDE_TEXELS(a8, PORT_TEXEL_A8)
PORT_WIDE_TEXELS(a8y8, PORT_TEXEL_A8Y8)
PORT_WIDE_TEXELS(p8, PORT_TEXEL_P8)

#if PORT_WIDE_EIGHT
/* the readers for eight pixels, or none */
static port_wide_fetch port_wide8_fetch_of(int read, int kind);
static port_wide_fetch port_wideh_fetch_of(int read, int kind);
#endif

/* a level's reader of words, or none */
static port_wide_fetch port_wide_fetch_of(int read, int kind)
{
#if PORT_WIDE_EIGHT
	if (port_pixel_wide_lanes() == 8)
	{
		port_wide_fetch eight = (port_pixel_wide_halves() ? port_wideh_fetch_of : port_wide8_fetch_of)(read, kind);
		if (eight)
			return eight;
	}
#endif
	if (read == PORT_PLAN_READ_BLOCKS)
		return kind == PORT_TEXEL_DXT1 ? port_wide_blocks_dxt1 : kind == PORT_TEXEL_DXT3 ? port_wide_blocks_dxt3 :
			port_wide_blocks_dxt5;
	if (read != PORT_PLAN_READ_ROWS && read != PORT_PLAN_READ_SWIZZLED)
		return NULL;
	switch (kind)
	{
	case PORT_TEXEL_ARGB8888: return read == PORT_PLAN_READ_ROWS ? port_wide_rows_argb8888 : port_wide_swizzled_argb8888;
	case PORT_TEXEL_XRGB8888: return read == PORT_PLAN_READ_ROWS ? port_wide_rows_xrgb8888 : port_wide_swizzled_xrgb8888;
	case PORT_TEXEL_ARGB4444: return read == PORT_PLAN_READ_ROWS ? port_wide_rows_argb4444 : port_wide_swizzled_argb4444;
	case PORT_TEXEL_Y8: return read == PORT_PLAN_READ_ROWS ? port_wide_rows_y8 : port_wide_swizzled_y8;
	case PORT_TEXEL_AY8: return read == PORT_PLAN_READ_ROWS ? port_wide_rows_ay8 : port_wide_swizzled_ay8;
	case PORT_TEXEL_A8: return read == PORT_PLAN_READ_ROWS ? port_wide_rows_a8 : port_wide_swizzled_a8;
	case PORT_TEXEL_A8Y8: return read == PORT_PLAN_READ_ROWS ? port_wide_rows_a8y8 : port_wide_swizzled_a8y8;
	case PORT_TEXEL_P8: return read == PORT_PLAN_READ_ROWS ? port_wide_rows_p8 : port_wide_swizzled_p8;
	default: return NULL;
	}
}

/* a volume's levels, its tables of places and its reader (t->fetch_volume;
   none: it goes pixel by pixel): port_swizzle3 deals the bits of x, y and
   z in turn from the lowest, each dropping out when its bits run out, so
   a texel's place is three parts or'ed together, each coordinate's bits
   moved to its own places; the next whole number moved so is the last
   one plus 1 with every other place set, so that the carry crosses them */
static void port_wide_volume_of(struct port_plan_texture *t, struct port_sampler const *s, DWORD levels)
{
	unsigned used[3] = { 0, 0, 0 };
	DWORD level;
	t->fetch_volume = NULL;
	if (!s->on || !s->swizzled || !s->volume || !levels)
		return;
	for (level = 0; level < levels; level++)
	{
		struct port_plan_level *l = &t->level[level];
		uint32_t places[3] = { 0, 0, 0 };
		DWORD sizes[3], bits[3], bit, i;
		unsigned out = 0, k;
		port_plan_level_of(l, s, level);
		sizes[0] = l->s.width;
		sizes[1] = l->s.height;
		sizes[2] = l->s.depth;
		for (k = 0; k < 3; k++)
		{
			if (!sizes[k] || used[k] + sizes[k] > PORT_WIDE_VOLUME)
				return;
			bits[k] = port_size_bits(sizes[k]);
		}
		if (bits[0] + bits[1] + bits[2] > 30 || l->s.kind != s->kind)
			return;
		for (bit = 0; bit < bits[0] || bit < bits[1] || bit < bits[2]; bit++)
			for (k = 0; k < 3; k++)
				if (bit < bits[k])
					places[k] |= 1u << out++;
		for (k = 0; k < 3; k++)
		{
			uint32_t *table = t->volume[k] + used[k], next = 0;
			for (i = 0; i < sizes[k]; i++)
			{
				table[i] = next;
				next = ((next | ~places[k]) + 1) & places[k];
			}
			l->volume_at[k] = (unsigned short)used[k];
			used[k] += sizes[k];
		}
	}
	switch (s->kind)
	{
	case PORT_TEXEL_ARGB8888: t->fetch_volume = port_wide_slices_argb8888; break;
	case PORT_TEXEL_XRGB8888: t->fetch_volume = port_wide_slices_xrgb8888; break;
	case PORT_TEXEL_ARGB4444: t->fetch_volume = port_wide_slices_argb4444; break;
	case PORT_TEXEL_Y8: t->fetch_volume = port_wide_slices_y8; break;
	case PORT_TEXEL_AY8: t->fetch_volume = port_wide_slices_ay8; break;
	case PORT_TEXEL_A8: t->fetch_volume = port_wide_slices_a8; break;
	case PORT_TEXEL_A8Y8: t->fetch_volume = port_wide_slices_a8y8; break;
	case PORT_TEXEL_P8: t->fetch_volume = port_wide_slices_p8; break;
	default: break;
	}
}

static int port_wide_edges_of(struct port_plan_level const *l, int volume)
{
	DWORD all = ~(DWORD)0;
	if (l->s.address_u == 2 || (l->s.address_u == 1 && l->wrap_u == all) ||
		l->s.address_v == 2 || (l->s.address_v == 1 && l->wrap_v == all) ||
		(volume && (l->s.address_w == 2 || (l->s.address_w == 1 && l->wide_b[3] == -1))))
		return 4;
	return (l->s.address_u == 4 ? 1 : 0) | (l->s.address_v == 4 ? 2 : 0) | (volume && l->s.address_w == 4 ? 8 : 0);
}

/* how many of a texel's parts, from the red on, are the red (GREY, by its
   format) once a border with the word WORD may stand for a texel */
static int port_wide_grey_of(int grey, int borders, DWORD word)
{
	DWORD red = (word >> 16) & 0xff;
	if (borders && grey == 4 && word >> 24 != red)
		grey = 3;
	return borders && (word & 0xffffff) != red * 0x010101u ? 0 : grey;
}

/* the largest squared change a pixel at which port_stage_lod's test of a
   stage's NUMBERS surely finds it not minified (with a bias B, half the
   logarithm of the square plus B above 0), with room for the logarithm's
   own error; 0 when no change is sure */
static float port_plan_near_most(float const numbers[8])
{
	if (numbers[6] > 0.5f || !(numbers[2] > -16.0f && numbers[2] < 16.0f))
		return 0.0f;
	return numbers[2] == 0.0f ? 0.998f : 0.99f * powf(2.0f, -2.0f * numbers[2]);
}

/* a band's next draw compares each block it reads again */
static void port_wide_band_begin(struct port_pixel_plan const *plan, unsigned band)
{
	DWORD u;
	if (plan->wide)
		for (u = 0; u < plan->used_count; u++)
			port_wide_tiles[band][plan->used[u]][0].level = port_wide_tiles[band][plan->used[u]][1].level = NULL;
}

static int port_wide_own(struct port_plan_texture const *t)
{
	return t->parts & ~(t->alpha_one ? 8 : 0) & ~(t->grey == 4 ? 14 : t->grey == 3 ? 6 : 0);
}

/* whether the lanes may read the stage's depth map side by side, and the
   masks of its places */
static int port_wide_shadow_of(struct port_plan_texture *t, struct port_sampler const *s)
{
	int side;
	/* a map in rows, its coordinates in texels, as the game makes them */
	if (!s->linear || s->cube || s->bytes != 4 || s->width < 2 || s->height < 2 || s->width > 0x10000 ||
		s->height > 0x10000 || s->shadow_function == PORT_SHADOW_RAW)
		return 0;
	for (side = 0; side < 2; side++)
	{
		DWORD mode = side ? s->address_v : s->address_u, size = side ? s->height : s->width;
		if (mode == 2 || (mode == 1 && (size & (size - 1))))
			return 0;
		t->shadow_wrap[side] = mode == 1 ? (int)size - 1 : -1;
	}
	return 1;
}

/* whether a draw's spans may go this way, and what they read, once a draw
   (port_plan_begin_in's last step): plan->wide 1 when its texture stages
   all go through the words, 3 when they do and some are dot products
   (their levels of detail come after the texels they read), 2 when the
   stages go pixel by pixel and the rest side by side, 0 never;
   plan->wide_reads the inputs they need */
static void port_plan_wide_of(struct port_pixel_plan *plan, struct port_pixel_state const *state)
{
	DWORD u, i;
	int k, part, dots = 0;
	unsigned reads = 0;
	plan->wide = 0;
	if (!port_pixel_wide_mode() || !port_wide_exact || !plan->spans || !plan->span_lods || !plan->nearest ||
		(_mm_getcsr() & 0x6000) || plan->check || plan->code_check || port_plan_wrap_value != 1)
		return;
	plan->wide = 1;
	plan->points = 0;
	plan->wide_zero = 0xfu << PORT_REG_T0;
	for (u = 0; u < PORT_TEXTURE_STAGES; u++)
		plan->textures[u].fed = 0;
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD stage = plan->used[u], mode = state->texture_modes[stage], level, face;
		struct port_plan_texture *t = &plan->textures[stage];
		struct port_sampler const *s = &state->samplers[stage];
		DWORD levels = s->mip_levels < PORT_SAMPLER_LEVELS ? s->mip_levels : PORT_SAMPLER_LEVELS;
		int borders = s->address_u == 4 || s->address_v == 4 || (mode == 2 && s->address_w == 4);
		if (mode != 1 || s->kind == PORT_TEXEL_DEPTH24)
			reads |= PORT_WIDE_READS_R << stage;
		/* a dot-product stage reads the texel of a stage before it (two for
		   mode 11, which takes stage 3's vector too) */
		/* (mode 6 likewise, and its reads go pixel by pixel: a draw of the
		   water's has a stage no word reader takes anyway, the pairs) */
		if (mode == 6)
			plan->wide = 2;
		else if (mode > 4)
		{
			dots = 1;
			plan->textures[state->input_textures[stage]].fed |= state->dot_mappings[stage] < 4 ? 7 : 15;
			if (mode == 11)
			{
				plan->textures[state->input_textures[3]].fed |= state->dot_mappings[3] < 4 ? 7 : 15;
				reads |= PORT_WIDE_READS_R << 3;
			}
		}
		t->near_most = port_plan_near_most(t->numbers);
		/* (several reads from a texel a pixel on, whatever the bias) */
		if (t->most > 1 && t->near_most > 0.998f)
			t->near_most = 0.998f;
		/* (a dot product alone reads no texel, so it needs no level, and
		   sets no register: it stays 0) */
		if (mode == 17)
		{
			t->any_level = 1;
			continue;
		}
		plan->wide_zero &= ~(1u << (PORT_REG_T0 + stage));
		if (mode == 4)
			continue;
		t->fetch = NULL;
		t->fetch_volume = NULL;
		t->shadow = 0;
		t->flat = 0;
		t->together = t->most > 1 && port_pixel_spread_together();
		t->parts = t->held = 15;
		t->edges = 0;
		t->any_level = port_level_free(s) && t->most < 2;
		if (mode > 4 && s->on && !t->any_level)
			plan->points = 1;
		if (!s->on)
		{
			/* a stage that is off: its register stays 0 */
			plan->wide_zero |= 1u << (PORT_REG_T0 + stage);
			continue;
		}
		t->alpha_one = (s->kind == PORT_TEXEL_XRGB8888 || s->kind == PORT_TEXEL_Y8) && !borders;
		t->grey = port_wide_grey_of(s->kind == PORT_TEXEL_Y8 || s->kind == PORT_TEXEL_A8Y8 || s->kind == PORT_TEXEL_A8 ? 3 :
			s->kind == PORT_TEXEL_AY8 ? 4 : 0, borders, s->border);
		/* (its alpha, or the part that is its alpha, is looked at whatever
		   the program reads) */
		if (plan->kill >> stage & 1)
			t->fed |= t->grey == 4 ? 1 : 8;
		if ((mode == 1 || mode == 9) && t->fast)
		{
			t->fetch = port_wide_fetch_of(t->level[0].read, t->level[0].s.kind);
			for (level = 0; level < levels; level++)
				t->edges |= port_wide_edges_of(&t->level[level], 0);
			for (level = 1; level < levels; level++)
				if (t->level[level].read != t->level[0].read)
					t->fetch = NULL;
		}
		else if ((mode == 3 || mode == 11 || mode == 12) && t->cube_fast)
		{
			t->fetch = port_wide_fetch_of(t->faces[0][0].read, t->faces[0][0].s.kind);
			for (face = 0; face < 6; face++)
				for (level = 0; level < levels; level++)
				{
					t->edges |= port_wide_edges_of(&t->faces[face][level], 0);
					if (t->faces[face][level].read != t->faces[0][0].read)
						t->fetch = NULL;
				}
		}
		else if ((mode == 1 || mode == 2) && s->kind == PORT_TEXEL_DEPTH24)
		{
			t->shadow = port_wide_shadow_of(t, s);
			/* (the answer is one number, but past an edge with a border it
			   is the border's: often black with an alpha of 1) */
			if (t->shadow)
				t->grey = port_wide_grey_of(4, borders, s->border);
		}
		else if (mode == 2)
		{
			port_wide_volume_of(t, s, levels);
			for (level = 0; level < levels; level++)
				t->edges |= port_wide_edges_of(&t->level[level], 1);
		}
		t->rows_words = (mode != 1 && mode != 9) || t->level[0].read != PORT_PLAN_READ_ROWS || (t->edges & 4) ? 0 :
			s->kind == PORT_TEXEL_ARGB8888 ? 1 : s->kind == PORT_TEXEL_XRGB8888 ? 2 : 0;
		t->own = port_wide_own(t);
		if (t->fetch && !t->edges)
		{
			int read = mode == 1 || mode == 9 ? t->level[0].read : t->faces[0][0].read;
			if (read == PORT_PLAN_READ_BLOCKS)
				t->flat = 1;
			else if (read == PORT_PLAN_READ_SWIZZLED && (s->kind == PORT_TEXEL_ARGB8888 || s->kind == PORT_TEXEL_XRGB8888 ||
				s->kind == PORT_TEXEL_Y8 || (s->kind == PORT_TEXEL_P8 && s->palette)))
				t->flat = 2;
			else if (t->rows_words)
				t->flat = 3;
		}
		if (!t->fetch && !t->fetch_volume && !t->shadow)
			plan->wide = 2;
	}
	for (u = 0; u < PORT_TEXTURE_STAGES; u++)
	{
		struct port_plan_texture *t = &plan->textures[u];
		t->like = 0;
		if (state->texture_modes[u] == 1 && !t->any_level)
			for (i = 0; i < u && !t->like; i++)
				if (state->texture_modes[i] == 1 && !plan->textures[i].any_level && plan->textures[i].most == t->most &&
					memcmp(plan->textures[i].numbers, t->numbers, sizeof(t->numbers)) == 0)
					t->like = (int)i + 1;
	}
	if (plan->wide == 2)
		reads |= 0xfu * PORT_WIDE_READS_R;
	else if (dots)
		plan->wide = 3;
	/* the two colours: whether the program reads either */
	{
		unsigned slots = 0;
		for (i = 0; i < plan->count; i++)
			for (k = 0; k < 4; k++)
				for (part = 0; part < 4; part++)
				{
					unsigned slot = plan->stages[i].span[k][part].slot;
					if (slot < 16)
						slots |= 1u << slot;
				}
		for (k = 0; k < 6; k++)
			if (plan->final[k].kind == PORT_PLAN_FINAL_SLOT)
				slots |= plan->final[k].slot < 16 ? 1u << plan->final[k].slot : 0;
		if (plan->g_slot < 16)
			slots |= 1u << plan->g_slot;
		if (plan->needs_sum)
			slots |= 1u << PORT_REG_V1;
		if (slots & (1u << PORT_REG_V0))
			reads |= PORT_WIDE_READS_V0;
		if (slots & (1u << PORT_REG_V1))
			reads |= PORT_WIDE_READS_V1;
	}
	plan->wide_reads = reads;
}

/* ---- the combiners as machine code for eight pixels ----

   The code above (for four pixels) takes the combiners' steps one after
   the other, each part loaded, worked on and stored again. For eight
   pixels the draw's program is first put down as values, each a sum, a
   product or a bound of two others (port_mix_...), and the code is
   written from those:

   - a value two parts or two stages ask for is worked out once, and one
     nothing reads (a stage's alpha no later stage takes) never;
   - each value carries the range its steps leave it in, so a bound it
     cannot pass is left out: a texture's parts, the two colours and the
     fog are 0 to 1 as they come, a product of such stays there, and
     every stage's result was bounded when it was made. (A value that is
     not a number passes through a bound as it does through none.)
   - a product with 1 and a sum with 0 are left out, a step on two known
     numbers is taken here once, and a sign is carried to the next sum,
     which becomes a difference;
   - the values stay in the eight registers as long as they are read
     soon; one that must give way is kept beside the span's registers.

   Each step left out gives back the bits it was given, but for the sign
   of a zero, and the sign and payload of a value that is not a number:
   no later step (sums, products, bounds, the alpha's test, the blend, the
   conversion to a byte) tells either apart. A product with 0 is kept,
   since the other factor may be infinite or no number.

   Which parts of each texture's register the code reads is left in the
   texture's PARTS, so the reads weigh no others. */

#if PORT_CODE_HOST && PORT_WIDE_EIGHT

enum
{
	PORT_MIX_NUMBER, PORT_MIX_INPUT, PORT_MIX_ADD, PORT_MIX_SUB, PORT_MIX_MUL, PORT_MIX_LEAST, PORT_MIX_MOST,
	PORT_MIX_BIT, PORT_MIX_PICK
};

#define PORT_MIX_VALUES 700
#define PORT_MIX_TABLE 1024
#define PORT_MIX_NEVER 0x7fffffff
#define PORT_MIX_NUMBERS 60

/* one value: how it is made from others (their places in the list; a
   bound's first is the bound), its range, and while the code is written
   the register it is in (-1: none), its place in memory (-1: none; a
   number's in the region's numbers, an input's among the span's
   registers, another's among the kept ones) and the step that reads it
   next */
struct port_mix_value
{
	unsigned char op, need, seen;
	signed char held;
	short a, b, c, home;
	float number, low, high;
	int next;
};

struct port_mix_step
{
	short value, part;     /* the value to make, or (part 0 to 3) the colour's part to store */
	int after[3];          /* the step that reads each operand after this one */
};

struct port_mix
{
	struct port_code code;
	struct port_mix_value v[PORT_MIX_VALUES];
	short table[PORT_MIX_TABLE];
	struct port_mix_step steps[PORT_MIX_VALUES + 4];
	int count, step_count, failed, now, numbers;
	int twice;                               /* the code is for four lanes, in SSE4.1's steps, and runs twice */
	unsigned long long kept;                 /* a bit a kept value's place that is taken */
	short in[8];                             /* the value in each register, -1 none */
	float (*pool)[PORT_WIDE_MOST_LANES];     /* the region's numbers, each in eight lanes */
};

/* a value given as twice its place in the list, plus 1 when it is taken
   with its sign turned (never a number: that is turned itself) */
static int port_mix_value_of(struct port_mix *m, int op, int a, int b, int c, float number, float low, float high)
{
	struct port_mix_value *v;
	uint32_t bits;
	unsigned at;
	memcpy(&bits, &number, sizeof(bits));
	at = (((unsigned)a * 131u + (unsigned)b) * 31u + (unsigned)c * 7u + (unsigned)op + (bits >> 13) + bits) %
		PORT_MIX_TABLE;
	for (; m->table[at]; at = (at + 1) % PORT_MIX_TABLE)
	{
		v = &m->v[m->table[at] - 1];
		if (v->op == op && v->a == a && v->b == b && v->c == c && memcmp(&v->number, &number, sizeof(number)) == 0)
			return 2 * (m->table[at] - 1);
	}
	if (m->count == PORT_MIX_VALUES)
	{
		m->failed = 1;
		return 0;
	}
	v = &m->v[m->count];
	v->op = (unsigned char)op;
	v->a = (short)a;
	v->b = (short)b;
	v->c = (short)c;
	v->number = number;
	v->low = low;
	v->high = high;
	v->seen = 0;
	v->held = -1;
	v->home = -1;
	v->next = PORT_MIX_NEVER;
	v->need = 0;
	if (op >= PORT_MIX_ADD)
	{
		unsigned x = m->v[a].need, y = m->v[b].need;
		v->need = (unsigned char)(x == y ? x + 1 : x > y ? x : y);
	}
	m->table[at] = (short)++m->count;
	return 2 * (m->count - 1);
}

static int port_mix_number(struct port_mix *m, float number)
{
	if (number == 0.0f)
		number = 0.0f;   /* (never -0) */
	return port_mix_value_of(m, PORT_MIX_NUMBER, 0, 0, 0, number, number, number);
}

static int port_mix_turned(struct port_mix *m, int x)
{
	return m->v[x >> 1].op == PORT_MIX_NUMBER ? port_mix_number(m, -m->v[x >> 1].number) : x ^ 1;
}

/* the value with its sign in it */
static int port_mix_whole(struct port_mix *m, int x)
{
	struct port_mix_value const *v = &m->v[x >> 1];
	if (!(x & 1))
		return x;
	if (v->op == PORT_MIX_SUB)
		return port_mix_value_of(m, PORT_MIX_SUB, v->b, v->a, 0, 0.0f, -v->high, -v->low);
	if (v->op == PORT_MIX_ADD && m->v[v->b].op == PORT_MIX_NUMBER)
		return port_mix_value_of(m, PORT_MIX_SUB, port_mix_number(m, -m->v[v->b].number) >> 1, v->a, 0, 0.0f, -v->high,
			-v->low);
	return port_mix_value_of(m, PORT_MIX_SUB, 0, x >> 1, 0, 0.0f, -v->high, -v->low);
}

static int port_mix_add(struct port_mix *m, int x, int y)
{
	struct port_mix_value const *a, *b;
	if (m->v[x >> 1].op == PORT_MIX_NUMBER || (m->v[y >> 1].op != PORT_MIX_NUMBER && (x >> 1) > (y >> 1)))
	{
		int t = x;
		x = y;
		y = t;
	}
	a = &m->v[x >> 1];
	b = &m->v[y >> 1];
	if (b->op == PORT_MIX_NUMBER)
	{
		float n = b->number;
		if (a->op == PORT_MIX_NUMBER)
			return port_mix_number(m, a->number + n);
		if (n == 0.0f)
			return x;
		if (x & 1)
			n = -n;
		return port_mix_value_of(m, PORT_MIX_ADD, x >> 1, port_mix_number(m, n) >> 1, 0, 0.0f, a->low + n, a->high + n) |
			(x & 1);
	}
	if ((x ^ y) & 1)
	{
		if (x & 1)
		{
			struct port_mix_value const *t = a;
			int k = x;
			a = b;
			b = t;
			x = y;
			y = k;
		}
		return port_mix_value_of(m, PORT_MIX_SUB, x >> 1, y >> 1, 0, 0.0f, a->low - b->high, a->high - b->low);
	}
	return port_mix_value_of(m, PORT_MIX_ADD, x >> 1, y >> 1, 0, 0.0f, a->low + b->low, a->high + b->high) | (x & 1);
}

static int port_mix_multiply(struct port_mix *m, int x, int y)
{
	struct port_mix_value const *a, *b;
	float p[4], low, high;
	int k, turn;
	if (m->v[x >> 1].op == PORT_MIX_NUMBER || (m->v[y >> 1].op != PORT_MIX_NUMBER && (x >> 1) > (y >> 1)))
	{
		int t = x;
		x = y;
		y = t;
	}
	a = &m->v[x >> 1];
	b = &m->v[y >> 1];
	turn = (x ^ y) & 1;
	if (b->op == PORT_MIX_NUMBER)
	{
		if (a->op == PORT_MIX_NUMBER)
			return port_mix_number(m, a->number * b->number);
		if (b->number < 0.0f)
		{
			turn ^= 1;
			y = port_mix_number(m, -b->number);
			b = &m->v[y >> 1];
		}
		if (b->number == 1.0f)
			return (x & ~1) | turn;
	}
	p[0] = a->low * b->low;
	p[1] = a->low * b->high;
	p[2] = a->high * b->low;
	p[3] = a->high * b->high;
	low = high = p[0];
	for (k = 1; k < 4; k++)
	{
		low = p[k] < low ? p[k] : low;
		high = p[k] > high ? p[k] : high;
	}
	return port_mix_value_of(m, PORT_MIX_MUL, x >> 1, y >> 1, 0, 0.0f, low, high) | turn;
}

/* port_vclamp(x, low, high): the high bound, then the low one */
static int port_mix_clamp(struct port_mix *m, int x, float low, float high)
{
	struct port_mix_value const *v;
	x = port_mix_whole(m, x);
	v = &m->v[x >> 1];
	if (v->op == PORT_MIX_NUMBER)
	{
		float n = v->number;
		n = high < n ? high : n;
		return port_mix_number(m, low > n ? low : n);
	}
	if (v->high > high)
	{
		x = port_mix_value_of(m, PORT_MIX_LEAST, port_mix_number(m, high) >> 1, x >> 1, 0, 0.0f,
			v->low < high ? v->low : high, high);
		v = &m->v[x >> 1];
	}
	if (v->low < low)
		x = port_mix_value_of(m, PORT_MIX_MOST, port_mix_number(m, low) >> 1, x >> 1, 0, 0.0f, low,
			v->high > low ? v->high : low);
	return x;
}

/* 1 - x */
static int port_mix_rest(struct port_mix *m, int x)
{
	return port_mix_add(m, port_mix_turned(m, x), port_mix_number(m, 1.0f));
}

/* the draw's program while it is put down: the values in the span's
   sixteen registers */
struct port_mix_program
{
	struct port_mix *m;
	struct port_pixel_plan const *plan;
	int s[16][4];
};

static int port_mix_slot(struct port_mix_program *p, unsigned slot, unsigned part)
{
	return slot < 16 ? p->s[slot][part] : port_mix_number(p->m, p->plan->constants[slot][part]);
}

/* port_span_input's part */
static int port_mix_input(struct port_mix_program *p, struct port_plan_stage const *st, int k, int part)
{
	struct port_mix *m = p->m;
	struct port_span_part sp;
	int x;
	if (st->known[k])
		return port_mix_number(m, st->span_known[k][part][0]);
	sp = st->span[k][part];
	x = port_mix_slot(p, sp.slot, sp.part);
	if (sp.clamp)
		x = port_mix_clamp(m, x, 0.0f, 1.0f);
	if (sp.negate)
		x = port_mix_turned(m, x);
	x = port_mix_multiply(m, x, port_mix_number(m, st->span_factor[k][part][0]));
	return port_mix_add(m, x, port_mix_number(m, st->span_bias[k][part][0]));
}

/* port_span_input twice and port_span_product */
static void port_mix_product(struct port_mix_program *p, struct port_plan_stage const *st, int k, int dot, int out[4])
{
	int part;
	for (part = 0; part < 4; part++)
		out[part] = port_mix_multiply(p->m, port_mix_input(p, st, k, part), port_mix_input(p, st, k + 1, part));
	if (dot)
		out[0] = out[1] = out[2] = port_mix_add(p->m, port_mix_add(p->m, out[0], out[1]), out[2]);
}

static int port_mix_scale(struct port_mix *m, struct port_plan_stage const *st, int part, int x)
{
	x = port_mix_add(m, x, port_mix_number(m, -st->span_scale_bias[part][0]));
	x = port_mix_multiply(m, x, port_mix_number(m, st->span_scale_factor[part][0]));
	return port_mix_clamp(m, x, -1.0f, 1.0f);
}

/* port_span_stage_run's steps; 0 for a stage left to port_span_combine
   (port_code_stage's rule) */
static int port_mix_stage(struct port_mix_program *p, struct port_plan_stage const *st)
{
	struct port_mix *m = p->m;
	int ab[4] = { 0 }, cd[4] = { 0 }, sum[4] = { 0 }, part, w;
	if (st->need_sum && (!st->need_ab || !st->need_cd))
		return 0;
	for (w = 0; w < st->writes; w++)
	{
		unsigned source = st->write[w].source;
		if (st->write[w].slot >= 16 ||
			((source == PORT_PLAN_AB || source == PORT_PLAN_AB_BLUE) && !st->need_ab) ||
			((source == PORT_PLAN_CD || source == PORT_PLAN_CD_BLUE) && !st->need_cd) ||
			(source == PORT_PLAN_SUM && !st->need_sum))
			return 0;
	}
	for (w = 0; w < 4; w++)
		for (part = 0; part < 4; part++)
			if (!st->known[w] && st->span[w][part].slot >= PORT_PLAN_SLOTS)
				return 0;
	if (st->need_ab)
	{
		if (st->ab_known)
			for (part = 0; part < 4; part++)
				ab[part] = port_mix_number(m, st->span_ab[part][0]);
		else
			port_mix_product(p, st, 0, st->ab_dot, ab);
	}
	if (st->need_cd)
	{
		if (st->cd_known)
			for (part = 0; part < 4; part++)
				cd[part] = port_mix_number(m, st->span_cd[part][0]);
		else
			port_mix_product(p, st, 2, st->cd_dot, cd);
	}
	if (st->need_sum)
	{
		int choose = 0;
		if (st->muxes)
		{
			/* R0's alpha as the stage found it, times 255, rounded by
			   adding 2^23 and taking it off again; then the bit that
			   chooses */
			choose = port_mix_multiply(m, port_mix_clamp(m, p->s[PORT_REG_R0][3], 0.0f, 1.0f), port_mix_number(m, 255.0f));
			choose = port_mix_add(m, choose, port_mix_number(m, 8388608.0f));
			choose = port_mix_whole(m, port_mix_add(m, choose, port_mix_number(m, -8388608.0f)));
		}
		for (part = 0; part < 4; part++)
		{
			if (!st->mux[part])
				sum[part] = port_mix_add(m, ab[part], cd[part]);
			else if (m->v[choose >> 1].op == PORT_MIX_NUMBER)
				sum[part] = ((unsigned)(int)m->v[choose >> 1].number & (p->plan->mux_msb ? 0x80 : 1)) ? cd[part] : ab[part];
			else
			{
				uint32_t bit = p->plan->mux_msb ? 0x80 : 1;
				float number;
				int mask, x = port_mix_whole(m, ab[part]), y = port_mix_whole(m, cd[part]);
				struct port_mix_value const *a = &m->v[x >> 1], *b = &m->v[y >> 1];
				memcpy(&number, &bit, sizeof(number));
				mask = port_mix_value_of(m, PORT_MIX_BIT, choose >> 1,
					port_mix_value_of(m, PORT_MIX_NUMBER, 0, 0, 0, number, number, number) >> 1, 0, 0.0f, 0.0f, 0.0f);
				sum[part] = x == y ? x : port_mix_value_of(m, PORT_MIX_PICK, mask >> 1, x >> 1, y >> 1, 0.0f,
					a->low < b->low ? a->low : b->low, a->high > b->high ? a->high : b->high);
			}
			sum[part] = port_mix_scale(m, st, part, sum[part]);
		}
	}
	for (part = 0; part < 4; part++)
	{
		if (st->need_ab && st->keep_ab)
			ab[part] = port_mix_scale(m, st, part, ab[part]);
		if (st->need_cd && st->keep_cd)
			cd[part] = port_mix_scale(m, st, part, cd[part]);
	}
	for (w = 0; w < st->writes; w++)
	{
		struct port_plan_write const *write = &st->write[w];
		for (part = 0; part < 4; part++)
		{
			if (!write->lanes[part])
				continue;
			switch (write->source)
			{
			case PORT_PLAN_AB: p->s[write->slot][part] = ab[part]; break;
			case PORT_PLAN_CD: p->s[write->slot][part] = cd[part]; break;
			case PORT_PLAN_SUM: p->s[write->slot][part] = sum[part]; break;
			case PORT_PLAN_AB_BLUE: p->s[write->slot][part] = ab[2]; break;
			default: p->s[write->slot][part] = cd[2]; break;
			}
		}
	}
	return 1;
}

/* port_span_final_input's part */
static int port_mix_final_input(struct port_mix_program *p, int k, int part, int sum, int ef)
{
	struct port_mix *m = p->m;
	struct port_plan_final_input in = p->plan->final[k];
	int x;
	if (p->plan->final_known[k])
		return port_mix_number(m, p->plan->span_final[k][part][0]);
	x = in.kind == PORT_PLAN_FINAL_SUM ? sum : in.kind == PORT_PLAN_FINAL_EF ? ef : in.kind == PORT_PLAN_FINAL_ZERO ? 0 :
		port_mix_slot(p, in.slot, in.alpha ? 3 : (unsigned)part);
	x = port_mix_clamp(m, x, 0.0f, 1.0f);
	return in.invert ? port_mix_rest(m, x) : x;
}

/* port_span_combine's final combiner */
static int port_mix_final(struct port_mix_program *p, int out[4])
{
	struct port_pixel_plan const *plan = p->plan;
	struct port_mix *m = p->m;
	int part, x;
	if (plan->g_slot >= PORT_PLAN_SLOTS || plan->g_lane > 3)
		return 0;
	for (part = 0; part < 6; part++)
		if (!plan->final_known[part] && plan->final[part].kind == PORT_PLAN_FINAL_SLOT &&
			plan->final[part].slot >= PORT_PLAN_SLOTS)
			return 0;
	for (part = 0; part < 3; part++)
	{
		int sum = 0, ef = 0;
		if (plan->needs_ef)
			ef = port_mix_multiply(m, port_mix_final_input(p, 0, part, 0, 0), port_mix_final_input(p, 1, part, 0, 0));
		if (plan->needs_sum)
		{
			int v1 = port_mix_clamp(m, p->s[PORT_REG_V1][part], 0.0f, 1.0f);
			int r0 = port_mix_clamp(m, p->s[PORT_REG_R0][part], 0.0f, 1.0f);
			if (plan->v1_invert)
				v1 = port_mix_rest(m, v1);
			if (plan->r0_invert)
				r0 = port_mix_rest(m, r0);
			sum = port_mix_add(m, v1, r0);
			if (plan->sum_clamp)
				sum = port_mix_clamp(m, sum, 0.0f, 1.0f);
		}
		x = port_mix_final_input(p, 5, part, sum, ef);
		if (plan->abc_known)
			x = port_mix_add(m, x, port_mix_number(m, plan->span_abc[part][0]));
		else
		{
			int a = port_mix_final_input(p, 2, part, sum, ef), b = port_mix_final_input(p, 3, part, sum, ef);
			int c = port_mix_final_input(p, 4, part, sum, ef);
			x = port_mix_add(m, x, port_mix_add(m, port_mix_multiply(m, a, b),
				port_mix_multiply(m, port_mix_rest(m, a), c)));
		}
		out[part] = port_mix_clamp(m, x, 0.0f, 1.0f);
	}
	x = port_mix_clamp(m, port_mix_slot(p, plan->g_slot, plan->g_lane), 0.0f, 1.0f);
	if (plan->g_invert)
		x = port_mix_rest(m, x);
	out[3] = port_mix_clamp(m, x, 0.0f, 1.0f);
	return 1;
}

/* the values an output needs, each after those it is made from, the one
   that needs more registers first */
static void port_mix_order(struct port_mix *m, int at)
{
	struct port_mix_value *v = &m->v[at];
	int first = v->a, second = v->b;
	if (v->seen || v->op < PORT_MIX_ADD)
		return;
	v->seen = 1;
	if (m->v[second].need > m->v[first].need)
	{
		first = v->b;
		second = v->a;
	}
	port_mix_order(m, first);
	port_mix_order(m, second);
	if (v->op == PORT_MIX_PICK)
		port_mix_order(m, v->c);
	m->steps[m->step_count].value = (short)at;
	m->steps[m->step_count++].part = -1;
}

/* a step's operands */
static int port_mix_operands(struct port_mix const *m, struct port_mix_step const *step, int of[3])
{
	struct port_mix_value const *v = &m->v[step->value];
	if (step->part >= 0)
	{
		of[0] = step->value;
		return 1;
	}
	of[0] = v->a;
	of[1] = v->b;
	of[2] = v->c;
	return v->op == PORT_MIX_BIT || v->op == PORT_MIX_PICK ? 3 : 2;
}

/* an AVX operation on eight lanes: its prefix (PREFIX 0 none, 1 66, 2 f3;
   FIRST the register of its first operand, or -1), then the operation,
   then the other operand: register or place in memory (the numbers at
   their own address, the rest from eax, the span's registers). TWICE: the
   same on four lanes, whose first operand is the register it goes into */
static void port_mix_put(struct port_mix *m, unsigned op, unsigned prefix, int first)
{
	if (m->twice)
	{
		if (prefix)
			port_code_byte(&m->code, prefix == 1 ? 0x66 : 0xf3);
		port_code_byte(&m->code, 0x0f);
		port_code_byte(&m->code, op);
		return;
	}
	port_code_byte(&m->code, 0xc5);
	port_code_byte(&m->code, 0x84 | ((~(unsigned)(first < 0 ? 0 : first) & 15u) << 3) | prefix);
	port_code_byte(&m->code, op);
}

static void port_mix_place(struct port_mix *m, int into, int at)
{
	struct port_mix_value const *v = &m->v[at];
	unsigned r = (unsigned)into << 3;
	if (v->held >= 0)
		port_code_byte(&m->code, 0xc0 | r | (unsigned)v->held);
	else if (v->op == PORT_MIX_NUMBER)
	{
		/* (from ecx, the numbers' place, so that the code reads the same
		   wherever it lies) */
		port_code_byte(&m->code, 0x81 | r);
		port_code_word(&m->code, (uint32_t)((size_t)v->home * sizeof(m->pool[0])));
	}
	else
	{
		port_code_byte(&m->code, 0x80 | r);
		port_code_word(&m->code, (uint32_t)(v->op == PORT_MIX_INPUT ? (size_t)v->home * sizeof(m->pool[0]) :
			offsetof(struct port_wide_register, kept) + (size_t)v->home * sizeof(m->pool[0])));
	}
}

/* a register for a new value, none of KEEP's: an empty one, else the one
   whose value is read last (one that has a place in memory before one
   that must be stored first) */
static int port_mix_register(struct port_mix *m, unsigned keep)
{
	int r, best = -1, far = -1;
	struct port_mix_value *v;
	for (r = 0; r < 8; r++)
		if (m->in[r] < 0 && !(keep & (1u << r)))
			return r;
	for (r = 0; r < 8; r++)
	{
		int away;
		if (keep & (1u << r))
			continue;
		v = &m->v[m->in[r]];
		away = v->next - m->now;
		if (v->home >= 0)
			away *= 3;
		if (away > far)
		{
			far = away;
			best = r;
		}
	}
	v = &m->v[m->in[best]];
	if (v->home < 0)
	{
		int place = 0;
		while (place < PORT_WIDE_KEPT && (m->kept & (1ull << place)))
			place++;
		if (place == PORT_WIDE_KEPT)
		{
			m->failed = 1;
			place = 0;
		}
		m->kept |= 1ull << place;
		/* vmovaps [eax + place], best */
		port_mix_put(m, 0x29, 0, -1);
		v->held = -1;
		v->home = (short)place;
		port_mix_place(m, best, m->in[best]);
	}
	v->held = -1;
	m->in[best] = -1;
	return best;
}

/* the value into a register, if it is in none */
static int port_mix_load(struct port_mix *m, int at, unsigned keep)
{
	struct port_mix_value *v = &m->v[at];
	int r = v->held;
	if (r >= 0)
		return r;
	r = port_mix_register(m, keep);
	if (at == 0)
	{
		/* 0: vxorps r, r, r */
		port_mix_put(m, 0x57, 0, r);
		port_code_byte(&m->code, 0xc0 | ((unsigned)r << 3) | (unsigned)r);
	}
	else
	{
		port_mix_put(m, 0x28, 0, -1);
		port_mix_place(m, r, at);
	}
	v->held = (signed char)r;
	m->in[r] = (short)at;
	return r;
}

static unsigned port_mix_held(struct port_mix const *m, int at)
{
	return m->v[at].held >= 0 ? 1u << m->v[at].held : 0;
}

/* the steps' code */
static void port_mix_write(struct port_mix *m)
{
	int i, k;
	for (i = 0; i < m->step_count && !m->failed; i++)
	{
		struct port_mix_step const *step = &m->steps[i];
		struct port_mix_value *v = &m->v[step->value];
		int of[3], operands = port_mix_operands(m, step, of), first, into;
		m->now = i;
		if (step->part >= 0)
		{
			/* vmovaps [edx + 32 * part], first */
			first = port_mix_load(m, of[0], 0);
			port_mix_put(m, 0x29, 0, -1);
			port_code_byte(&m->code, 0x42 | ((unsigned)first << 3));
			port_code_byte(&m->code, 32u * (unsigned)step->part);
		}
		else if (v->op == PORT_MIX_BIT)
		{
			/* all ones where the bit is clear: vcvttps2dq, vpand, vpcmpeqd */
			into = port_mix_register(m, port_mix_held(m, of[0]) | port_mix_held(m, of[1]) | port_mix_held(m, of[2]));
			port_mix_put(m, 0x5b, 2, -1);
			port_mix_place(m, into, of[0]);
			port_mix_put(m, 0xdb, 1, into);
			port_mix_place(m, into, of[1]);
			port_mix_put(m, 0x76, 1, into);
			port_mix_place(m, into, of[2]);
			v->held = (signed char)into;
			m->in[into] = step->value;
		}
		else if (v->op == PORT_MIX_PICK)
		{
			/* vblendvps into, CD, AB, the mask */
			unsigned keep = port_mix_held(m, of[0]) | port_mix_held(m, of[1]) | port_mix_held(m, of[2]);
			int mask = port_mix_load(m, of[0], keep), other;
			keep |= 1u << mask;
			other = port_mix_load(m, of[2], keep);
			keep |= 1u << other;
			into = port_mix_register(m, keep);
			if (m->twice)
			{
				/* (the mask is all ones or 0, PORT_MIX_BIT's: its part of AB,
				   and CD's where it is clear) */
				int rest = port_mix_register(m, keep | 1u << into);
				unsigned const to = (unsigned)into << 3, by = (unsigned)rest << 3;
				port_mix_put(m, 0x28, 0, -1);
				port_code_byte(&m->code, 0xc0 | to | (unsigned)mask);
				port_mix_put(m, 0x28, 0, -1);
				port_code_byte(&m->code, 0xc0 | by | (unsigned)into);
				port_mix_put(m, 0x55, 0, -1);
				port_code_byte(&m->code, 0xc0 | by | (unsigned)other);
				port_mix_put(m, 0x54, 0, -1);
				port_mix_place(m, into, of[1]);
				port_mix_put(m, 0x56, 0, -1);
				port_code_byte(&m->code, 0xc0 | to | (unsigned)rest);
			}
			else
			{
				port_code_byte(&m->code, 0xc4);
				port_code_byte(&m->code, 0xe3);
				port_code_byte(&m->code, 0x05 | ((~(unsigned)other & 15u) << 3));
				port_code_byte(&m->code, 0x4a);
				port_mix_place(m, into, of[1]);
				port_code_byte(&m->code, (unsigned)mask << 4);
			}
			v->held = (signed char)into;
			m->in[into] = step->value;
		}
		else
		{
			static unsigned char const codes[] = { 0, 0, 0x58, 0x5c, 0x59, 0x5d, 0x5f };
			struct port_mix_value was;
			unsigned keep;
			int x = of[0], y = of[1];
			if ((v->op == PORT_MIX_ADD || v->op == PORT_MIX_MUL) && m->v[x].held < 0 && m->v[y].held >= 0)
			{
				x = of[1];
				y = of[0];
			}
			first = port_mix_load(m, x, port_mix_held(m, y));
			/* the operands no later step reads give their registers up
			   before the result takes one */
			was = m->v[y];
			keep = (1u << first) | port_mix_held(m, y);
			for (k = 0; k < 2; k++)
			{
				struct port_mix_value *o = &m->v[of[k]];
				o->next = step->after[k];
				if (o->next == PORT_MIX_NEVER && o->held >= 0)
				{
					keep &= ~(1u << o->held);
					m->in[o->held] = -1;
					o->held = -1;
				}
			}
			/* (four lanes: the first operand is moved there before the other
			   is read) */
			if (m->twice && was.held >= 0 && was.held != first)
				keep |= 1u << was.held;
			into = port_mix_register(m, keep);
			if (m->twice && into != first)
			{
				port_mix_put(m, 0x28, 0, -1);
				port_code_byte(&m->code, 0xc0 | ((unsigned)into << 3) | (unsigned)first);
			}
			{
				struct port_mix_value now = m->v[y];
				port_mix_put(m, codes[v->op], 0, first);
				m->v[y].held = was.held;
				port_mix_place(m, into, y);
				m->v[y].held = now.held;
			}
			v->held = (signed char)into;
			m->in[into] = step->value;
		}
		/* what no later step reads leaves its register and its place */
		for (k = 0; k < operands; k++)
		{
			struct port_mix_value *o = &m->v[of[k]];
			o->next = step->after[k];
			if (o->next != PORT_MIX_NEVER)
				continue;
			if (o->held >= 0)
			{
				m->in[o->held] = -1;
				o->held = -1;
			}
			if (o->op >= PORT_MIX_ADD && o->home >= 0)
			{
				m->kept &= ~(1ull << o->home);
				o->home = -1;
			}
		}
	}
}

/* what a program's code is made of besides its bytes: how many there are
   from the region's start (the numbers, then the code), where the code
   starts, the parts of the textures and the colours it reads. BYTES 0: the
   draw is left to the four-pixel way */
struct port_mix_made
{
	unsigned bytes, start, reads[PORT_TEXTURE_STAGES], colours;
};

/* the code's first instructions: mov eax, [esp + 4] (the span's
   registers), mov edx, [esp + 8] (the colours), mov ecx, the numbers */
#define PORT_MIX_ECX 9

static void port_mix_moved(unsigned char *region, struct port_mix_made const *made)
{
	uint32_t numbers = (uint32_t)(uintptr_t)region;
	memcpy(region + made->start + PORT_MIX_ECX, &numbers, sizeof(numbers));
}

/* the draw's program for eight pixels, into REGION: its numbers first,
   then the code (void code(registers, colours)); 0 when it is left to
   the four-pixel way. TWICE: in SSE4.1's steps, for four pixels, run on
   the registers' first halves and then on their second ones */
static int port_mix_make(struct port_pixel_plan const *plan, DWORD const *modes, unsigned char *region, size_t bytes,
	struct port_mix_made *made, int twice)
{
	struct port_mix m;
	struct port_mix_program p;
	int out[4], slot, part, i, k;
	unsigned reads[PORT_TEXTURE_STAGES] = { 0 }, colours = 0;
	DWORD stage;
	m.count = m.step_count = m.failed = m.now = m.numbers = 0;
	m.kept = 0;
	m.twice = twice;
	m.pool = (float (*)[PORT_WIDE_MOST_LANES])(void *)region;
	memset(m.table, 0, sizeof(m.table));
	port_mix_number(&m, 0.0f);   /* the first: 0 */
	p.m = &m;
	p.plan = plan;
	/* the registers as port_wide8_span sets them */
	for (slot = 0; slot < 16; slot++)
		for (part = 0; part < 4; part++)
			p.s[slot][part] = 0;
	for (slot = PORT_REG_V0; slot <= PORT_REG_V1; slot++)
		for (part = 0; part < 4; part++)
			p.s[slot][part] = port_mix_value_of(&m, PORT_MIX_INPUT, 4 * slot + part, 0, 0, 0.0f, 0.0f, 1.0f);
	for (part = 0; part < 4; part++)
		p.s[PORT_REG_FOG][part] = port_mix_number(&m, plan->fog_color[part]);
	if (plan->fog)
		p.s[PORT_REG_FOG][3] = port_mix_value_of(&m, PORT_MIX_INPUT, 4 * PORT_REG_FOG + 3, 0, 0, 0.0f, 0.0f, 1.0f);
	/* a stage's parts: weighed from bytes by weights of 0 to 1, or the
	   coordinates bounded so, or 0 off a cube map */
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_plan_texture const *t = &plan->textures[stage];
		if (plan->wide_zero & (1u << (PORT_REG_T0 + stage)))
			continue;
		for (part = 0; part < 4; part++)
		{
			int read = modes[stage] != 4 && part && part < t->grey ? 0 : part;
			slot = PORT_REG_T0 + (int)stage;
			if (plan->alike & (1u << stage))
				p.s[slot][part] = port_mix_number(&m, plan->alike_value[stage][part]);
			else if (part == 3 && t->alpha_one && (modes[stage] == 1 || modes[stage] == 2 || modes[stage] == 9))
				p.s[slot][part] = port_mix_number(&m, 1.0f);
			else
				p.s[slot][part] = port_mix_value_of(&m, PORT_MIX_INPUT, 4 * slot + read, 0, 0, 0.0f, 0.0f, 1.0f);
		}
	}
	/* R0 starts with stage 0's alpha */
	p.s[PORT_REG_R0][3] = p.s[PORT_REG_T0][3];
	for (i = 0; i < (int)plan->count; i++)
		if (!port_mix_stage(&p, &plan->stages[i]))
			return 0;
	if (!port_mix_final(&p, out) || m.failed)
		return 0;
	for (part = 0; part < 4; part++)
	{
		int at = port_mix_whole(&m, out[part]) >> 1;
		port_mix_order(&m, at);
		m.steps[m.step_count].value = (short)at;
		m.steps[m.step_count++].part = (short)part;
	}
	if (m.failed)
		return 0;
	/* backwards: when each value is read next; the numbers' and inputs'
	   places; the inputs' parts that are read */
	for (i = m.step_count; i-- > 0; )
	{
		int of[3], operands = port_mix_operands(&m, &m.steps[i], of);
		for (k = 0; k < operands; k++)
			m.steps[i].after[k] = m.v[of[k]].next;
		for (k = 0; k < operands; k++)
		{
			struct port_mix_value *v = &m.v[of[k]];
			v->next = i;
			if (v->home >= 0)
				continue;
			if (v->op == PORT_MIX_NUMBER)
			{
				if (m.numbers == PORT_MIX_NUMBERS)
					return 0;
				for (part = 0; part < PORT_WIDE_MOST_LANES; part++)
					memcpy(&m.pool[m.numbers][part], &v->number, sizeof(float));
				v->home = (short)m.numbers++;
			}
			else if (v->op == PORT_MIX_INPUT)
			{
				v->home = v->a;
				slot = v->a >> 2;
				if (slot >= PORT_REG_T0 && slot < PORT_REG_T0 + PORT_TEXTURE_STAGES)
					reads[slot - PORT_REG_T0] |= 1u << (v->a & 3);
				else
					colours |= 1u << slot;
			}
		}
	}
	for (i = 0; i < 8; i++)
		m.in[i] = -1;
	made->start = (unsigned)(((size_t)m.numbers * sizeof(m.pool[0]) + 63) & ~(size_t)63);
	/* (what no number fills, so that the same program is the same bytes) */
	memset(region + (size_t)m.numbers * sizeof(m.pool[0]), 0, made->start - (size_t)m.numbers * sizeof(m.pool[0]));
	m.code.at = region + made->start;
	m.code.end = region + bytes;
	m.code.failed = 0;
	port_code_word(&m.code, 0x0424448bu);
	port_code_word(&m.code, 0x0824548bu);
	port_code_byte(&m.code, 0xb9);
	port_code_word(&m.code, (uint32_t)(uintptr_t)region);
	port_mix_write(&m);
	/* vzeroupper, ret */
	if (twice)
		port_code_byte(&m.code, 0xc3);
	else
		port_code_word(&m.code, 0xc377f8c5u);
	if (m.failed || m.code.failed)
		return 0;
	made->bytes = (unsigned)(m.code.at - region);
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		made->reads[stage] = reads[stage];
	made->colours = colours;
	return 1;
}

/* the programs already written, by all they are made from. A frame of a
   level has a program for each of its hundreds of draws, and most are the
   same as one before. The key holds every number port_mix_make reads (a
   constant by its value), compared in full, so the bytes kept are those it
   would write again; under HALO2_PORT_PIXEL_WIDE=check it does, and the
   two are compared. A place taken by another thread is passed over. */
#define PORT_MIX_KEPT_SETS 128
#define PORT_MIX_KEPT_WAYS 2
#define PORT_MIX_KEY_WORDS 1022
#define PORT_MIX_KEPT_BYTES 8128

struct port_mix_kept
{
	int busy;
	unsigned words, used;
	uint32_t hash;
	struct port_mix_made made;
	uint32_t key[PORT_MIX_KEY_WORDS];
	unsigned char bytes[PORT_MIX_KEPT_BYTES];
};

static struct port_mix_kept port_mix_kept[PORT_MIX_KEPT_SETS][PORT_MIX_KEPT_WAYS];
static unsigned long port_mix_kept_asked, port_mix_kept_found, port_mix_kept_checked, port_mix_kept_different;

struct port_mix_key
{
	uint32_t word[PORT_MIX_KEY_WORDS + 1];
	unsigned count;
};

static inline __attribute__((always_inline)) void port_mix_key_word(struct port_mix_key *k, uint32_t word)
{
	k->word[k->count] = word;
	k->count += k->count < PORT_MIX_KEY_WORDS;
}

static inline __attribute__((always_inline)) void port_mix_key_number(struct port_mix_key *k, float number)
{
	uint32_t word;
	memcpy(&word, &number, sizeof(word));
	port_mix_key_word(k, word);
}

/* a slot's part: its place, and a constant's value */
static inline __attribute__((always_inline)) void port_mix_key_slot(struct port_mix_key *k, struct port_pixel_plan const *plan,
	unsigned slot, unsigned part)
{
	port_mix_key_word(k, slot << 8 | part);
	if (slot >= 16 && slot < PORT_PLAN_SLOTS && part < 4)
		port_mix_key_number(k, plan->constants[slot][part]);
}

static void port_mix_key_of(struct port_mix_key *k, struct port_pixel_plan const *plan, DWORD const *modes)
{
	DWORD i;
	int j, part;
	k->count = 0;
	port_mix_key_word(k, plan->count);
	port_mix_key_word(k, plan->wide_zero);
	port_mix_key_word(k, (uint32_t)!!plan->fog | (uint32_t)!!plan->mux_msb << 1 | (uint32_t)!!plan->needs_ef << 2 |
		(uint32_t)!!plan->needs_sum << 3 | (uint32_t)!!plan->v1_invert << 4 | (uint32_t)!!plan->r0_invert << 5 |
		(uint32_t)!!plan->sum_clamp << 6 | (uint32_t)!!plan->abc_known << 7 | (uint32_t)!!plan->g_invert << 8);
	for (part = 0; part < 4; part++)
		port_mix_key_number(k, plan->fog_color[part]);
	for (i = 0; i < PORT_TEXTURE_STAGES; i++)
		if (!(plan->wide_zero & (1u << (PORT_REG_T0 + i))))
		{
			port_mix_key_word(k, modes[i] | (plan->alike & (1u << i) ? 0x100u : 0));
			port_mix_key_word(k, (uint32_t)plan->textures[i].grey << 1 | (uint32_t)!!plan->textures[i].alpha_one);
			for (part = 0; part < 4 && (plan->alike & (1u << i)); part++)
				port_mix_key_number(k, plan->alike_value[i][part]);
		}
	for (i = 0; i < plan->count; i++)
	{
		struct port_plan_stage const *st = &plan->stages[i];
		port_mix_key_word(k, (uint32_t)!!st->need_ab | (uint32_t)!!st->need_cd << 1 | (uint32_t)!!st->need_sum << 2 |
			(uint32_t)!!st->ab_dot << 3 | (uint32_t)!!st->cd_dot << 4 | (uint32_t)!!st->muxes << 5 |
			(uint32_t)!!st->keep_ab << 6 | (uint32_t)!!st->keep_cd << 7 | (uint32_t)!!st->ab_known << 8 |
			(uint32_t)!!st->cd_known << 9 | (uint32_t)!!st->mux[0] << 10 | (uint32_t)!!st->mux[1] << 11 |
			(uint32_t)!!st->mux[2] << 12 | (uint32_t)!!st->mux[3] << 13 | (uint32_t)!!st->known[0] << 14 |
			(uint32_t)!!st->known[1] << 15 | (uint32_t)!!st->known[2] << 16 | (uint32_t)!!st->known[3] << 17 |
			(uint32_t)st->writes << 18);
		for (part = 0; part < 4; part++)
		{
			for (j = 0; j < 4; j++)
				if (st->known[j])
					port_mix_key_number(k, st->span_known[j][part][0]);
				else
				{
					struct port_span_part const *sp = &st->span[j][part];
					port_mix_key_slot(k, plan, sp->slot, sp->part);
					port_mix_key_word(k, (uint32_t)!!sp->clamp | (uint32_t)!!sp->negate << 1);
					port_mix_key_number(k, st->span_factor[j][part][0]);
					port_mix_key_number(k, st->span_bias[j][part][0]);
				}
			if (st->ab_known)
				port_mix_key_number(k, st->span_ab[part][0]);
			if (st->cd_known)
				port_mix_key_number(k, st->span_cd[part][0]);
			port_mix_key_number(k, st->span_scale_bias[part][0]);
			port_mix_key_number(k, st->span_scale_factor[part][0]);
		}
		for (j = 0; j < st->writes; j++)
			port_mix_key_word(k, (uint32_t)st->write[j].slot | (uint32_t)st->write[j].source << 8 |
				(uint32_t)!!st->write[j].lanes[0] << 16 | (uint32_t)!!st->write[j].lanes[1] << 17 |
				(uint32_t)!!st->write[j].lanes[2] << 18 | (uint32_t)!!st->write[j].lanes[3] << 19);
	}
	port_mix_key_slot(k, plan, plan->g_slot, plan->g_lane);
	for (j = 0; j < 6; j++)
	{
		struct port_plan_final_input in = plan->final[j];
		port_mix_key_word(k, (uint32_t)in.kind | (uint32_t)in.slot << 8 | (uint32_t)in.alpha << 16 |
			(uint32_t)!!in.invert << 24 | (uint32_t)!!plan->final_known[j] << 25);
		for (part = 0; part < 3; part++)
			if (plan->final_known[j])
				port_mix_key_number(k, plan->span_final[j][part][0]);
			else if (in.kind == PORT_PLAN_FINAL_SLOT)
				port_mix_key_slot(k, plan, in.slot, in.alpha ? 3u : (unsigned)part);
	}
	if (plan->abc_known)
		for (part = 0; part < 3; part++)
			port_mix_key_number(k, plan->span_abc[part][0]);
}

static void port_mix_kept_report(char const *when)
{
	fprintf(stderr, "graphics: pixel programs kept: %s%lu asked for, %lu found; %lu written again and compared, %lu different\n",
		when, port_mix_kept_asked, port_mix_kept_found, port_mix_kept_checked, port_mix_kept_different);
}

static void port_mix_kept_last_report(void)
{
	if (port_mix_kept_checked)
		port_mix_kept_report("at the end, ");
}

static int port_mix_of(struct port_pixel_plan *plan, DWORD const *modes, unsigned char *region, size_t bytes)
{
	struct port_mix_key key;
	struct port_mix_kept *set, *kept = NULL, *into = NULL;
	struct port_mix_made made = { 0, 0, { 0 }, 0 };
	int const twice = port_pixel_wide_halves();
	uint32_t hash = 0;
	DWORD stage;
	unsigned i;
	port_mix_key_of(&key, plan, modes);
	for (i = 0; i < key.count; i++)
		hash = (hash << 5 | hash >> 27) * 0x9e3779b1u + key.word[i];
	hash ^= hash >> 15;
	set = port_mix_kept[hash % PORT_MIX_KEPT_SETS];
	__atomic_add_fetch(&port_mix_kept_asked, 1, __ATOMIC_RELAXED);
	for (i = 0; i < PORT_MIX_KEPT_WAYS && key.count < PORT_MIX_KEY_WORDS && !kept; i++)
	{
		int expected = 0;
		if (!__atomic_compare_exchange_n(&set[i].busy, &expected, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
			continue;
		if (set[i].words == key.count && set[i].hash == hash && !memcmp(set[i].key, key.word, key.count * sizeof(key.word[0])))
		{
			made = set[i].made;
			memcpy(region, set[i].bytes, made.bytes);
			set[i].used = 1;
			set[1 - i].used = 0;
			kept = &set[i];
		}
		__atomic_store_n(&set[i].busy, 0, __ATOMIC_RELEASE);
	}
	if (kept)
	{
		if (made.bytes)
			port_mix_moved(region, &made);
		__atomic_add_fetch(&port_mix_kept_found, 1, __ATOMIC_RELAXED);
		if (port_pixel_wide_mode() == 2)
		{
			struct port_mix_made again = { 0, 0, { 0 }, 0 };
			unsigned char was[PORT_MIX_KEPT_BYTES];
			unsigned long checked;
			memcpy(was, region, made.bytes);
			if (!port_mix_make(plan, modes, region, bytes, &again, twice))
				memset(&again, 0, sizeof(again));
			if (memcmp(&again, &made, sizeof(made)) || memcmp(was, region, made.bytes))
				__atomic_add_fetch(&port_mix_kept_different, 1, __ATOMIC_RELAXED);
			made = again;
			checked = __atomic_add_fetch(&port_mix_kept_checked, 1, __ATOMIC_RELAXED);
			if (checked == 1)
				atexit(port_mix_kept_last_report);
			if (!(checked & 0xffff))
				port_mix_kept_report("");
		}
	}
	else
	{
		if (!port_mix_make(plan, modes, region, bytes, &made, twice))
			memset(&made, 0, sizeof(made));
		if (key.count < PORT_MIX_KEY_WORDS && made.bytes <= PORT_MIX_KEPT_BYTES)
		{
			int expected = 0;
			into = &set[set[0].used ? 1 : 0];
			if (__atomic_compare_exchange_n(&into->busy, &expected, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
			{
				into->words = key.count;
				into->hash = hash;
				into->made = made;
				memcpy(into->key, key.word, key.count * sizeof(key.word[0]));
				memcpy(into->bytes, region, made.bytes);
				into->used = 1;
				set[into == set].used = 0;
				__atomic_store_n(&into->busy, 0, __ATOMIC_RELEASE);
			}
		}
	}
	if (!made.bytes)
		return 0;
	plan->code_eight = (void (*)(void *, void *))(void *)(region + made.start);
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_plan_texture *t = &plan->textures[stage];
		t->parts = (int)made.reads[stage] | t->fed;
		t->held = t->parts | (t->alpha_one ? 8 : 0) | (t->grey == 4 ? 15 : t->grey == 3 ? 7 : 0);
		t->own = port_wide_own(t);
	}
	if (!(made.colours & (1u << PORT_REG_V0)))
		plan->wide_reads &= ~PORT_WIDE_READS_V0;
	if (!(made.colours & (1u << PORT_REG_V1)))
		plan->wide_reads &= ~PORT_WIDE_READS_V1;
	return 1;
}

#endif

/* the combiners' code for eight pixels, when the draw's spans take it
   (else 0: the way for four does) */
static int port_plan_code_eight_of(struct port_pixel_plan *plan, struct port_pixel_state const *state)
{
	plan->code_eight = NULL;
#if PORT_CODE_HOST && PORT_WIDE_EIGHT
	if ((plan->wide == 1 || plan->wide == 3) && port_pixel_wide_lanes() == 8 && port_pixel_code_mode() == 1)
	{
		unsigned char *region = port_code_region(plan);
		if (region && port_mix_of(plan, state->texture_modes, region + PORT_CODE_FOUR_BYTES,
				PORT_CODE_REGION_BYTES - PORT_CODE_FOUR_BYTES))
		{
			if (port_pixel_wide_mode() != 2)
				__atomic_add_fetch(&port_code_draws_all, 1, __ATOMIC_RELAXED);
			return 1;
		}
	}
#else
	(void)state;
#endif
	return 0;
}

/* what graphics_raster.c asks a draw's plan: 0 when its spans go the way
   above, else the inputs they read (PORT_WIDE_READS_...; the first bit
   always) */
unsigned port_pixel_plan_wide(struct port_pixel_plan const *plan)
{
	return plan->wide ? 1u | plan->wide_reads : 0;
}

/* ---- the pixels a draw leaves as they were ----

   Much of what a scene is laid over with adds nothing where it is laid: a
   light's draw covers a whole wall and the light ends long before it, a
   mark's texture is empty around the mark. Such a pixel still read every
   texture and ran the program, to add 0. Here a draw's program is looked at
   once: which of its texels (or corners' colours), being 0, makes every
   part of the colour 0 that the blend would add. A span reads those stages
   first; where each of its lanes has such a 0, the others are not read, the
   program is not run, and the span's colour is 0. The blend, the depth and
   the stencil go on as ever, so the bytes are the same: 0 times any factor
   is 0, and the target's part comes back times 1.

   What is known to be 0 is followed by the exact rules alone: 0 times any
   number is 0, 0 plus 0 is 0, and a mapping or an output's step that adds
   something ends it. Constants are always numbers; the corners' values, and
   so a texel at a place made of them, may not be, and a lane where one is
   none is worked out (PORT_W(numbers)).
   HALO2_PORT_PIXEL_DARK: unset or 1, so; 0, every span is worked out */
static int port_pixel_dark_value = -1;

static int port_pixel_dark_mode(void)
{
	if (port_pixel_dark_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_DARK");
		port_pixel_dark_value = !(asked && strcmp(asked, "0") == 0);
	}
	return port_pixel_dark_value;
}

/* the parts (a bit each) of the draw's colour that are 0 where the parts
   PARTS of the register SLOT are, and the parts MORE of OTHER */
static unsigned port_plan_dark_of(struct port_pixel_plan const *plan, unsigned slot, unsigned parts, unsigned other,
	unsigned more)
{
	unsigned char zero[PORT_PLAN_SLOTS] = { 0 };
	unsigned begins = plan->span_zero | plan->wide_zero, final[6] = { 0 }, one = 0, sum, ef, out = 0;
	DWORD i;
	int k, p, w;
	for (i = 0; i < 16; i++)
		if (begins >> i & 1)
			zero[i] = 15;
	zero[slot] |= (unsigned char)parts;
	zero[other] |= (unsigned char)more;
	zero[PORT_REG_R0] = (unsigned char)((zero[PORT_REG_R0] & 7) | (zero[PORT_REG_T0] & 8));
	for (i = 0; i < plan->count; i++)
	{
		struct port_plan_stage const *st = &plan->stages[i];
		unsigned in[4] = { 0 }, value[3], kept = 0;
		for (k = 0; k < 4; k++)
			for (p = 0; p < 4; p++)
				if (st->known[k] ? st->span_known[k][p][0] == 0.0f : (zero[st->span[k][p].slot] >> st->span[k][p].part & 1) &&
						st->span_bias[k][p][0] == 0.0f)
					in[k] |= 1u << p;
		value[0] = in[0] | in[1];
		value[1] = in[2] | in[3];
		/* (a dot product is the sum of three, in the colour's parts) */
		if (st->ab_dot)
			value[0] = (value[0] & 8) | ((value[0] & 7) == 7 ? 7 : 0);
		if (st->cd_dot)
			value[1] = (value[1] & 8) | ((value[1] & 7) == 7 ? 7 : 0);
		/* (both, so also whichever of the two a multiplexer takes) */
		value[2] = value[0] & value[1];
		for (p = 0; p < 4; p++)
			if (st->span_scale_bias[p][0] == 0.0f)
				kept |= 1u << p;
		for (k = 0; k < 3; k++)
			value[k] &= kept;
		for (w = 0; w < st->writes; w++)
		{
			struct port_plan_write const *write = &st->write[w];
			unsigned lanes = 0, got;
			for (p = 0; p < 4; p++)
				lanes |= write->lanes[p] ? 1u << p : 0;
			got = write->source == PORT_PLAN_AB ? value[0] : write->source == PORT_PLAN_CD ? value[1] :
				write->source == PORT_PLAN_SUM ? value[2] : value[write->source == PORT_PLAN_AB_BLUE ? 0 : 1] & 4 ? 15 : 0;
			zero[write->slot] = (unsigned char)((zero[write->slot] & ~lanes) | (got & lanes));
		}
	}
	/* the final combiner: E, F, A, B, C, D */
	sum = plan->v1_invert || plan->r0_invert ? 0 : zero[PORT_REG_V1] & zero[PORT_REG_R0] & 7;
	for (ef = 0, k = 0; k < 6; k++)
	{
		struct port_plan_final_input const *in = &plan->final[k];
		if (plan->final_known[k])
			for (p = 0; p < 3; p++)
			{
				final[k] |= plan->final_value[k][p] == 0.0f ? 1u << p : 0;
				one |= k == 2 && plan->final_value[k][p] == 1.0f ? 1u << p : 0;
			}
		else if (!in->invert)
			final[k] = in->kind == PORT_PLAN_FINAL_SUM ? sum : in->kind == PORT_PLAN_FINAL_EF ? ef :
				in->alpha ? (zero[in->slot] & 8 ? 7 : 0) : zero[in->slot] & 7;
		if (k == 1)
			ef = final[0] | final[1];
	}
	for (p = 0; p < 3; p++)
		if ((final[5] >> p & 1) && (plan->abc_known ? plan->span_abc[p][0] == 0.0f :
				((final[2] | final[3]) >> p & 1) && ((final[4] | one) >> p & 1)))
			out |= 1u << p;
	if (!plan->g_invert && (zero[plan->g_slot] >> plan->g_lane & 1))
		out |= 8;
	return out;
}

/* whether a draw of STATE leaves the channels MASK as they were where the
   parts ZERO of its colour are 0 */
static int port_plan_dark_blend(struct port_pixel_state const *state, DWORD mask, unsigned zero)
{
	DWORD from = state->source_factor, to = state->destination_factor;
	int c;
	for (c = 0; c < 4; c++)
	{
		if (!(mask & (c == 3 ? 0xff000000u : 0xff0000u >> (8 * c))))
			continue;
		/* nothing is added, and the target's part stays whole */
		if (!((zero >> c & 1) || (from == 0x302 && (zero & 8))) ||
			!(to == 1 || (to == 0x303 && (zero & 8)) || (to == 0x301 && (zero >> c & 1))))
			return 0;
	}
	return 1;
}

/* (graphics_raster.c, once a draw, right after the plan is begun: MASK the
   channels the draw writes) */
void port_pixel_plan_dark(struct port_pixel_plan *plan, struct port_pixel_state const *state, DWORD mask)
{
	static unsigned char const tries[3] = { 8, 7, 15 };
	unsigned skipped = 0;
	DWORD u, count = 0, pass;
	int any = 0, k;
	if (!plan)
		return;
	plan->dark = 0;
	if (plan->wide != 1 || plan->check || plan->kill || !state->blend || state->alpha_test || !mask ||
		(state->operation != 0x8006 && state->operation != 0x800b) || !port_pixel_dark_mode())
		return;
	memset(plan->dark_parts, 0, sizeof(plan->dark_parts));
	memset(plan->dark_twos, 0, sizeof(plan->dark_twos));
	for (u = 0; u < plan->used_count + 2; u++)
	{
		DWORD stage = u < plan->used_count ? plan->used[u] : PORT_TEXTURE_STAGES + u - plan->used_count;
		unsigned slot = stage < PORT_TEXTURE_STAGES ? PORT_REG_T0 + stage : stage == PORT_TEXTURE_STAGES ? PORT_REG_V0 : PORT_REG_V1;
		/* (the parts of the register that are there to be looked at) */
		unsigned held = stage < PORT_TEXTURE_STAGES ? (unsigned)plan->textures[stage].held :
			plan->wide_reads & (stage == PORT_TEXTURE_STAGES ? PORT_WIDE_READS_V0 : PORT_WIDE_READS_V1) ? 15 : 0;
		if (stage < PORT_TEXTURE_STAGES && (plan->alike >> stage & 1))
			continue;
		for (k = 0; k < 3; k++)
			if ((tries[k] & held) && port_plan_dark_blend(state, mask, port_plan_dark_of(plan, slot, tries[k] & held, slot, 0)))
			{
				plan->dark_parts[stage] = (unsigned char)(tries[k] & held);
				any = 1;
				break;
			}
	}
	/* two texels that do together what neither does alone: a light's colour
	   and its shine, each added for itself */
	for (u = 0; u < plan->used_count; u++)
		for (pass = u + 1; pass < plan->used_count; pass++)
		{
			DWORD a = plan->used[u], b = plan->used[pass];
			unsigned held_a = (unsigned)plan->textures[a].held & 7, held_b = (unsigned)plan->textures[b].held & 7;
			if (((plan->alike >> a | plan->alike >> b) & 1) || plan->dark_parts[a] || plan->dark_parts[b] || !held_a || !held_b ||
				!port_plan_dark_blend(state, mask, port_plan_dark_of(plan, PORT_REG_T0 + a, held_a, PORT_REG_T0 + b, held_b)))
				continue;
			plan->dark_twos[a] |= (unsigned char)(1u << b);
			plan->dark_twos[b] |= (unsigned char)(1u << a);
			any = 1;
		}
	if (!any)
		return;
	/* the stages that are always read (those whose reads are counted by
	   more than their levels: a cube map, a volume, a depth map), then the
	   ones that may answer, a texture of one read before one of several,
	   then those that answer in twos, the one with the most others first,
	   and the rest last */
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD stage = plan->used[u];
		if (state->texture_modes[stage] == 1 && !plan->textures[stage].shadow)
			skipped |= 1u << stage;
		else
			plan->dark_order[count++] = stage;
	}
	plan->dark_read = count;
	for (pass = 0; pass < 7; pass++)
		for (u = 0; u < plan->used_count; u++)
		{
			DWORD stage = plan->used[u], several = plan->textures[stage].most > 1;
			DWORD others = (DWORD)__builtin_popcount(plan->dark_twos[stage]);
			if ((skipped >> stage & 1) && pass == (plan->dark_parts[stage] ? several : others ? 5 - others : 5 + several))
				plan->dark_order[count++] = stage;
		}
	plan->dark = 1;
}

static inline __attribute__((always_inline)) float port_most(float a, float b)
{
	return a > b ? a : b;
}

static inline __attribute__((always_inline)) float port_size(float a)
{
	return __builtin_fabsf(a);
}

/* the stages of PLANES (a bit each) whose level of detail is 0 at every
   pixel of columns LEFT to RIGHT and rows TOP to BOTTOM: no pixel there is
   minified, by a bound on the changes PORT_W(lods) would work out at each.
   With P and Q a coordinate's plane and the plane of 1/w, a coordinate's
   change across is (p1 Q - q1 P) / Q^2; its numerator does not depend on
   the column, so its largest is at the top or the bottom row, and Q's
   least is at a corner (the change down the same way, by columns). K
   bounds what the steps' rounding, whichever way the unit rounds, can add
   to either; a number that is not one fails the tests, and its stage
   stays. The cube map stages of PLANES->needs likewise (most of their
   levels come to 0), their bits PORT_LOD_NEAR_CUBES further up */
#define PORT_LOD_NEAR_CUBES 8

/* a cube map stage's: with d the direction, its place on a face is u / a
   (a the largest part's size, so the place is 1 at most), and the place's
   change (u' - place a') / a, at most (|u'| + |a'|) / a. Of the three
   parts' changes the sum of the two squares is largest with the largest
   change as a'. The least a is the largest of the parts' least sizes; a
   part that changes its sign in the box has none */
static int port_cube_near(float const p[4][3], float const q[3], float const x[2], float const y[2], float far_x,
	float far_y, float over, float k, float half, float most)
{
	__m128 const sizes = _mm_castsi128_ps(_mm_setr_epi32(0x7fffffff, 0x7fffffff, 0x7fffffff, 0));
	__m128 p0 = _mm_setr_ps(p[0][0], p[1][0], p[2][0], 0.0f), p1 = _mm_setr_ps(p[0][1], p[1][1], p[2][1], 0.0f);
	__m128 p2 = _mm_setr_ps(p[0][2], p[1][2], p[2][2], 0.0f), overs = _mm_set1_ps(over), ks = _mm_set1_ps(k);
	__m128 q1 = _mm_set1_ps(q[1]), q2 = _mm_set1_ps(q[2]), sq1 = _mm_and_ps(q1, sizes), sq2 = _mm_and_ps(q2, sizes);
	__m128 x0 = _mm_mul_ps(p1, _mm_set1_ps(x[0])), x1 = _mm_mul_ps(p1, _mm_set1_ps(x[1]));
	__m128 at_y0 = _mm_add_ps(p0, _mm_mul_ps(p2, _mm_set1_ps(y[0]))), at_y1 = _mm_add_ps(p0, _mm_mul_ps(p2, _mm_set1_ps(y[1])));
	__m128 at_x0 = _mm_add_ps(p0, x0), at_x1 = _mm_add_ps(p0, x1);
	__m128 a = _mm_add_ps(at_y0, x0), b = _mm_add_ps(at_y0, x1), c = _mm_add_ps(at_y1, x0), d = _mm_add_ps(at_y1, x1);
	__m128 low = _mm_min_ps(_mm_min_ps(a, b), _mm_min_ps(c, d)), high = _mm_max_ps(_mm_max_ps(a, b), _mm_max_ps(c, d));
	__m128 size1 = _mm_and_ps(p1, sizes), size2 = _mm_and_ps(p2, sizes), far, part, across, down;
	float __attribute__((aligned(16))) l[4], s[2][4];
	float least, bound;
	int i;
	far = _mm_add_ps(_mm_add_ps(_mm_and_ps(p0, sizes), _mm_mul_ps(size1, _mm_set1_ps(far_x))), _mm_mul_ps(size2, _mm_set1_ps(far_y)));
	/* each part's least size over w, less what rounding can take */
	part = _mm_sub_ps(_mm_max_ps(low, _mm_sub_ps(_mm_setzero_ps(), high)), _mm_mul_ps(far, _mm_set1_ps(2e-6f)));
	_mm_store_ps(l, part);
	least = port_most(port_most(l[0], l[1]), l[2]);
	if (!(least > 0.0f))
		return 0;
	/* the parts' changes, by the flat stages' steps above */
	across = _mm_max_ps(
		_mm_and_ps(_mm_sub_ps(_mm_mul_ps(p1, _mm_set1_ps(q[0] + q[2] * y[0])), _mm_mul_ps(q1, at_y0)), sizes),
		_mm_and_ps(_mm_sub_ps(_mm_mul_ps(p1, _mm_set1_ps(q[0] + q[2] * y[1])), _mm_mul_ps(q1, at_y1)), sizes));
	down = _mm_max_ps(
		_mm_and_ps(_mm_sub_ps(_mm_mul_ps(p2, _mm_set1_ps(q[0] + q[1] * x[0])), _mm_mul_ps(q2, at_x0)), sizes),
		_mm_and_ps(_mm_sub_ps(_mm_mul_ps(p2, _mm_set1_ps(q[0] + q[1] * x[1])), _mm_mul_ps(q2, at_x1)), sizes));
	far = _mm_mul_ps(far, overs);
	across = _mm_add_ps(_mm_mul_ps(across, overs), _mm_mul_ps(ks, _mm_add_ps(size1, _mm_mul_ps(far, sq1))));
	down = _mm_add_ps(_mm_mul_ps(down, overs), _mm_mul_ps(ks, _mm_add_ps(size2, _mm_mul_ps(far, sq2))));
	_mm_store_ps(s[0], across);
	_mm_store_ps(s[1], down);
	/* (one over w at the pixel divides both, and so leaves the quotient) */
	bound = half * 1.00001f / least;
	bound *= bound;
	for (i = 0; i < 2; i++)
	{
		float largest = port_most(port_most(s[i][0], s[i][1]), s[i][2]), sum = s[i][0] + s[i][1] + s[i][2];
		float squares = s[i][0] * s[i][0] + s[i][1] * s[i][1] + s[i][2] * s[i][2];
		if (!((squares + largest * (2.0f * sum - largest)) * bound <= most))
			return 0;
	}
	return 1;
}

DWORD port_pixel_plan_near(struct port_pixel_plan const *plan, struct port_lod_planes const *planes, long left, long right,
	long top, long bottom)
{
	float const *q = planes->q, rounds = 1e-6f;
	float x0 = (float)left - q[3], x1 = (float)right - q[3], y0 = (float)top - q[4], y1 = (float)bottom - q[4];
	float far_x = port_most(port_size(x0), port_size(x1)), far_y = port_most(port_size(y0), port_size(y1));
	float at_y0 = q[0] + q[2] * y0, at_y1 = q[0] + q[2] * y1, at_x0 = q[0] + q[1] * x0, at_x1 = q[0] + q[1] * x1;
	float whole = port_size(q[0]) + port_size(q[1]) * far_x + port_size(q[2]) * far_y;
	float least = -port_most(port_most(-(at_y0 + q[1] * x0), -(at_y0 + q[1] * x1)),
		port_most(-(at_y1 + q[1] * x0), -(at_y1 + q[1] * x1))) - rounds * whole;
	float over;
	/* a lane: u's change across, v's, u's change down, v's */
	__m128 const sizes = _mm_castsi128_ps(_mm_set1_epi32(0x7fffffff));
	__m128 along, at0, at1, d0, d1, far1, far2, overs, k;
	DWORD stage, near = 0, cubes = plan->cube_lods & planes->needs;
	if (plan->wide == 2 || !(planes->stages | cubes) || !(least > 0.0f))
		return 0;
	over = 1.0f / least;
	overs = _mm_set1_ps(over);
	k = _mm_set1_ps(4.0f * rounds * whole * over);
	along = _mm_setr_ps(q[1], q[1], q[2], q[2]);
	at0 = _mm_setr_ps(at_y0, at_y0, at_x0, at_x0);
	at1 = _mm_setr_ps(at_y1, at_y1, at_x1, at_x1);
	d0 = _mm_setr_ps(y0, y0, x0, x0);
	d1 = _mm_setr_ps(y1, y1, x1, x1);
	far1 = _mm_setr_ps(far_x, far_x, far_y, far_y);
	far2 = _mm_setr_ps(far_y, far_y, far_x, far_x);
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_plan_texture const *t = &plan->textures[stage];
		if (cubes & (1u << stage))
		{
			float const x[2] = { x0, x1 }, y[2] = { y0, y1 };
			if (t->any_level || (t->near_most > 0.0f && port_cube_near(planes->p[stage], q, x, y, far_x, far_y, over,
				4.0f * rounds * whole * over, 0.5f * port_most(t->numbers[0], t->numbers[1]), t->near_most)))
				near |= 1u << (stage + PORT_LOD_NEAR_CUBES);
			continue;
		}
		if (!(planes->stages & (1u << stage)))
			continue;
		if (!t->any_level)
		{
			/* u's three numbers and v's: at the corner, along the lane's
			   way (P1) and the other way (P2) */
			__m128 u = _mm_loadu_ps(planes->p[stage][0]), v = _mm_loadu_ps(planes->p[stage][1]);
			__m128 low = _mm_unpacklo_ps(u, v), high = _mm_unpackhi_ps(u, v);
			__m128 p0 = _mm_movelh_ps(low, low), p1 = _mm_shuffle_ps(low, high, _MM_SHUFFLE(1, 0, 3, 2));
			__m128 p2 = _mm_shuffle_ps(high, low, _MM_SHUFFLE(3, 2, 1, 0)), far_t, change0, change1, change;
			if (!(t->near_most > 0.0f))
				continue;
			far_t = _mm_mul_ps(overs, _mm_add_ps(_mm_add_ps(_mm_and_ps(p0, sizes), _mm_mul_ps(_mm_and_ps(p1, sizes), far1)),
				_mm_mul_ps(_mm_and_ps(p2, sizes), far2)));
			change0 = _mm_sub_ps(_mm_mul_ps(p1, at0), _mm_mul_ps(along, _mm_add_ps(p0, _mm_mul_ps(p2, d0))));
			change1 = _mm_sub_ps(_mm_mul_ps(p1, at1), _mm_mul_ps(along, _mm_add_ps(p0, _mm_mul_ps(p2, d1))));
			change = _mm_mul_ps(_mm_max_ps(_mm_and_ps(change0, sizes), _mm_and_ps(change1, sizes)), overs);
			change = _mm_add_ps(change, _mm_mul_ps(k, _mm_add_ps(_mm_and_ps(p1, sizes),
				_mm_mul_ps(far_t, _mm_and_ps(along, sizes)))));
			change = _mm_mul_ps(_mm_mul_ps(change, overs),
				_mm_setr_ps(t->numbers[0], t->numbers[1], t->numbers[0], t->numbers[1]));
			change = _mm_mul_ps(change, change);
			/* across and down, each u's square plus v's */
			change = _mm_add_ps(change, _mm_shuffle_ps(change, change, _MM_SHUFFLE(2, 3, 0, 1)));
			if (_mm_movemask_ps(_mm_cmple_ps(change, _mm_set1_ps(t->near_most))) != 15)
				continue;
		}
		near |= 1u << stage;
	}
	return near;
}

/* a draw that must go through the old walk (graphics_raster.c's
   port_raster_plan_own), and one whose spans hold one row's pixels only
   (its stages go pixel by pixel, four of a row at once) */
void port_pixel_plan_walk_alone(struct port_pixel_plan *plan)
{
	plan->wide = 0;
	if (!plan->code)
		port_plan_code_of(plan);
}

int port_pixel_plan_rows_apart(struct port_pixel_plan const *plan)
{
	return plan->wide == 2;
}

/* the span pixel by pixel until the combiners, by the steps of the parts
   above, from the same inputs */
static __attribute__((noinline)) void port_wide_alone(struct port_pixel_plan *plan, unsigned band, unsigned lanes,
	struct port_pixel_state *state, struct port_lod_planes const *planes, int const columns[PORT_SPAN], long row,
	port_vec const *in, port_vec out[4])
{
	struct port_plan_wait *w = &port_plan_waits[band];
	float __attribute__((aligned(16))) shaded[PORT_SPAN][4];
	port_vec turned[4];
	long places[PORT_SPAN];
	unsigned lane;
	DWORD stage;
	int part;
	port_span_turn(&in[0], turned);
	memcpy(w->diffuse, turned, sizeof(turned));
	port_span_turn(&in[4], turned);
	memcpy(w->specular, turned, sizeof(turned));
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		port_span_turn(&in[8 + 4 * stage], turned);
		for (lane = 0; lane < PORT_SPAN; lane++)
			memcpy(w->texture[lane][stage], &turned[lane], sizeof(turned[lane]));
	}
	memcpy(w->fog, &in[24], sizeof(w->fog));
	for (lane = 0; lane < PORT_SPAN; lane++)
		places[lane] = columns[lane];
	if (planes)
	{
		/* (a draw whose stages go side by side has not set the triangle's
		   planes out: graphics_raster.c) */
		if (plan->wide != 2)
			port_pixel_plan_lods_triangle(plan, band, planes);
		port_pixel_plan_span_lods(plan, band, lanes, state, planes, places, row);
	}
	else
		for (lane = 0; lane < lanes; lane++)
			port_pixel_plan_span_pixel(plan, band, lane, state, w->diffuse[lane], w->specular[lane],
				(float const (*)[4])w->texture[lane], w->fog[lane]);
	port_pixel_plan_span_shade(plan, band, lanes, state, shaded);
	for (stage = 0; plan->kill >> stage; stage++)
		for (lane = 0; lane < lanes && (plan->kill >> stage & 1); lane++)
			if (port_plan_bands[band].span_in[3 + stage][lane][3] < PORT_ALPHA_KILLED &&
				port_plan_bands[band].span_in[3 + stage][lane][3] >= -PORT_ALPHA_KILLED)
			{
				uint32_t const mark = PORT_PIXEL_LEFT_OUT;
				uint32_t was;
				memcpy(&was, &shaded[lane][3], sizeof(was));
				state->counts->shaded -= was != mark;
				memcpy(&shaded[lane][3], &mark, sizeof(mark));
			}
	for (part = 0; part < 4; part++)
		turned[part] = port_vload(shaded[part]);
	port_span_turn(turned, out);
}

#define PORT_WIDE_LANES 4
#include "graphics_pixel.c"
#undef PORT_WIDE_LANES
#if PORT_WIDE_EIGHT
#pragma clang attribute push(__attribute__((target("avx2,fma,popcnt"))), apply_to = function)
#define PORT_WIDE_LANES 8
#include "graphics_pixel.c"
#undef PORT_WIDE_LANES
#pragma clang attribute pop
#define PORT_WIDE_STEPS
#include "graphics_pixel.c"
#pragma clang attribute push(__attribute__((target("sse4.1"))), apply_to = function)
#define PORT_WIDE_LANES 8
#define PORT_WIDE_HALVES
#include "graphics_pixel.c"
#undef PORT_WIDE_HALVES
#undef PORT_WIDE_LANES
#pragma clang attribute pop
#endif

#pragma STDC FP_CONTRACT DEFAULT

#else

/* ---- the part written once for every form ----

   This file includes itself at its end, with PORT_WIDE_LANES 4 (any x86
   processor), 8 (one with AVX2, compiled for it) and 8 with
   PORT_WIDE_HALVES (one with SSE4.1: each step of eight lanes is two of
   four, "eight lanes by halves" above): what follows is the span's steps
   on that many pixels, a pixel a lane. */

#ifdef PORT_WIDE_HALVES
#define PORT_W(name) port_wideh_##name
#define PORT_M(name) port_halves_##name
#elif PORT_WIDE_LANES == 8
#define PORT_W(name) port_wide8_##name
#define PORT_M(name) _mm256_##name
#endif
#if PORT_WIDE_LANES == 8
#define PORT_W_ALL 255
#define port_w_splat(x) ((PORT_W(vec))PORT_M(set1_ps)(x))
#define port_w_splati(x) ((PORT_W(ivec))PORT_M(set1_epi32)((int)(x)))
#define port_w_whole(v) ((PORT_W(ivec))PORT_M(cvttps_epi32)((__m256)(v)))
#define port_w_float(v) ((PORT_W(vec))PORT_M(cvtepi32_ps)((__m256i)(v)))
#define port_w_bits(v) PORT_M(movemask_ps)((__m256)(v))
#define port_w_least(a, b) ((PORT_W(vec))PORT_M(min_ps)((__m256)(a), (__m256)(b)))
#define port_w_most(a, b) ((PORT_W(vec))PORT_M(max_ps)((__m256)(a), (__m256)(b)))
#define port_w_down(v, n) ((PORT_W(ivec))PORT_M(srli_epi32)((__m256i)(v), (n)))
#define port_w_root(v) ((PORT_W(vec))PORT_M(sqrt_ps)((__m256)(v)))
#define port_w_select(take, a, b) ((PORT_W(vec))PORT_M(blendv_ps)((__m256)(b), (__m256)(a), (__m256)(take)))
#else
#define PORT_W(name) port_wide4_##name
#define PORT_W_ALL 15
#define port_w_splat(x) ((PORT_W(vec))_mm_set1_ps(x))
#define port_w_splati(x) ((PORT_W(ivec))_mm_set1_epi32((int)(x)))
#define port_w_whole(v) ((PORT_W(ivec))_mm_cvttps_epi32((__m128)(v)))
#define port_w_float(v) ((PORT_W(vec))_mm_cvtepi32_ps((__m128i)(v)))
#define port_w_bits(v) _mm_movemask_ps((__m128)(v))
#define port_w_least(a, b) ((PORT_W(vec))_mm_min_ps((__m128)(a), (__m128)(b)))
#define port_w_most(a, b) ((PORT_W(vec))_mm_max_ps((__m128)(a), (__m128)(b)))
#define port_w_down(v, n) ((PORT_W(ivec))_mm_srli_epi32((__m128i)(v), (n)))
#define port_w_root(v) ((PORT_W(vec))_mm_sqrt_ps((__m128)(v)))
#define port_w_select(take, a, b) ((PORT_W(vec))(((take) & (PORT_W(ivec))(a)) | (~(take) & (PORT_W(ivec))(b))))
#endif
#define PORT_W_INLINE static inline __attribute__((always_inline))

typedef float PORT_W(vec) __attribute__((vector_size(4 * PORT_WIDE_LANES)));
typedef int PORT_W(ivec) __attribute__((vector_size(4 * PORT_WIDE_LANES)));
#define wide_vec PORT_W(vec)
#define wide_ivec PORT_W(ivec)

/* a lane's own of eight numbers, by its count (0 to 7) */
PORT_W_INLINE wide_vec PORT_W(spread_pick)(float const numbers[8], wide_ivec count)
{
#if PORT_WIDE_LANES == 8
	return (wide_vec)PORT_M(permutevar8x32_ps)(PORT_M(load_ps)(numbers), (__m256i)count);
#else
	return (wide_vec){ numbers[count[0] & 7], numbers[count[1] & 7], numbers[count[2] & 7], numbers[count[3] & 7] };
#endif
}

/* port_vclamp(v, 0, 1) (graphics_pixel.c's two choices as the packed
   minimum with 1 first, then the packed maximum with 0 first) */
PORT_W_INLINE wide_vec PORT_W(clamp)(wide_vec v)
{
	return port_w_most(port_w_splat(0.0f), port_w_least(port_w_splat(1.0f), v));
}

/* bytes (a lane each, 0 to 255) as their parts' values: port_wide_part.
   (Eight at a time the first product goes into the sum as it is: it has
   no rounding of its own, n * 257 being at most 16 bits) */
PORT_W_INLINE wide_vec PORT_W(part)(wide_ivec bytes)
{
	wide_vec n = port_w_float(bytes);
#if PORT_WIDE_LANES == 8
	return (wide_vec)PORT_M(fmadd_ps)((__m256)n, PORT_M(set1_ps)(PORT_WIDE_MOST), (__m256)(n * port_w_splat(port_wide_rest)));
#else
	return n * port_w_splat(PORT_WIDE_MOST) + n * port_w_splat(port_wide_rest);
#endif
}

/* a part's byte of each lane's word: red, green, blue, alpha */
PORT_W_INLINE wide_ivec PORT_W(byte_of)(wide_ivec words, int part)
{
	if (part == 3)
		return port_w_down(words, 24);
	if (part == 2)
		return words & 0xff;
#if PORT_WIDE_LANES == 8
	return (wide_ivec)PORT_M(shuffle_epi8)((__m256i)words, part ?
		PORT_M(setr_epi8)(1, -1, -1, -1, 5, -1, -1, -1, 9, -1, -1, -1, 13, -1, -1, -1, 1, -1, -1, -1, 5, -1, -1, -1, 9, -1, -1,
			-1, 13, -1, -1, -1) :
		PORT_M(setr_epi8)(2, -1, -1, -1, 6, -1, -1, -1, 10, -1, -1, -1, 14, -1, -1, -1, 2, -1, -1, -1, 6, -1, -1, -1, 10, -1,
			-1, -1, 14, -1, -1, -1));
#else
	return port_w_down(words, part ? 8 : 16) & 0xff;
#endif
}

/* a texel's place held to 0 and the level's LAST */
PORT_W_INLINE wide_ivec PORT_W(hold)(wide_ivec at, wide_ivec last)
{
#if PORT_WIDE_LANES == 8
	return (wide_ivec)PORT_M(max_epi32)(PORT_M(min_epi32)((__m256i)at, (__m256i)last), PORT_M(setzero_si256)());
#else
	wide_ivec past = at > last;
	at = (at & ~past) | (last & past);
	return at & (at > -1);
#endif
}

/* four words of each lane, the lane's at PORT_W_OF, a word a vector */
#if PORT_WIDE_LANES == 8
#define PORT_W_PAIR(lane) PORT_M(insertf128_ps)(PORT_M(castps128_ps256)(_mm_loadu_ps(PORT_W_OF(lane))), \
	_mm_loadu_ps(PORT_W_OF(lane + 4)), 1)
#define PORT_W_FOUR \
	__m256 a = PORT_W_PAIR(0), b = PORT_W_PAIR(1), c = PORT_W_PAIR(2), d = PORT_W_PAIR(3); \
	__m256 ab = PORT_M(unpacklo_ps)(a, b), cd = PORT_M(unpacklo_ps)(c, d); \
	out[0] = (wide_vec)PORT_M(shuffle_ps)(ab, cd, 0x44); \
	out[1] = (wide_vec)PORT_M(shuffle_ps)(ab, cd, 0xee); \
	ab = PORT_M(unpackhi_ps)(a, b); \
	cd = PORT_M(unpackhi_ps)(c, d); \
	out[2] = (wide_vec)PORT_M(shuffle_ps)(ab, cd, 0x44); \
	out[3] = (wide_vec)PORT_M(shuffle_ps)(ab, cd, 0xee);
#else
#define PORT_W_FOUR \
	__m128 a = _mm_loadu_ps(PORT_W_OF(0)), b = _mm_loadu_ps(PORT_W_OF(1)), c = _mm_loadu_ps(PORT_W_OF(2)); \
	__m128 d = _mm_loadu_ps(PORT_W_OF(3)), ab = _mm_unpacklo_ps(a, b), cd = _mm_unpacklo_ps(c, d); \
	out[0] = (wide_vec)_mm_movelh_ps(ab, cd); \
	out[1] = (wide_vec)_mm_movehl_ps(cd, ab); \
	ab = _mm_unpackhi_ps(a, b); \
	cd = _mm_unpackhi_ps(c, d); \
	out[2] = (wide_vec)_mm_movelh_ps(ab, cd); \
	out[3] = (wide_vec)_mm_movehl_ps(cd, ab);
#endif

/* the lanes' levels' numbers at PLACE in each (four words) */
PORT_W_INLINE void PORT_W(turn)(struct port_plan_level const *const levels[], size_t place, wide_vec out[4])
{
#define PORT_W_OF(lane) ((float const *)(void const *)((BYTE const *)levels[lane] + place))
	PORT_W_FOUR
#undef PORT_W_OF
}

/* the lanes' four texels */
PORT_W_INLINE void PORT_W(turn_texels)(uint32_t const (*t)[4], wide_vec out[4])
{
#define PORT_W_OF(lane) ((float const *)(void const *)t[lane])
	PORT_W_FOUR
#undef PORT_W_OF
}
#undef PORT_W_FOUR
#undef PORT_W_PAIR

/* 1 when every lane of a weight (0 to 1, from PORT_W(floor)) is 0: then
   what it weighs is its first number alone, c0 + (c1 - c0) * 0, the same
   bits for any two texels (a unit that rounds down would make two texels
   of 0 weigh to -0: port_plan_wide_of keeps such a draw off this path) */
PORT_W_INLINE int PORT_W(none)(wide_vec weight)
{
#if PORT_WIDE_LANES == 8
	return PORT_M(testz_si256)((__m256i)weight, (__m256i)weight);
#else
	return !port_w_bits((wide_ivec)weight != 0);
#endif
}

/* four texels (their words, a texel of each lane a vector) weighed along
   the row by A and between the rows by B */
PORT_W_INLINE void PORT_W(weigh)(struct port_plan_texture const *t, wide_vec const words[4],
	wide_vec a, wide_vec b, wide_vec out[4])
{
	int part, k;
	for (part = 0; part < 4; part++)
	{
		wide_vec c[4], top, bottom;
		if (part == 3 && t->alpha_one)
		{
			out[3] = port_w_splat(1.0f);
			break;
		}
		if (part && part < t->grey)
		{
			out[part] = out[0];
			continue;
		}
		if (!((t->parts >> part) & 1))
			continue;
		for (k = 0; k < 4; k++)
			c[k] = PORT_W(part)(PORT_W(byte_of)((wide_ivec)words[k], part));
		top = c[0] + (c[1] - c[0]) * a;
		bottom = c[2] + (c[3] - c[2]) * a;
		out[part] = top + (bottom - top) * b;
	}
}

/* the whole number below each lane's value and what is left of it
   (port_floorf's, within 2^31 of 0; with eight lanes at any number, the
   whole number as port_texel_whole's) */
PORT_W_INLINE wide_ivec PORT_W(floor)(wide_vec v, wide_vec *rest)
{
#if PORT_WIDE_LANES == 8
	/* (the unit's own step down; 0 where V is -0, whose rest then has the
	   other sign: a weight of 0 all the same) */
	__m256 below = PORT_M(round_ps)((__m256)v, 1);   /* 1: down (the Windows headers leave the name out) */
	*rest = v - (wide_vec)below;
	return (wide_ivec)PORT_M(cvtps_epi32)(below);
#else
	wide_ivec i = port_w_whole(v), down;
	wide_vec whole = port_w_float(i);
	down = whole > v;
	whole -= (wide_vec)(down & (wide_ivec)port_w_splat(1.0f));
	*rest = v - whole;
	return i + down;
#endif
}

#if PORT_WIDE_LANES == 8
/* the blocks a span's eight pixels read of one level put in the tile and
   compared, those the tile's window has no bit for: SPAN: their columns
   (two), then their rows (of blocks, counted on past the level's side
   where it wraps, whose number of blocks is a power of two). The window is
   moved over the span's where it does not hold them all, and keeps the
   bits of the places in both. 0: the span is wider than a window */
__attribute__((noinline)) static int PORT_W(tile_have)(struct port_wide_tile *p,
	struct port_plan_level const *l, int kind, __m256i const span[4])
{
	DWORD across = l->wrap_u >> 2, down = l->wrap_v >> 2, block_bytes = kind == PORT_TEXEL_DXT1 ? 8 : 16;
	int __attribute__((aligned(16))) bounds[4];
	int left, right, top, bottom, row, k;
	__m256i one = PORT_M(set1_epi32)(1), columns = PORT_M(set1_epi32)(PORT_WIDE_TILE_COLUMNS - 1), bits, all, x[2], y[2];
	/* the least and the largest column and row, the largest as the least of
	   the numbers turned over (~n) */
	all = PORT_M(cmpeq_epi32)(one, one);
	x[0] = PORT_M(min_epi32)(span[0], span[1]);
	x[1] = PORT_M(xor_si256)(PORT_M(max_epi32)(span[0], span[1]), all);
	y[0] = PORT_M(min_epi32)(span[2], span[3]);
	y[1] = PORT_M(xor_si256)(PORT_M(max_epi32)(span[2], span[3]), all);
	x[0] = PORT_M(min_epi32)(PORT_M(unpacklo_epi32)(x[0], x[1]), PORT_M(unpackhi_epi32)(x[0], x[1]));
	y[0] = PORT_M(min_epi32)(PORT_M(unpacklo_epi32)(y[0], y[1]), PORT_M(unpackhi_epi32)(y[0], y[1]));
	x[0] = PORT_M(min_epi32)(PORT_M(unpacklo_epi64)(x[0], y[0]), PORT_M(unpackhi_epi64)(x[0], y[0]));
	x[0] = PORT_M(min_epi32)(x[0], PORT_M(permute2x128_si256)(x[0], x[0], 1));
	_mm_store_si128((__m128i *)(void *)bounds, PORT_M(castsi256_si128)(x[0]));
	left = bounds[0];
	right = ~bounds[1];
	top = bounds[2];
	bottom = ~bounds[3];
	/* (places read are within 2^23 of 0, so these fit) */
	if (right - left >= PORT_WIDE_TILE_COLUMNS || bottom - top >= PORT_WIDE_TILE_ROWS)
		return 0;
	if (p->level != l)
	{
		p->level = l;
		p->left = left - (PORT_WIDE_TILE_COLUMNS - 1 - (right - left)) / 2;
		p->top = top - (PORT_WIDE_TILE_ROWS - 1 - (bottom - top)) / 2;
		_mm_store_si128((__m128i *)(void *)p->valid, _mm_setzero_si128());
	}
	else
	{
		if (left < p->left || right >= p->left + PORT_WIDE_TILE_COLUMNS)
		{
			int to = left - (PORT_WIDE_TILE_COLUMNS - 1 - (right - left)) / 2, by = to - p->left;
			uint32_t lost = ~0u;
			/* the columns the window leaves: those before its new first, or
			   from its new end on */
			if (by > -PORT_WIDE_TILE_COLUMNS && by < PORT_WIDE_TILE_COLUMNS)
			{
				unsigned first = (unsigned)(by > 0 ? p->left : to) % PORT_WIDE_TILE_COLUMNS;
				lost = (1u << (by > 0 ? by : -by)) - 1;
				lost = lost << first | lost >> ((32 - first) & 31);
			}
			for (k = 0; k < PORT_WIDE_TILE_ROWS; k++)
				p->valid[k] &= ~lost;
			p->left = to;
		}
		if (top < p->top || bottom >= p->top + PORT_WIDE_TILE_ROWS)
		{
			int to = top - (PORT_WIDE_TILE_ROWS - 1 - (bottom - top)) / 2, by = to - p->top;
			for (k = 0; k < PORT_WIDE_TILE_ROWS; k++)
				if (by >= PORT_WIDE_TILE_ROWS || by <= -PORT_WIDE_TILE_ROWS || (by > 0 ? k < by : k >= PORT_WIDE_TILE_ROWS + by))
					p->valid[(unsigned)(p->top + k) % PORT_WIDE_TILE_ROWS] = 0;
			p->top = to;
		}
	}
#ifdef PORT_WIDE_HALVES
	x[0] = PORT_M(and_si256)(span[0], columns);
	x[1] = PORT_M(and_si256)(span[1], columns);
	bits = port_halves_bothi(_mm_or_si128(port_halves_bit(port_halves_lowi(x[0])), port_halves_bit(port_halves_lowi(x[1]))),
		_mm_or_si128(port_halves_bit(port_halves_highi(x[0])), port_halves_bit(port_halves_highi(x[1]))));
#else
	bits = PORT_M(or_si256)(PORT_M(sllv_epi32)(one, PORT_M(and_si256)(span[0], columns)),
		PORT_M(sllv_epi32)(one, PORT_M(and_si256)(span[1], columns)));
#endif
	for (row = top; row <= bottom; row++)
	{
		__m256i at = PORT_M(set1_epi32)(row);
		__m256i here = PORT_M(and_si256)(bits, PORT_M(or_si256)(PORT_M(cmpeq_epi32)(span[2], at), PORT_M(cmpeq_epi32)(span[3], at)));
		__m128i half = _mm_or_si128(PORT_M(castsi256_si128)(here), PORT_M(extracti128_si256)(here, 1));
		unsigned place = (unsigned)row % PORT_WIDE_TILE_ROWS;
		uint32_t need, missing;
		BYTE const *blocks;
		half = _mm_or_si128(half, _mm_shuffle_epi32(half, 0x4e));
		half = _mm_or_si128(half, _mm_shuffle_epi32(half, 0xb1));
		need = (uint32_t)_mm_cvtsi128_si32(half);
		missing = need & ~p->valid[place];
		blocks = l->s.bits + (size_t)((DWORD)row & down) * l->s.pitch;
		for (; missing; missing &= missing - 1)
		{
			unsigned column = (unsigned)__builtin_ctz(missing);
			DWORD x = (DWORD)(p->left + (int)((column - (unsigned)p->left) % PORT_WIDE_TILE_COLUMNS));
			port_wide_block_at(blocks + (size_t)(x & across) * block_bytes, kind, place * PORT_WIDE_TILE_COLUMNS + column, p);
		}
		p->valid[place] |= need;
	}
	return 1;
}

#ifdef PORT_WIDE_HALVES
/* the bytes of one of a register's four words a lane, by the low two bits
   of the lane's number */
static inline __attribute__((always_inline)) __m128i PORT_W(row_picks)(__m128i at)
{
	at = _mm_shuffle_epi8(_mm_slli_epi32(_mm_and_si128(at, _mm_set1_epi32(3)), 2),
		_mm_setr_epi8(0, 0, 0, 0, 4, 4, 4, 4, 8, 8, 8, 8, 12, 12, 12, 12));
	return _mm_add_epi8(at, _mm_set1_epi32(0x03020100));
}
#endif

/* the texels eight pixels of one level weigh, a corner a vector (WORDS: x0
   y0, x1 y0, x0 y1, x1 y1): X0 and X1 their columns, Y0 and Y1 their rows,
   counted on past the level's side where it wraps. A column and the next
   are side by side in the tile whatever block they are in, so each
   pixel's two pairs are two loads (a lane whose X1 is its X0, held at the
   level's edge, gets the texel after it: its weight is 0). 0: the tile
   cannot hold the span's blocks */
static inline __attribute__((always_inline)) int PORT_W(blocks_beside)(struct port_plan_level const *l,
	int kind, struct port_wide_tile *p, __m256i x0, __m256i x1, __m256i y0, __m256i y1, __m256 words[4])
{
	__m256i span[4], valid, away, column, one = PORT_M(set1_epi32)(1), columns = PORT_M(set1_epi32)(PORT_WIDE_TILE_COLUMNS - 1);
	int __attribute__((aligned(32))) from[2][8];
	uint32_t const *texels = p->texels[0];
	int row;
	span[0] = PORT_M(srai_epi32)(x0, 2);
	span[1] = PORT_M(srai_epi32)(x1, 2);
	span[2] = PORT_M(srai_epi32)(y0, 2);
	span[3] = PORT_M(srai_epi32)(y1, 2);
	away = PORT_M(set1_epi32)(p->left);
	away = PORT_M(andnot_si256)(columns, PORT_M(or_si256)(PORT_M(sub_epi32)(span[0], away), PORT_M(sub_epi32)(span[1], away)));
	column = PORT_M(set1_epi32)(p->top);
	column = PORT_M(or_si256)(PORT_M(sub_epi32)(span[2], column), PORT_M(sub_epi32)(span[3], column));
	away = PORT_M(or_si256)(away, PORT_M(andnot_si256)(PORT_M(set1_epi32)(PORT_WIDE_TILE_ROWS - 1), column));
	/* the bits of each pixel's blocks: its two rows' words, at its two
	   columns (the permute reads its row's two low bits) */
#ifdef PORT_WIDE_HALVES
	{
		/* (no shift by a number a lane here: the columns' bits made, and
		   none of them missing) */
		__m128i const held = _mm_load_si128((__m128i const *)(void const *)p->valid);
		__m128i const both[2] = { port_halves_lowi(columns), port_halves_highi(columns) };
		__m128i lost[2];
		for (row = 0; row < 2; row++)
		{
			__m128i const bits = _mm_or_si128(port_halves_bit(_mm_and_si128(((__m128i const *)&span[0])[row], both[row])),
				port_halves_bit(_mm_and_si128(((__m128i const *)&span[1])[row], both[row])));
			__m128i const above = _mm_shuffle_epi8(held, PORT_W(row_picks)(((__m128i const *)&span[2])[row]));
			__m128i const below = _mm_shuffle_epi8(held, PORT_W(row_picks)(((__m128i const *)&span[3])[row]));
			lost[row] = _mm_andnot_si128(_mm_and_si128(above, below), bits);
		}
		valid = port_halves_bothi(lost[0], lost[1]);
	}
#define PORT_WIDE_HELD(valid) PORT_M(testz_si256)(valid, valid)
#else
	valid = PORT_M(broadcastsi128_si256)(_mm_load_si128((__m128i const *)(void const *)p->valid));
	valid = PORT_M(castps_si256)(PORT_M(and_ps)(PORT_M(permutevar_ps)(PORT_M(castsi256_ps)(valid), span[2]),
		PORT_M(permutevar_ps)(PORT_M(castsi256_ps)(valid), span[3])));
	valid = PORT_M(and_si256)(PORT_M(srlv_epi32)(valid, PORT_M(and_si256)(span[0], columns)),
		PORT_M(srlv_epi32)(valid, PORT_M(and_si256)(span[1], columns)));
#define PORT_WIDE_HELD(valid) PORT_M(testc_si256)(valid, one)
#endif
	if (__builtin_expect(p->level != l || !PORT_M(testz_si256)(away, away) || !PORT_WIDE_HELD(valid), 0))
		if (!PORT_W(tile_have)(p, l, kind, span))
			return 0;
#undef PORT_WIDE_HELD
	(void)one;
	column = PORT_M(and_si256)(x0, PORT_M(set1_epi32)(4 * PORT_WIDE_TILE_COLUMNS - 1));
	away = PORT_M(set1_epi32)(4 * PORT_WIDE_TILE_ROWS - 1);
	valid = PORT_M(set1_epi32)(PORT_WIDE_TILE_ROW);
	PORT_M(store_si256)((__m256i *)(void *)from[0], PORT_M(add_epi32)(PORT_M(mullo_epi16)(PORT_M(and_si256)(y0, away), valid), column));
	PORT_M(store_si256)((__m256i *)(void *)from[1], PORT_M(add_epi32)(PORT_M(mullo_epi16)(PORT_M(and_si256)(y1, away), valid), column));
	/* (the compiler would take the places out of the vectors again, two
	   steps each, where a load is one) */
	__asm__ volatile("" : "+m"(from));
	for (row = 0; row < 2; row++)
	{
		int const *f = from[row];
#define PORT_WIDE_PAIRS(a, b) _mm_shuffle_ps(_mm_loadu_ps((float const *)(void const *)(texels + f[a])), \
	_mm_loadu_ps((float const *)(void const *)(texels + f[b] - 2)), _MM_SHUFFLE(3, 2, 1, 0))
		__m256 first = PORT_M(insertf128_ps)(PORT_M(castps128_ps256)(PORT_WIDE_PAIRS(0, 1)), PORT_WIDE_PAIRS(4, 5), 1);
		__m256 second = PORT_M(insertf128_ps)(PORT_M(castps128_ps256)(PORT_WIDE_PAIRS(2, 3)), PORT_WIDE_PAIRS(6, 7), 1);
#undef PORT_WIDE_PAIRS
		words[2 * row] = PORT_M(shuffle_ps)(first, second, 0x88);
		words[2 * row + 1] = PORT_M(shuffle_ps)(first, second, 0xdd);
	}
	return 1;
}

/* port_wide_spread of eight coordinates' low bits (four bits at a time by
   a table of sixteen), and their other bits above */
static inline __attribute__((always_inline)) __m256i PORT_W(spread_places)(__m256i v, __m256i mask,
	__m128i common, int down)
{
	__m256i low = PORT_M(and_si256)(v, mask), spread;
	spread = PORT_M(or_si256)(PORT_M(and_si256)(low, PORT_M(set1_epi32)(0xf)), PORT_M(or_si256)(
		PORT_M(slli_epi32)(PORT_M(and_si256)(low, PORT_M(set1_epi32)(0xf0)), 4),
		PORT_M(slli_epi32)(PORT_M(and_si256)(low, PORT_M(set1_epi32)(0xf00)), 8)));
	spread = PORT_M(shuffle_epi8)(PORT_M(broadcastsi128_si256)(_mm_setr_epi8(0, 1, 4, 5, 16, 17, 20, 21, 64, 65, 68, 69, 80,
		81, 84, 85)), spread);
	if (down)
		spread = PORT_M(add_epi32)(spread, spread);
	return PORT_M(or_si256)(spread, PORT_M(sll_epi32)(PORT_M(andnot_si256)(mask, v), common));
}

/* port_wide_fetch_swizzled for eight pixels of one level: their places at
   once, then the texels as they are, made words four at a time */
static inline __attribute__((always_inline)) void PORT_W(fetch_swizzled)(
	struct port_plan_level const *l, struct port_wide_places const *at, uint32_t t[][4], int kind)
{
	struct port_sampler const *s = &l->s;
	DWORD bytes = port_wide_bytes(kind);
	__m256i mask = PORT_M(set1_epi32)((int)l->swizzle_mask), x0, x1, y0, y1;
	__m128i common = _mm_cvtsi32_si128((int)l->swizzle_common);
	uint32_t __attribute__((aligned(32))) from[4][8];
	BYTE const *bits = s->bits;
	unsigned lane;
	x0 = PORT_W(spread_places)(PORT_M(load_si256)((__m256i const *)(void const *)at->x0), mask, common, 0);
	x1 = PORT_W(spread_places)(PORT_M(load_si256)((__m256i const *)(void const *)at->x1), mask, common, 0);
	y0 = PORT_W(spread_places)(PORT_M(load_si256)((__m256i const *)(void const *)at->y0), mask, common, 1);
	y1 = PORT_W(spread_places)(PORT_M(load_si256)((__m256i const *)(void const *)at->y1), mask, common, 1);
	PORT_M(store_si256)((__m256i *)(void *)from[0], PORT_M(or_si256)(x0, y0));
	PORT_M(store_si256)((__m256i *)(void *)from[1], PORT_M(or_si256)(x1, y0));
	PORT_M(store_si256)((__m256i *)(void *)from[2], PORT_M(or_si256)(x0, y1));
	PORT_M(store_si256)((__m256i *)(void *)from[3], PORT_M(or_si256)(x1, y1));
	for (lane = 0; lane < 8; lane++)
	{
		__m128i four;
		uint32_t v[4];
		unsigned k;
		for (k = 0; k < 4; k++)
		{
			BYTE const *p = bits + from[k][lane] * bytes;
			if (kind == PORT_TEXEL_P8 || kind == PORT_TEXEL_ARGB4444)
				v[k] = port_wide_word(s, kind, p);
			else if (bytes == 4)
				memcpy(&v[k], p, sizeof(v[k]));
			else
				v[k] = bytes == 2 ? p[0] | ((uint32_t)p[1] << 8) : p[0];
		}
		four = _mm_setr_epi32((int)v[0], (int)v[1], (int)v[2], (int)v[3]);
		switch (kind)
		{
		case PORT_TEXEL_XRGB8888: four = _mm_or_si128(four, _mm_set1_epi32((int)0xff000000u)); break;
		case PORT_TEXEL_Y8:
			four = _mm_or_si128(_mm_shuffle_epi8(four, _mm_setr_epi8(0, 0, 0, -1, 4, 4, 4, -1, 8, 8, 8, -1, 12, 12, 12, -1)),
				_mm_set1_epi32((int)0xff000000u));
			break;
		case PORT_TEXEL_AY8:
			four = _mm_shuffle_epi8(four, _mm_setr_epi8(0, 0, 0, 0, 4, 4, 4, 4, 8, 8, 8, 8, 12, 12, 12, 12));
			break;
		case PORT_TEXEL_A8: four = _mm_or_si128(_mm_slli_epi32(four, 24), _mm_set1_epi32(0xffffff)); break;
		case PORT_TEXEL_A8Y8:
			four = _mm_shuffle_epi8(four, _mm_setr_epi8(0, 0, 0, 1, 4, 4, 4, 5, 8, 8, 8, 9, 12, 12, 12, 13));
			break;
		default: break;
		}
		_mm_store_si128((__m128i *)(void *)t[lane], four);
	}
}

/* the texels eight pixels weigh, of a kept level (as
   PORT_W(blocks_beside)'s WORDS): columns X0 and the ones after them,
   rows Y0 and Y1, inside the level */
static inline __attribute__((always_inline)) void PORT_W(kept_beside)(struct port_kept_level const *k,
	__m256i x0, __m256i y0, __m256i y1, __m256 words[4])
{
	int __attribute__((aligned(32))) from[2][8];
	uint32_t const *texels = k->texels;
	__m256i by = PORT_M(set1_epi32)((int)k->row);
	int row;
	/* (a row's number and a row's length fit 16 bits with their signs) */
	PORT_M(store_si256)((__m256i *)(void *)from[0], PORT_M(add_epi32)(PORT_M(madd_epi16)(y0, by), x0));
	PORT_M(store_si256)((__m256i *)(void *)from[1], PORT_M(add_epi32)(PORT_M(madd_epi16)(y1, by), x0));
	__asm__ volatile("" : "+m"(from));
	for (row = 0; row < 2; row++)
	{
		int const *f = from[row];
#define PORT_WIDE_PAIRS(a, b) _mm_shuffle_ps(_mm_loadu_ps((float const *)(void const *)(texels + f[a])), \
	_mm_loadu_ps((float const *)(void const *)(texels + f[b] - 2)), _MM_SHUFFLE(3, 2, 1, 0))
		__m256 first = PORT_M(insertf128_ps)(PORT_M(castps128_ps256)(PORT_WIDE_PAIRS(0, 1)), PORT_WIDE_PAIRS(4, 5), 1);
		__m256 second = PORT_M(insertf128_ps)(PORT_M(castps128_ps256)(PORT_WIDE_PAIRS(2, 3)), PORT_WIDE_PAIRS(6, 7), 1);
#undef PORT_WIDE_PAIRS
		words[2 * row] = PORT_M(shuffle_ps)(first, second, 0x88);
		words[2 * row + 1] = PORT_M(shuffle_ps)(first, second, 0xdd);
	}
}

/* the same where the eight pixels all read one row (one Y0 and one Y1),
   within eight columns, as three in ten of a level's reads do: a row's
   eight texels in one load, put in the pixels' order by one step, in place
   of a load a pixel and row. (A load may start in a row's last texels: the
   level's memory goes on for 32 past the last row.) 0: another span */
static inline __attribute__((always_inline)) int PORT_W(kept_rows)(struct port_kept_level const *k,
	__m256i x0, __m256i y0, __m256i y1, __m256 words[4])
{
	int from = ((__v8si)x0)[0], to = ((__v8si)x0)[7];
	__m256i base, away, first, last;
	float const *above, *below;
	from = from < to ? from : to;
	base = PORT_M(sub_epi32)(x0, PORT_M(set1_epi32)(from));
	first = PORT_M(xor_si256)(y0, PORT_M(broadcastd_epi32)(PORT_M(castsi256_si128)(y0)));
	last = PORT_M(xor_si256)(y1, PORT_M(broadcastd_epi32)(PORT_M(castsi256_si128)(y1)));
	away = PORT_M(or_si256)(PORT_M(srli_epi32)(base, 3), PORT_M(or_si256)(first, last));
	if (!PORT_M(testz_si256)(away, away))
		return 0;
	above = (float const *)(void const *)(k->texels + (size_t)(DWORD)((__v8si)y0)[0] * k->row + from);
	below = (float const *)(void const *)(k->texels + (size_t)(DWORD)((__v8si)y1)[0] * k->row + from);
	words[0] = PORT_M(permutevar8x32_ps)(PORT_M(loadu_ps)(above), base);
	words[1] = PORT_M(permutevar8x32_ps)(PORT_M(loadu_ps)(above + 1), base);
	words[2] = PORT_M(permutevar8x32_ps)(PORT_M(loadu_ps)(below), base);
	words[3] = PORT_M(permutevar8x32_ps)(PORT_M(loadu_ps)(below + 1), base);
	return 1;
}

/* the texel each of eight pixels reads of it alone */
static inline __attribute__((always_inline)) __m256 PORT_W(kept_one)(struct port_kept_level const *k,
	__m256i x, __m256i y)
{
	int __attribute__((aligned(32))) f[8];
	uint32_t const *t = k->texels;
	PORT_M(store_si256)((__m256i *)(void *)f, PORT_M(add_epi32)(PORT_M(madd_epi16)(y, PORT_M(set1_epi32)((int)k->row)), x));
	__asm__ volatile("" : "+m"(f));
	return PORT_M(castsi256_ps)(PORT_M(inserti128_si256)(PORT_M(castsi128_si256)(_mm_setr_epi32((int)t[f[0]], (int)t[f[1]],
		(int)t[f[2]], (int)t[f[3]])), _mm_setr_epi32((int)t[f[4]], (int)t[f[5]], (int)t[f[6]], (int)t[f[7]]), 1));
}

/* eight texels at the places AT (counted in texels) of a swizzled level,
   as words: 32-bit ones, a palette's or a grey */
static inline __attribute__((always_inline)) __m256 PORT_W(texels_at)(struct port_sampler const *s,
	int kind, __m256i places)
{
	int __attribute__((aligned(32))) at[8];
	BYTE const *bits = s->bits;
	__m256i words;
	PORT_M(store_si256)((__m256i *)(void *)at, places);
	__asm__ volatile("" : "+m"(at));
#define PORT_WIDE_EACH(one) PORT_M(inserti128_si256)(PORT_M(castsi128_si256)(_mm_setr_epi32((int)one(0), (int)one(1), (int)one(2), \
	(int)one(3))), _mm_setr_epi32((int)one(4), (int)one(5), (int)one(6), (int)one(7)), 1)
#define PORT_WIDE_WORD_AT(lane) (((uint32_t const *)(void const *)bits)[at[lane]])
#define PORT_WIDE_INDEX_AT(lane) (s->palette[bits[at[lane]]])
#define PORT_WIDE_BYTE_AT(lane) (bits[at[lane]])
	switch (kind)
	{
	case PORT_TEXEL_P8: words = PORT_WIDE_EACH(PORT_WIDE_INDEX_AT); break;
	case PORT_TEXEL_Y8:
		words = PORT_M(or_si256)(PORT_M(shuffle_epi8)(PORT_WIDE_EACH(PORT_WIDE_BYTE_AT), PORT_M(broadcastsi128_si256)(
			_mm_setr_epi8(0, 0, 0, -1, 4, 4, 4, -1, 8, 8, 8, -1, 12, 12, 12, -1))), PORT_M(set1_epi32)((int)0xff000000u));
		break;
	case PORT_TEXEL_XRGB8888: words = PORT_M(or_si256)(PORT_WIDE_EACH(PORT_WIDE_WORD_AT), PORT_M(set1_epi32)((int)0xff000000u)); break;
	default: words = PORT_WIDE_EACH(PORT_WIDE_WORD_AT); break;   /* PORT_TEXEL_ARGB8888 */
	}
#undef PORT_WIDE_EACH
#undef PORT_WIDE_WORD_AT
#undef PORT_WIDE_INDEX_AT
#undef PORT_WIDE_BYTE_AT
	return PORT_M(castsi256_ps)(words);
}

/* the readers for eight pixels */
#define PORT_WIDE_SWIZZLED_EIGHT(name, kind) \
	static void PORT_W(swizzled_##name)(PORT_WIDE_TAKES) \
	{ \
		if (how == 2 && __atomic_load_n(&levels[0]->kept, __ATOMIC_ACQUIRE) == port_kept_none) \
			PORT_W(fetch_swizzled)(levels[0], at, t, kind); \
		else \
			port_wide_swizzled_##name(levels, at, how, tiles, t, lanes); \
	}

PORT_WIDE_SWIZZLED_EIGHT(argb8888, PORT_TEXEL_ARGB8888)
PORT_WIDE_SWIZZLED_EIGHT(xrgb8888, PORT_TEXEL_XRGB8888)
PORT_WIDE_SWIZZLED_EIGHT(argb4444, PORT_TEXEL_ARGB4444)
PORT_WIDE_SWIZZLED_EIGHT(y8, PORT_TEXEL_Y8)
PORT_WIDE_SWIZZLED_EIGHT(ay8, PORT_TEXEL_AY8)
PORT_WIDE_SWIZZLED_EIGHT(a8, PORT_TEXEL_A8)
PORT_WIDE_SWIZZLED_EIGHT(a8y8, PORT_TEXEL_A8Y8)
PORT_WIDE_SWIZZLED_EIGHT(p8, PORT_TEXEL_P8)

static port_wide_fetch PORT_W(fetch_of)(int read, int kind)
{
	if (read != PORT_PLAN_READ_SWIZZLED)
		return NULL;
	switch (kind)
	{
	case PORT_TEXEL_ARGB8888: return PORT_W(swizzled_argb8888);
	case PORT_TEXEL_XRGB8888: return PORT_W(swizzled_xrgb8888);
	case PORT_TEXEL_ARGB4444: return PORT_W(swizzled_argb4444);
	case PORT_TEXEL_Y8: return PORT_W(swizzled_y8);
	case PORT_TEXEL_AY8: return PORT_W(swizzled_ay8);
	case PORT_TEXEL_A8: return PORT_W(swizzled_a8);
	case PORT_TEXEL_A8Y8: return PORT_W(swizzled_a8y8);
	case PORT_TEXEL_P8: return PORT_W(swizzled_p8);
	default: return NULL;
	}
}

/* the texels of a span whose lanes read one row of the level (two where
   they weigh four texels), at most eight columns apart, from a level that
   is rows of 32-bit texels: a full-screen pass reading another target, or
   one as large or larger. Each corner's eight texels are one load and one
   shuffle; no lane takes its own four, so none are turned to a corner a
   vector after. The eight words loaded lie in the row (its last eight
   where the lanes end there). 0: the span is none of these */
static inline __attribute__((always_inline)) int PORT_W(beside)(struct port_plan_level const *l,
	__m256i x0, __m256i x1, __m256i y0, __m256i y1, int point, int kind, wide_vec words[4])
{
	__m256i base, away, base1, all = PORT_M(set1_epi32)(kind == 2 ? (int)0xff000000u : 0);
	int last = l->wide_b[0] - 7, from = ((wide_ivec)x0)[0], to = ((wide_ivec)x0)[7], from1 = 0;
	BYTE const *row = l->s.bits + (DWORD)((wide_ivec)y0)[0] * l->s.pitch, *below = row;
	if (last < 0)
		return 0;
	from = from < to ? from : to;
	from = from < last ? from : last;
	base = PORT_M(set1_epi32)(from);
	away = PORT_M(or_si256)(PORT_M(srli_epi32)(PORT_M(sub_epi32)(x0, base), 3), PORT_M(xor_si256)(y0,
		PORT_M(broadcastd_epi32)(PORT_M(castsi256_si128)(y0))));
	if (!point)
	{
		from1 = ((wide_ivec)x1)[0];
		to = ((wide_ivec)x1)[7];
		from1 = from1 < to ? from1 : to;
		from1 = from1 < last ? from1 : last;
		base1 = PORT_M(set1_epi32)(from1);
		away = PORT_M(or_si256)(away, PORT_M(or_si256)(PORT_M(srli_epi32)(PORT_M(sub_epi32)(x1, base1), 3), PORT_M(xor_si256)(y1,
			PORT_M(broadcastd_epi32)(PORT_M(castsi256_si128)(y1)))));
		below = l->s.bits + (DWORD)((wide_ivec)y1)[0] * l->s.pitch;
		x1 = PORT_M(sub_epi32)(x1, base1);
	}
	if (!PORT_M(testz_si256)(away, away))
		return 0;
	x0 = PORT_M(sub_epi32)(x0, base);
#define PORT_WIDE_BESIDE(line, first, which) ((wide_vec)PORT_M(or_si256)(all, PORT_M(permutevar8x32_epi32)( \
	PORT_M(loadu_si256)((__m256i const *)(void const *)((line) + (size_t)(first) * 4)), which)))
	words[0] = PORT_WIDE_BESIDE(row, from, x0);
	if (!point)
	{
		words[1] = PORT_WIDE_BESIDE(row, from1, x1);
		words[2] = PORT_WIDE_BESIDE(below, from, x0);
		words[3] = PORT_WIDE_BESIDE(below, from1, x1);
	}
#undef PORT_WIDE_BESIDE
	return 1;
}
#endif

/* the lanes' reads of their levels at U, V (fractions of the size, or
   texels), weighed (LINEAR: a mask of the lanes that weigh four texels;
   the others read the nearest), into four parts a lane each. VOLUME: a
   volume's, at U, V and W, eight texels in two slices. The lanes read by
   themselves (a bit each) */
PORT_W_INLINE int PORT_W(level)(struct port_plan_texture const *t, struct port_plan_level const *const levels[],
	wide_vec u, wide_vec v, wide_vec w, wide_ivec linear, int linear_bits, unsigned band, DWORD stage, wide_vec out[4],
	int volume)
{
	struct port_plan_level const *l = levels[0];
	/* (PORT_W(floor) is right far past the 2^23 from which every float is
	   whole) */
	wide_vec a, b, d = port_w_splat(0.0f), fu, fv, fw = d,
		most = port_w_splat(volume || (t->edges & 4) ? 8388608.0f : PORT_WIDE_LANES == 8 ? __builtin_inff() : 2147483648.0f);
	wide_ivec i, j, k = { 0 }, inside, last_x, last_y, last_z = { 0 };
	struct port_wide_places at;
	uint32_t __attribute__((aligned(32))) texels[2 * PORT_WIDE_MOST_LANES][4];
	int odd, out_of, part, lane, same, past = 0, weighs_any = linear_bits;
	unsigned long long border = 0;
	wide_ivec left[8];   /* (a volume's second slice's in the last four) */
	wide_vec words[4];
	size_t differ = 0;
	for (lane = 1; lane < PORT_WIDE_LANES; lane++)
		differ |= (size_t)levels[lane] ^ (size_t)l;
	same = !differ;
	wide_ivec wrap_u, wrap_v, wrap_w = { 0 };
	if (same)
	{
		u *= port_w_splat(l->wide_a[0]);
		v *= port_w_splat(l->wide_a[1]);
		wrap_u = port_w_splati(l->wrap_u);
		wrap_v = port_w_splati(l->wrap_v);
		last_x = port_w_splati(l->wide_b[0]);
		last_y = port_w_splati(l->wide_b[1]);
		if (volume)
		{
			w *= port_w_splat(l->wide_c[0]);
			last_z = port_w_splati(l->wide_b[2]);
			wrap_w = port_w_splati(l->wide_b[3]);
		}
	}
	else
	{
		wide_vec n[4];
		PORT_W(turn)(levels, offsetof(struct port_plan_level, wide_a), n);
		u *= n[0];
		v *= n[1];
		wrap_u = (wide_ivec)n[2];
		wrap_v = (wide_ivec)n[3];
		PORT_W(turn)(levels, offsetof(struct port_plan_level, wide_b), n);
		last_x = (wide_ivec)n[0];
		last_y = (wide_ivec)n[1];
		if (volume)
		{
			last_z = (wide_ivec)n[2];
			wrap_w = (wide_ivec)n[3];
			PORT_W(turn)(levels, offsetof(struct port_plan_level, wide_c), n);
			w *= n[0];
		}
	}
	fu = u;
	fv = v;
	fw = w;
	if (linear_bits)
	{
		wide_vec half = (wide_vec)((wide_ivec)port_w_splat(0.5f) & linear);
		fu = u - half;
		fv = v - half;
		if (volume)
			fw = w - half;
	}
	/* a lane MOST or further from 0, or not a number, is read by itself,
	   below */
	inside = ((wide_vec)((wide_ivec)fu & 0x7fffffff) < most) & ((wide_vec)((wide_ivec)fv & 0x7fffffff) < most);
	if (volume)
		inside &= (wide_vec)((wide_ivec)fw & 0x7fffffff) < most;
	odd = port_w_bits(inside) ^ PORT_W_ALL;
	/* a wrapped level whose size is a power of two: the low bits */
	i = PORT_W(floor)(fu, &a) & wrap_u;
	j = PORT_W(floor)(fv, &b) & wrap_v;
	if (volume)
		k = PORT_W(floor)(fw, &d) & wrap_w;
	if (linear_bits != PORT_W_ALL)
	{
		a = (wide_vec)((wide_ivec)a & linear);
		b = (wide_vec)((wide_ivec)b & linear);
		if (volume)
			d = (wide_vec)((wide_ivec)d & linear);
	}
	/* every lane on its first texel's centre, as a pass that copies pixel for
	   pixel: that texel alone is read (a lane read by itself, below, still
	   weighs its four). Asked for 32-bit texels in rows alone, as such a
	   pass reads: the others' meshes would pay for it */
	if (!volume && t->rows_words && weighs_any && PORT_W(none)((wide_vec)((wide_ivec)a | (wide_ivec)b)))
		weighs_any = 0;
	if (__builtin_expect(!t->edges, 1))
	{
		/* wrapped above, or held at the level's edges (a lane read by
		   itself anywhere inside) */
		*(wide_ivec *)at.x0 = PORT_W(hold)(i, last_x);
		*(wide_ivec *)at.y0 = PORT_W(hold)(j, last_y);
		*(wide_ivec *)at.x1 = PORT_W(hold)((i + 1) & wrap_u, last_x);
		*(wide_ivec *)at.y1 = PORT_W(hold)((j + 1) & wrap_v, last_y);
		if (volume)
		{
			*(wide_ivec *)at.z0 = PORT_W(hold)(k, last_z);
			*(wide_ivec *)at.z1 = PORT_W(hold)((k + 1) & wrap_w, last_z);
		}
	}
	else if (!(t->edges & 4))
	{
		/* the border along any side: the places held inside as above, and
		   the texels it leaves out as masks (LEFT); a span with every
		   texel left out reads none: the border's own parts, which weighed
		   with each other are themselves */
		wide_ivec on_u = port_w_splati(-(t->edges & 1)), on_v = port_w_splati(-(t->edges >> 1 & 1)), x[2], y[2], all;
		for (part = 0; part < 2; part++)
		{
			wide_ivec to_x = (i + part) & wrap_u, to_y = (j + part) & wrap_v;
			x[part] = PORT_W(hold)(to_x, last_x);
			y[part] = PORT_W(hold)(to_y, last_y);
			*(wide_ivec *)(part ? at.x1 : at.x0) = x[part];
			*(wide_ivec *)(part ? at.y1 : at.y0) = y[part];
			x[part] = (x[part] != to_x) & on_u;
			y[part] = (y[part] != to_y) & on_v;
		}
		left[0] = x[0] | y[0];
		left[1] = x[1] | y[0];
		left[2] = x[0] | y[1];
		left[3] = x[1] | y[1];
		all = left[0] & left[1] & left[2] & left[3];
		past = port_w_bits(left[0] | left[1] | left[2] | left[3]);
		if (volume)
		{
			wide_ivec on_w = port_w_splati(-(t->edges >> 3)), next = (k + 1) & wrap_w, z0 = PORT_W(hold)(k, last_z);
			wide_ivec z1 = PORT_W(hold)(next, last_z);
			*(wide_ivec *)at.z0 = z0;
			*(wide_ivec *)at.z1 = z1;
			z0 = (z0 != k) & on_w;
			z1 = (z1 != next) & on_w;
			for (part = 0; part < 4; part++)
			{
				left[4 + part] = left[part] | z1;
				left[part] |= z0;
			}
			all |= z0 & z1;
			past |= port_w_bits(z0 | z1);
		}
		if (past && (port_w_bits(weighs_any ? all : left[0]) | odd) == PORT_W_ALL)
		{
			wide_ivec word = port_w_splati((int)l->s.border);
			for (part = 0; part < 4; part++)
				out[part] = PORT_W(part)(PORT_W(byte_of)(word, part));
			goto alone;
		}
	}
	else
	{
		*(wide_ivec *)at.x0 = i;
		*(wide_ivec *)at.y0 = j;
		*(wide_ivec *)at.x1 = i + 1;
		*(wide_ivec *)at.y1 = j + 1;
		/* the texels inside the level; a lane at its edge takes each
		   coordinate through the address mode */
		inside = (i > -1) & (j > -1) & (i < last_x) & (j < last_y);
		if (volume)
		{
			*(wide_ivec *)at.z0 = k;
			*(wide_ivec *)at.z1 = k + 1;
			inside &= (k > -1) & (k < last_z);
		}
		out_of = port_w_bits(inside) ^ PORT_W_ALL;
		if (out_of | odd)
			border = port_wide_edges(levels, &at, (unsigned)(out_of | odd), (unsigned)odd, volume);
	}
#if PORT_WIDE_LANES == 8
	if (!volume && same && t->rows_words && PORT_W(beside)(l, *(__m256i const *)(void const *)at.x0,
			*(__m256i const *)(void const *)at.x1, *(__m256i const *)(void const *)at.y0, *(__m256i const *)(void const *)at.y1,
			!weighs_any, t->rows_words, words))
		goto read;
#endif
	if (volume)
		t->fetch_volume(t, levels, &at, !linear_bits, texels, PORT_WIDE_LANES);
	else
		t->fetch(levels, &at, !weighs_any | same << 1, port_wide_tiles[band][stage], texels, PORT_WIDE_LANES);
	if (__builtin_expect(border != 0, 0))
		for (lane = 0; lane < 8 * PORT_WIDE_LANES; lane++)
			if ((border >> lane) & 1)
				texels[(lane >> 3) + (lane & 4 ? PORT_WIDE_MOST_LANES : 0)][lane & 3] = levels[lane >> 3]->s.border;
	PORT_W(turn_texels)((uint32_t const (*)[4])texels, words);
#if PORT_WIDE_LANES == 8
read:
#endif
	if (past)
		for (part = 0; part < 4; part++)
			words[part] = (wide_vec)(((wide_ivec)words[part] & ~left[part]) | (port_w_splati((int)l->s.border) & left[part]));
	if (!weighs_any)
	{
		wide_ivec word = (wide_ivec)words[0];
		for (part = 0; part < 4; part++)
			out[part] = PORT_W(part)(PORT_W(byte_of)(word, part));
	}
	else
	{
		PORT_W(weigh)(t, (wide_vec const *)words, a, b, out);
		if (volume)
		{
			wide_vec next[4];
			PORT_W(turn_texels)((uint32_t const (*)[4])texels + PORT_WIDE_MOST_LANES, words);
			if (past)
				for (part = 0; part < 4; part++)
					words[part] = (wide_vec)(((wide_ivec)words[part] & ~left[4 + part]) |
						(port_w_splati((int)l->s.border) & left[4 + part]));
			PORT_W(weigh)(t, (wide_vec const *)words, a, b, next);
			for (part = 0; part < 4; part++)
				if ((t->own >> part) & 1)
					out[part] = out[part] + (next[part] - out[part]) * d;
			for (part = 1; part < t->grey; part++)
				out[part] = out[0];
		}
	}
alone:
	if (__builtin_expect(odd, 0))
		for (lane = 0; lane < PORT_WIDE_LANES; lane++)
			if (odd & (1 << lane))
			{
				struct port_plan_level const *own = levels[lane];
				float got[4];
				int weighs = (linear_bits >> lane) & 1;
				if (volume)
					port_sample3(&own->s, u[lane], v[lane], w[lane], weighs, got);
				else
				{
					port_vec read = (weighs ? own->bilinear : own->point)(own, u[lane], v[lane], &port_plan_bands[band],
						stage);
					memcpy(got, &read, sizeof(got));
				}
				for (part = 0; part < 4; part++)
					out[part][lane] = got[part];
			}
	return odd;
}

/* port_plan_sample_levels' (and port_sample_volume's) for the span: each
   lane's levels (BASE: a flat texture's, or its face's), at its level of
   detail; LIVE the lanes whose reads count */
PORT_W_INLINE int PORT_W(sample_of)(struct port_pixel_state const *state, struct port_plan_texture const *t,
	struct port_sampler const *s, struct port_plan_level const *const base[], wide_vec u, wide_vec v, wide_vec w,
	wide_vec lod, int live, unsigned band, DWORD stage, wide_vec out[4], int volume)
{
	wide_ivec minified = lod > port_w_splat(0.0f), all = port_w_splati(-1), first, last, linear;
	int bits = port_w_bits(minified), mag = s->mag_filter == D3DTEXF_LINEAR;
	int min = s->min_filter == D3DTEXF_LINEAR, linear_bits, weighed, part, lane, odd;
	struct port_plan_level const *levels[PORT_WIDE_LANES];
	int __attribute__((aligned(32))) at[PORT_WIDE_LANES];
	wide_vec rest;
	if (!bits)
		return PORT_W(level)(t, base, u, v, w, mag ? all : all ^ all, mag ? PORT_W_ALL : 0, band, stage, out, volume);
	linear = (min ? minified : all ^ all) | (mag ? ~minified : all ^ all);
	linear_bits = (min ? bits : 0) | (mag ? ~bits & PORT_W_ALL : 0);
	lod = (wide_vec)((wide_ivec)lod & minified);
	first = port_w_whole(lod);
	rest = lod - port_w_float(first);
	last = port_w_splati(s->mip_levels - 1);
	/* past the last level, the last; no second level from the last one */
	rest = s->mip_filter == D3DTEXF_LINEAR ? (wide_vec)((wide_ivec)rest & (first < last)) : port_w_splat(0.0f);
	first = (first & (first < last)) | (last & ~(first < last));
	*(wide_ivec *)at = first;
	for (lane = 0; lane < PORT_WIDE_LANES; lane++)
		levels[lane] = base[lane] + at[lane];
	odd = PORT_W(level)(t, levels, u, v, w, linear, linear_bits, band, stage, out, volume);
	weighed = port_w_bits(rest > port_w_splat(0.0f));
	if (weighed)
	{
		wide_vec next[4];
		for (lane = 0; lane < PORT_WIDE_LANES; lane++)
			levels[lane] += (weighed >> lane) & 1;
		odd |= PORT_W(level)(t, levels, u, v, w, linear, linear_bits, band, stage, next, volume);
		for (part = 0; part < 4; part++)
			if ((t->held >> part) & 1)
				out[part] = out[part] + (next[part] - out[part]) * rest;
		state->counts->mip_weighed += (unsigned long)__builtin_popcount((unsigned)(weighed & live));
	}
	return odd;
}

static __attribute__((noinline)) int PORT_W(sample)(struct port_pixel_state const *state,
	struct port_plan_texture const *t, struct port_sampler const *s, struct port_plan_level const *const base[],
	wide_vec const place[3], wide_vec const *lod, int live, unsigned band, DWORD stage, wide_vec out[4])
{
	return PORT_W(sample_of)(state, t, s, base, place[0], place[1], place[1], *lod, live, band, stage, out, 0);
}

static __attribute__((noinline)) int PORT_W(sample_volume)(struct port_pixel_state const *state,
	struct port_plan_texture const *t, struct port_sampler const *s, struct port_plan_level const *const base[],
	wide_vec const place[3], wide_vec const *lod, int live, unsigned band, DWORD stage, wide_vec out[4])
{
	state->counts->volume_lookups += (unsigned long)__builtin_popcount((unsigned)live);
	return PORT_W(sample_of)(state, t, s, base, place[0], place[1], place[2], *lod, live, band, stage, out, 1);
}

#if PORT_WIDE_LANES == 8
/* ---- a flat stage's eight pixels from one level ----

   Most spans read one level in every lane (the next one too where they
   weigh two), from compressed blocks or a palette's indices. PORT_W(level)
   takes any lanes: each lane's level by its address, the four texels of
   each lane together, then turned to a corner a vector. PORT_W(flat)
   takes such a span alone: the level's numbers once, its corners straight
   from the tile's rows (PORT_W(blocks_beside)) or from the indices, and
   the same weighing. It answers 0 before it has counted anything where a
   lane is not so (levels that differ, a border, a side below four texels,
   a coordinate that is no number), and the span goes the other way. A lane
   that does not weigh a second level is read from it all the same, and
   weighs it with 0: its first level's part, whatever the second's. */

/* a byte N's value, N / 255, 2^24 times as large: N three times over is N *
   (2^24 - 1) / 255, a whole number a float holds, and that plus its own
   2^24th part, rounded once, is N / 255 rounded, 2^24 times over
   (port_wide_begin tries all 256). PORT_W(weigh)'s steps on such numbers
   round as on the values themselves, so the scale comes off at the end,
   once a part and not once a texel (PORT_W(flat)) */
static inline __attribute__((always_inline)) void PORT_W(weigh_large)(struct port_plan_texture const *t,
	wide_vec const words[4], wide_vec a, wide_vec b, wide_vec out[4])
{
	int part, k;
	for (part = 0; part < 4; part++)
	{
		wide_vec c[4], top, bottom;
		__m256i thrice;
		if (!((t->own >> part) & 1))
			continue;
		thrice = PORT_M(broadcastsi128_si256)(_mm_load_si128(&port_wide_thrice[part]));
		for (k = 0; k < 4; k++)
		{
			__m256 n = PORT_M(cvtepi32_ps)(PORT_M(shuffle_epi8)((__m256i)words[k], thrice));
			c[k] = (wide_vec)PORT_M(fmadd_ps)(n, PORT_M(set1_ps)(PORT_WIDE_SMALL), n);
		}
		top = c[0] + (c[1] - c[0]) * a;
		bottom = c[2] + (c[3] - c[2]) * a;
		out[part] = top + (bottom - top) * b;
	}
}

/* one level's part of it: the parts at U, V into OUT, 2^24 times as large;
   0: the other way */
static inline __attribute__((always_inline)) int PORT_W(flat_level)(struct port_plan_texture const *t,
	struct port_plan_level const *l, wide_vec u, wide_vec v, wide_ivec linear, int linear_bits, unsigned band, DWORD stage,
	wide_vec out[4], int flat)
{
	/* any number: past 2^23 a coordinate is whole, so its weight is 0, and
	   one no 32-bit whole number holds gives the lowest, as
	   port_texel_whole's (the figures' fog in the menus reads its texture's
	   last row at 10 million texels and more) */
	wide_vec a, b, most = port_w_splat(__builtin_inff()), words[4];
	wide_ivec x0, y0, x1, y1, held;
	struct port_kept_level const *kept;
	int part;
	u *= port_w_splat(l->wide_a[0]);
	v *= port_w_splat(l->wide_a[1]);
	if (linear_bits)
	{
		wide_vec half = (wide_vec)((wide_ivec)port_w_splat(0.5f) & linear);
		u -= half;
		v -= half;
	}
	if (port_w_bits(((wide_vec)((wide_ivec)u & 0x7fffffff) < most) & ((wide_vec)((wide_ivec)v & 0x7fffffff) < most)) !=
			PORT_W_ALL || (flat == 1 && ((l->wrap_u & l->wrap_v) & 3) != 3))
		return 0;
	x0 = PORT_W(floor)(u, &a);
	y0 = PORT_W(floor)(v, &b);
	if (linear_bits != PORT_W_ALL)
	{
		a = (wide_vec)((wide_ivec)a & linear);
		b = (wide_vec)((wide_ivec)b & linear);
	}
	/* counted on where the level wraps; else held at its edges, where a
	   pixel's two columns may be one: its weight along the row is 0 */
	x1 = x0 + 1;
	y1 = y0 + 1;
	if (l->wrap_u == ~(DWORD)0)
	{
		held = port_w_splati(l->wide_b[0]);
		x0 = PORT_W(hold)(x0, held);
		x1 = PORT_W(hold)(x1, held);
		a = (wide_vec)((wide_ivec)a & (x0 != x1));
	}
	if (l->wrap_v == ~(DWORD)0)
	{
		held = port_w_splati(l->wide_b[1]);
		y0 = PORT_W(hold)(y0, held);
		y1 = PORT_W(hold)(y1, held);
	}
	if (flat == 3)
	{
		x0 &= port_w_splati(l->wrap_u);
		x1 &= port_w_splati(l->wrap_u);
		y0 &= port_w_splati(l->wrap_v);
		y1 &= port_w_splati(l->wrap_v);
		/* (every lane on its first texel's centre, as a pass that copies
		   pixel for pixel: that texel alone) */
		if (linear_bits && PORT_W(none)((wide_vec)((wide_ivec)a | (wide_ivec)b)))
			linear_bits = 0;
		if (!PORT_W(beside)(l, (__m256i)x0, (__m256i)x1, (__m256i)y0, (__m256i)y1, !linear_bits, t->rows_words, words))
			return 0;
		if (!linear_bits)
			goto one;
	}
	else if ((kept = __atomic_load_n(&l->kept, __ATOMIC_ACQUIRE)) != port_kept_none && (kept || (kept = port_kept_of(l)) != NULL) &&
		kept != port_kept_none)
	{
		/* the level's texels kept in rows */
		x0 &= port_w_splati(l->wrap_u);
		y0 &= port_w_splati(l->wrap_v);
		y1 &= port_w_splati(l->wrap_v);
		if (!linear_bits)
		{
			words[0] = (wide_vec)PORT_W(kept_one)(kept, (__m256i)x0, (__m256i)y0);
			goto one;
		}
		if (!PORT_W(kept_rows)(kept, (__m256i)x0, (__m256i)y0, (__m256i)y1, (__m256 *)words))
			PORT_W(kept_beside)(kept, (__m256i)x0, (__m256i)y0, (__m256i)y1, (__m256 *)words);
	}
	else if (flat == 2)
	{
		__m256i mask = PORT_M(set1_epi32)((int)l->swizzle_mask), across, down, next;
		__m128i common = _mm_cvtsi32_si128((int)l->swizzle_common);
		int kind = l->s.kind;
		across = PORT_W(spread_places)((__m256i)(x0 & port_w_splati(l->wrap_u)), mask, common, 0);
		down = PORT_W(spread_places)((__m256i)(y0 & port_w_splati(l->wrap_v)), mask, common, 1);
		words[0] = (wide_vec)PORT_W(texels_at)(&l->s, kind, PORT_M(or_si256)(across, down));
		if (!linear_bits)
			goto one;
		next = PORT_W(spread_places)((__m256i)(x1 & port_w_splati(l->wrap_u)), mask, common, 0);
		words[1] = (wide_vec)PORT_W(texels_at)(&l->s, kind, PORT_M(or_si256)(next, down));
		down = PORT_W(spread_places)((__m256i)(y1 & port_w_splati(l->wrap_v)), mask, common, 1);
		words[2] = (wide_vec)PORT_W(texels_at)(&l->s, kind, PORT_M(or_si256)(across, down));
		words[3] = (wide_vec)PORT_W(texels_at)(&l->s, kind, PORT_M(or_si256)(next, down));
	}
	else if (!PORT_W(blocks_beside)(l, l->s.kind, port_wide_tiles[band][stage] + (l->slots >> 2), (__m256i)x0, (__m256i)x1,
			(__m256i)y0, (__m256i)y1, (__m256 *)words))
		return 0;
	PORT_W(weigh_large)(t, (wide_vec const *)words, a, b, out);
	return 1;
one:
	/* one texel a lane */
	for (part = 0; part < 4; part++)
		if ((t->own >> part) & 1)
		{
			__m256 n = PORT_M(cvtepi32_ps)(PORT_M(shuffle_epi8)((__m256i)words[0], PORT_M(broadcastsi128_si256)(
				_mm_load_si128(&port_wide_thrice[part]))));
			out[part] = (wide_vec)PORT_M(fmadd_ps)(n, PORT_M(set1_ps)(PORT_WIDE_SMALL), n);
		}
	return 1;
}

/* PORT_W(flat_level) out of line, for the rarer spans */
static __attribute__((noinline)) int PORT_W(flat_any)(struct port_plan_texture const *t, struct port_plan_level const *l,
	wide_vec u, wide_vec v, wide_ivec linear, int linear_bits, unsigned band, DWORD stage, wide_vec out[4], int flat)
{
	return flat == 1 ? PORT_W(flat_level)(t, l, u, v, linear, linear_bits, band, stage, out, 1) :
		flat == 2 ? PORT_W(flat_level)(t, l, u, v, linear, linear_bits, band, stage, out, 2) :
		PORT_W(flat_level)(t, l, u, v, linear, linear_bits, band, stage, out, 3);
}

/* the parts' scale taken off, and the parts that are copies or 1 */
static inline __attribute__((always_inline)) void PORT_W(flat_end)(struct port_plan_texture const *t, wide_vec out[4])
{
	int part;
	for (part = 0; part < 4; part++)
		if ((t->own >> part) & 1)
			out[part] *= port_w_splat(PORT_WIDE_SMALL);
	for (part = 1; part < t->grey; part++)
		out[part] = out[0];
	if (t->alpha_one)
		out[3] = port_w_splat(1.0f);
}

/* a span whose lanes lie on two levels, one after the other (FIRST: each
   lane's): both read in every lane, and the one after them where a lane on
   the second weighs it, and each lane takes its own two. WEIGHED: the live
   lanes that weigh a second level. 0 where the lanes are further apart, or
   a level's read does not answer */
static __attribute__((noinline)) int PORT_W(flat_two)(struct port_pixel_state const *state,
	struct port_plan_texture const *t, struct port_plan_level const *l, wide_vec u, wide_vec v, wide_ivec linear,
	int linear_bits, wide_ivec first, wide_vec rest, int weighed, unsigned band, DWORD stage, wide_vec out[4], int flat)
{
	wide_vec read[3][4];
	wide_ivec further;
	int part, low = first[0] < first[7] ? first[0] : first[7], any;
	further = first - port_w_splati(low);
	if (port_w_bits((further & ~port_w_splati(1)) != port_w_splati(0)))
		return 0;
	further = further != port_w_splati(0);
	/* (a lane on the last level weighs no other: its REST is 0
	   there, so the third level is one the texture has) */
	any = port_w_bits((wide_vec)(further & (rest > port_w_splat(0.0f))));
	l += low;
	if (!PORT_W(flat_any)(t, l, u, v, linear, linear_bits, band, stage, read[0], flat) ||
		!PORT_W(flat_any)(t, l + 1, u, v, linear, linear_bits, band, stage, read[1], flat) ||
		(any && !PORT_W(flat_any)(t, l + 2, u, v, linear, linear_bits, band, stage, read[2], flat)))
		return 0;
	for (part = 0; part < 4; part++)
		if ((t->own >> part) & 1)
		{
			wide_vec from = port_w_select(further, read[1][part], read[0][part]);
			wide_vec to = any ? port_w_select(further, read[2][part], read[1][part]) : read[1][part];
			out[part] = from + (to - from) * rest;
		}
	state->counts->mip_weighed += (unsigned long)__builtin_popcount((unsigned)weighed);
	PORT_W(flat_end)(t, out);
	return 1;
}

/* PORT_W(sample_of) for a flat stage; FLAT: the stage's kind of read (t->flat) */
static inline __attribute__((always_inline)) int PORT_W(flat_of)(struct port_pixel_state const *state,
	struct port_plan_texture const *t, struct port_sampler const *s, struct port_plan_level const *l, wide_vec u, wide_vec v,
	wide_vec const *level, int live, unsigned band, DWORD stage, wide_vec out[4], int flat)
{
	wide_vec lod = *level, rest, next[4];
	wide_ivec minified = lod > port_w_splat(0.0f), all = port_w_splati(-1), first, last, linear;
	int bits = port_w_bits(minified), mag = s->mag_filter == D3DTEXF_LINEAR, min = s->min_filter == D3DTEXF_LINEAR;
	int linear_bits, weighed, part;
	if (!bits)
	{
		if (!PORT_W(flat_level)(t, l, u, v, mag ? all : all ^ all, mag ? PORT_W_ALL : 0, band, stage, out, flat))
			return 0;
		goto scale;
	}
	linear = (min ? minified : all ^ all) | (mag ? ~minified : all ^ all);
	linear_bits = (min ? bits : 0) | (mag ? ~bits & PORT_W_ALL : 0);
	lod = (wide_vec)((wide_ivec)lod & minified);
	first = port_w_whole(lod);
	rest = lod - port_w_float(first);
	last = port_w_splati(s->mip_levels - 1);
	rest = s->mip_filter == D3DTEXF_LINEAR ? (wide_vec)((wide_ivec)rest & (first < last)) : port_w_splat(0.0f);
	first = (wide_ivec)PORT_M(min_epi32)((__m256i)first, (__m256i)last);
	weighed = port_w_bits(rest > port_w_splat(0.0f));
	if (__builtin_expect(port_w_bits(first != port_w_splati(first[0])) != 0, 0))
		return PORT_W(flat_two)(state, t, l, u, v, linear, linear_bits, first, rest, weighed & live, band, stage, out, flat);
	l += first[0];
	if (!PORT_W(flat_level)(t, l, u, v, linear, linear_bits, band, stage, out, flat))
		return 0;
	if (weighed)
	{
		if (!PORT_W(flat_level)(t, l + 1, u, v, linear, linear_bits, band, stage, next, flat))
			return 0;
		for (part = 0; part < 4; part++)
			if ((t->own >> part) & 1)
				out[part] = out[part] + (next[part] - out[part]) * rest;
		state->counts->mip_weighed += (unsigned long)__builtin_popcount((unsigned)(weighed & live));
	}
scale:
	PORT_W(flat_end)(t, out);
	return 1;
}

/* a function a kind: compressed blocks, a swizzled level's texels, rows */
#define PORT_WIDE_FLAT(name, flat) \
	static __attribute__((noinline)) int name(struct port_pixel_state const *state, struct port_plan_texture const *t, \
		struct port_sampler const *s, struct port_plan_level const *l, wide_vec u, wide_vec v, wide_vec const *level, \
		int live, unsigned band, DWORD stage, wide_vec out[4]) \
	{ \
		return PORT_W(flat_of)(state, t, s, l, u, v, level, live, band, stage, out, flat); \
	}
PORT_WIDE_FLAT(PORT_W(flat_blocks), 1)
PORT_WIDE_FLAT(PORT_W(flat_swizzled), 2)
PORT_WIDE_FLAT(PORT_W(flat_rows), 3)
#undef PORT_WIDE_FLAT

static inline __attribute__((always_inline)) int PORT_W(flat)(struct port_pixel_state const *state,
	struct port_plan_texture const *t, struct port_sampler const *s, struct port_plan_level const *l, wide_vec u, wide_vec v,
	wide_vec const *level, int live, unsigned band, DWORD stage, wide_vec out[4])
{
	return (t->flat == 1 ? PORT_W(flat_blocks) : t->flat == 2 ? PORT_W(flat_swizzled) : PORT_W(flat_rows))(state, t,
		s, l, u, v, level, live, band, stage, out);
}

/* PORT_W(spread) for a flat stage whose lanes read one level (and weigh the
   next one): the level is the same in every read of a pixel, so it is
   worked out once, and the reads' sums are kept 2^24 times as large, as
   PORT_W(flat_level) gives them (a power of two, so each step rounds as
   on the values themselves), and made the values once. 0, with nothing
   counted, where a lane's level is another or a read does not answer: the
   span goes a read at a time */
static inline __attribute__((always_inline)) int PORT_W(flat_spread_of)(struct port_pixel_state const *state,
	struct port_plan_texture const *t, struct port_sampler const *s, wide_vec const place[2], wide_vec const *level,
	wide_vec const how[3], int live, unsigned band, DWORD stage, wide_vec out[4], int flat)
{
	struct port_plan_level const *l = t->level;
	wide_vec const none = port_w_splat(0.0f);
	wide_vec lod = *level, rest = none, read[4], next[4], first[4], sum[4], over;
	wide_ivec count = (wide_ivec)how[0], all = port_w_splati(-1), minified = lod > none, on = all, linear;
	int bits = port_w_bits(minified), mag = s->mag_filter == D3DTEXF_LINEAR, min = s->min_filter == D3DTEXF_LINEAR;
	int linear_bits = (min ? bits : 0) | (mag ? ~bits & PORT_W_ALL : 0), weighed = 0, part, i;
	unsigned long counted = 0;
	linear = (min ? minified : all ^ all) | (mag ? ~minified : all ^ all);
	if (bits)
	{
		wide_ivec low, last = port_w_splati(s->mip_levels - 1);
		lod = (wide_vec)((wide_ivec)lod & minified);
		low = port_w_whole(lod);
		if (s->mip_filter == D3DTEXF_LINEAR)
			rest = (wide_vec)((wide_ivec)(lod - port_w_float(low)) & (low < last));
		low = (wide_ivec)PORT_M(min_epi32)((__m256i)low, (__m256i)last);
		if (port_w_bits(low != port_w_splati(low[0])))
			return 0;
		weighed = port_w_bits(rest > none);
		l += low[0];
	}
	for (i = 0; i < (int)t->most; i++)
	{
		wide_vec along, u, v;
		if (i && !port_w_bits(on = count > port_w_splati(i)))
			break;
		along = PORT_W(spread_pick)(port_spread_at[i], count);
		u = place[0] + how[1] * along;
		v = place[1] + how[2] * along;
		if (!PORT_W(flat_level)(t, l, u, v, linear, linear_bits, band, stage, read, flat))
			return 0;
		if (weighed)
		{
			if (!PORT_W(flat_level)(t, l + 1, u, v, linear, linear_bits, band, stage, next, flat))
				return 0;
			for (part = 0; part < 4; part++)
				if ((t->own >> part) & 1)
					read[part] = read[part] + (next[part] - read[part]) * rest;
			counted += (unsigned long)__builtin_popcount((unsigned)(weighed & live & port_w_bits(on)));
		}
		for (part = 0; part < 4; part++)
			if ((t->own >> part) & 1)
			{
				if (i)
					sum[part] += (wide_vec)(on & (wide_ivec)(read[part] - first[part]));
				else
				{
					first[part] = read[part];
					sum[part] = none;
				}
			}
	}
	over = PORT_W(spread_pick)(port_spread_over, count);
	for (part = 0; part < 4; part++)
		if ((t->own >> part) & 1)
			out[part] = first[part] + sum[part] * over;
	state->counts->mip_weighed += counted;
	PORT_W(flat_end)(t, out);
	return 1;
}

#define PORT_WIDE_SPREAD(name, flat) \
	static __attribute__((noinline)) int name(struct port_pixel_state const *state, struct port_plan_texture const *t, \
		struct port_sampler const *s, wide_vec const place[2], wide_vec const *level, wide_vec const how[3], int live, \
		unsigned band, DWORD stage, wide_vec out[4]) \
	{ \
		return PORT_W(flat_spread_of)(state, t, s, place, level, how, live, band, stage, out, flat); \
	}
PORT_WIDE_SPREAD(PORT_W(flat_spread_blocks), 1)
PORT_WIDE_SPREAD(PORT_W(flat_spread_swizzled), 2)
PORT_WIDE_SPREAD(PORT_W(flat_spread_rows), 3)
#undef PORT_WIDE_SPREAD

static inline __attribute__((always_inline)) int PORT_W(flat_spread)(struct port_pixel_state const *state,
	struct port_plan_texture const *t, struct port_sampler const *s, wide_vec const place[2], wide_vec const *level,
	wide_vec const how[3], int live, unsigned band, DWORD stage, wide_vec out[4])
{
	return (t->flat == 1 ? PORT_W(flat_spread_blocks) : t->flat == 2 ? PORT_W(flat_spread_swizzled) : PORT_W(flat_spread_rows))(state,
		t, s, place, level, how, live, band, stage, out);
}
#endif

/* graphics_lod.h's cube map steps at this width */
#undef LOD_T
#undef LOD_B
#undef LOD_FN
#undef LOD_CONST
#undef LOD_OVER
#undef LOD_ABS
#undef LOD_SEL
#define LOD_T wide_vec
#define LOD_B wide_ivec
#define LOD_FN(name) PORT_W(lod_##name)
#define LOD_CONST(x) port_w_splat(x)
#define LOD_OVER(a) (port_w_splat(1.0f) / (a))
#define LOD_ABS(a) ((wide_vec)((wide_ivec)(a) & 0x7fffffff))
#define LOD_SEL(condition, a, b) port_w_select((condition), (a), (b))
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "graphics_lod.h"
#pragma GCC diagnostic pop

/* port_vlog2 */
PORT_W_INLINE wide_vec PORT_W(log2)(wide_vec x)
{
	wide_ivec bits = (wide_ivec)x;
	wide_vec exponent = port_w_float((port_w_down(bits, 23) & 0xff) - 127), x1, p;
	x1 = (wide_vec)((bits & 0x7fffff) | 0x3f800000) - port_w_splat(1.0f);
	p = port_w_splat(PORT_LOG2_P6);
	p = p * x1 + port_w_splat(PORT_LOG2_P5);
	p = p * x1 + port_w_splat(PORT_LOG2_P4);
	p = p * x1 + port_w_splat(PORT_LOG2_P3);
	p = p * x1 + port_w_splat(PORT_LOG2_P2);
	p = p * x1 + port_w_splat(PORT_LOG2_P1);
	p = p * x1 + port_w_splat(PORT_LOG2_P0);
	return exponent + x1 * p;
}

/* port_stage_vlod (level 0, 0.0, for a lane that is not minified) */
PORT_W_INLINE wide_vec PORT_W(stage_lod)(wide_vec rho, wide_vec half, float const numbers[8])
{
	wide_vec zero = port_w_splat(0.0f), quarter = port_w_splat(0.25f), exact = half + port_w_splat(numbers[2]);
	wide_vec last, largest, x, whole, nearest;
	wide_ivec minified, small;
	if (numbers[6] > 0.5f)
		minified = port_w_splati(-1);
	else if (numbers[2] != 0.0f)
		minified = exact > zero;
	else
		minified = rho > port_w_splat(1.0f);
	if (!(numbers[5] > 0.5f))
		return (wide_vec)(minified & (wide_ivec)quarter);
	last = port_w_splat(numbers[3]);
	largest = port_w_splat(numbers[4]);
	exact = port_w_select(exact < last, exact, last);
	exact = port_w_select(exact < largest, largest, exact);
	if (numbers[7] > 0.5f)
		return (wide_vec)(minified & (wide_ivec)exact);
	x = exact + port_w_splat(0.5f);
	small = (x < port_w_splat(8388608.0f)) & (x > port_w_splat(-8388608.0f));
	whole = port_w_float(port_w_whole((wide_vec)(small & (wide_ivec)x)));
	nearest = port_w_select(small, whole, x);
	return (wide_vec)(minified & (wide_ivec)port_w_select(nearest >= port_w_splat(1.0f), nearest, quarter));
}

/* the span's levels of detail (port_plan_span_levels' steps, the cube map
   stages' coordinates a coordinate a vector too): each stage's level into
   LODS; 0 when a number they come from is not one (the span then goes
   pixel by pixel, as port_pixel_plan_span_lods does) */
static __attribute__((noinline)) int PORT_W(lods)(struct port_pixel_plan const *plan, struct port_lod_planes const *planes,
	int const *columns, int const *rows, wide_vec lods[PORT_TEXTURE_STAGES])
{
	DWORD stage, cubes = plan->cube_lods & planes->needs & ~(planes->needs >> PORT_LOD_NEAR_CUBES);
	wide_ivec odd = { 0 };
	wide_vec across = port_w_float(*(wide_ivec const *)columns) - port_w_splat(planes->q[3]);
	wide_vec vd = port_w_float(*(wide_ivec const *)rows) - port_w_splat(planes->q[4]);
	wide_vec vq1 = port_w_splat(planes->q[1]), vq2 = port_w_splat(planes->q[2]);
	wide_vec vw = port_w_splat(1.0f) / ((port_w_splat(planes->q[0]) + vq1 * across) + vq2 * vd);
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		float const *n = plan->textures[stage].numbers;
		wide_vec rho, half;
		int k, c;
		if (((planes->stages | cubes) & (1u << stage)) && plan->textures[stage].any_level)
		{
			/* (a cube map's too, which is worked out only to be counted:
			   port_level_free) */
			lods[stage] = port_w_splat(0.0f);
			continue;
		}
		if (planes->stages & (1u << stage))
		{
			wide_vec change[2][2], ux, vx, uy, vy, a, b;
			int like = plan->textures[stage].like - 1;
			if (like >= 0 && (planes->stages & (1u << like)) &&
				memcmp(planes->p[like], planes->p[stage], 2 * sizeof(planes->p[stage][0])) == 0)
			{
				lods[stage] = lods[like];
				if (plan->textures[stage].most > 1)
					for (k = 0; k < 3; k++)
						lods[PORT_PIXEL_SPREAD(stage) + k] = lods[PORT_PIXEL_SPREAD(like) + k];
				continue;
			}
			for (k = 0; k < 2; k++)
			{
				wide_vec p1 = port_w_splat(planes->p[stage][k][1]), p2 = port_w_splat(planes->p[stage][k][2]);
				wide_vec t = ((port_w_splat(planes->p[stage][k][0]) + p1 * across) + p2 * vd) * vw;
				change[k][0] = (p1 - t * vq1) * vw;
				change[k][1] = (p2 - t * vq2) * vw;
			}
			ux = change[0][0] * port_w_splat(n[0]);
			vx = change[1][0] * port_w_splat(n[1]);
			uy = change[0][1] * port_w_splat(n[0]);
			vy = change[1][1] * port_w_splat(n[1]);
			a = ux * ux + vx * vx;
			b = uy * uy + vy * vy;
			rho = port_w_select(a > b, a, b);
			if (plan->textures[stage].most > 1)
			{
				/* port_spread_of's steps: the count, the step, and the level
				   by the shorter side */
				int most = (int)plan->textures[stage].most;
				wide_vec shorter = port_w_select(a > b, b, a), least = rho * port_w_splat(1.0f / (float)(most * most));
				wide_ivec count = port_w_splati(1), far = rho > port_w_splat(1.0f), many;
				odd |= rho != rho;
				for (k = 1; k < most; k++)
					count -= far & (rho > port_w_splat((float)(k * k)) * shorter);
				many = count > port_w_splati(1);
				lods[PORT_PIXEL_SPREAD(stage)] = (wide_vec)count;
				for (k = 0; k < 2; k++)
					lods[PORT_PIXEL_SPREAD(stage) + 1 + k] = (wide_vec)(many &
						(wide_ivec)port_w_select(a > b, change[k][0], change[k][1]));
				rho = port_w_select(shorter > least, shorter, least);
			}
		}
		else if (cubes & (1u << stage))
		{
			wide_vec d[3][3];
			for (c = 0; c < 3; c++)
			{
				wide_vec p1 = port_w_splat(planes->p[stage][c][1]), p2 = port_w_splat(planes->p[stage][c][2]);
				d[0][c] = ((port_w_splat(planes->p[stage][c][0]) + p1 * across) + p2 * vd) * vw;
				d[1][c] = (p1 - d[0][c] * vq1) * vw;
				d[2][c] = (p2 - d[0][c] * vq2) * vw;
				odd |= (d[0][c] != d[0][c]) | (d[1][c] != d[1][c]) | (d[2][c] != d[2][c]);
			}
			rho = PORT_W(lod_cube_rho)((wide_vec const (*)[3])d, port_w_splat(n[0]), port_w_splat(n[1]));
		}
		else
			continue;
		odd |= rho != rho;
		if (n[2] == 0.0f && !(n[6] > 0.5f) && !port_w_bits(rho > port_w_splat(1.0f)))
		{
			/* no lane minified (stage_lod's test without a bias): level 0 in
			   each, whatever the logarithm */
			lods[stage] = port_w_splat(0.0f);
			continue;
		}
		if (n[5] > 0.5f || (!(n[6] > 0.5f) && n[2] != 0.0f))
			half = port_w_splat(0.5f) * PORT_W(log2)(rho);
		else
			half = port_w_splat(0.0f);
		lods[stage] = PORT_W(stage_lod)(rho, half, n);
	}
	return !port_w_bits(odd);
}

/* a cube map's texels at the lanes' DIRECTIONs: the place on the face,
   then the face's levels at LOD (port_plan_cube's steps and count) */
PORT_W_INLINE int PORT_W(cube)(struct port_pixel_state const *state, struct port_plan_texture const *t,
	struct port_sampler const *sampler, wide_vec const direction[3], wide_vec const *lod, int live, unsigned band,
	DWORD stage, wide_vec out[4])
{
	struct port_plan_level const *base[PORT_WIDE_LANES];
	int __attribute__((aligned(32))) face[PORT_WIDE_LANES];
	wide_vec index, place[3];
	wide_ivec valid;
	int counted, part, lane, odd;
	PORT_W(lod_cube_place)(direction, &index, &place[0], &place[1], &valid);
	*(wide_ivec *)face = port_w_whole(index);
	counted = live & port_w_bits(valid);
#if PORT_WIDE_LANES == 8
	/* one face in every lane */
	if (t->flat && port_w_bits(*(wide_ivec *)face == port_w_splati(face[0])) == PORT_W_ALL &&
		PORT_W(flat)(state, t, sampler, t->faces[face[0]], place[0], place[1], lod, counted, band, stage, out))
	{
		odd = 0;
		goto read;
	}
#endif
	for (lane = 0; lane < PORT_WIDE_LANES; lane++)
		base[lane] = t->faces[face[lane]];
	odd = PORT_W(sample)(state, t, sampler, base, place, lod, counted, band, stage, out);
#if PORT_WIDE_LANES == 8
read:
#endif
	for (part = 0; part < 4; part++)
		out[part] = (wide_vec)((wide_ivec)out[part] & valid);
	state->counts->cube_lookups += (unsigned long)__builtin_popcount((unsigned)counted);
	return odd;
}

/* the counts of a level of detail worked out at the pixel
   (port_plan_cube_lod's and port_lookup_lod_with's) */
PORT_W_INLINE void PORT_W(count_lod)(struct port_pixel_state const *state, wide_vec lod, int live)
{
	state->counts->lookups_minified += (unsigned long)__builtin_popcount((unsigned)(live &
		port_w_bits(lod > port_w_splat(0.0f))));
	state->counts->lookups_past_level0 += (unsigned long)__builtin_popcount((unsigned)(live &
		port_w_bits(lod > port_w_splat(0.25f))));
}

/* a flat stage's lanes that take several reads each (HOW: a lane's count,
   then its step's two parts, as PORT_W(lods) left them), and their means
   (port_sample_flat's steps). A lane whose reads are all taken reads its
   place again, for nothing */
static __attribute__((noinline)) int PORT_W(spread)(struct port_pixel_state const *state, struct port_plan_texture const *t,
	struct port_sampler const *sampler, wide_vec const place[2], wide_vec const *lod, wide_vec const how[3], int live,
	unsigned band, DWORD stage, wide_vec out[4])
{
	struct port_plan_level const *base[PORT_WIDE_LANES];
	wide_ivec count = (wide_ivec)how[0], on = port_w_splati(-1);
	wide_vec read[4], sum[4], at[3], over;
	int part, lane, i, odd = 0;
#if PORT_WIDE_LANES == 8
	if (t->flat && t->together && PORT_W(flat_spread)(state, t, sampler, place, lod, how, live, band, stage, out))
		return 0;
#endif
	for (lane = 0; lane < PORT_WIDE_LANES; lane++)
		base[lane] = t->level;
	for (part = 0; part < 4; part++)
		sum[part] = port_w_splat(0.0f);
	for (i = 0; i < (int)t->most; i++)
	{
		wide_vec *to = i ? read : out, along;
		if (i && !port_w_bits(on = count > port_w_splati(i)))
			break;
		along = PORT_W(spread_pick)(port_spread_at[i], count);
		at[0] = place[0] + how[1] * along;
		at[1] = place[1] + how[2] * along;
#if PORT_WIDE_LANES == 8
		if (!(t->flat && PORT_W(flat)(state, t, sampler, t->level, at[0], at[1], lod, live & port_w_bits(on), band, stage,
				to)))
#endif
			odd |= PORT_W(sample)(state, t, sampler, base, at, lod, live & port_w_bits(on), band, stage, to);
		if (i)
			for (part = 0; part < 4; part++)
				if ((t->held >> part) & 1)
					sum[part] += (wide_vec)(on & (wide_ivec)(read[part] - out[part]));
	}
	over = PORT_W(spread_pick)(port_spread_over, count);
	for (part = 0; part < 4; part++)
		if ((t->held >> part) & 1)
			out[part] = out[part] + sum[part] * over;
	return odd;
}

/* two texels beside each other of each lane's row, the first at PLACE
   (bytes from BITS): the first ones, then the second ones */
PORT_W_INLINE void PORT_W(beside_two)(BYTE const *bits, int const place[PORT_WIDE_LANES], wide_ivec out[2])
{
#define PORT_W_TWO(lane) _mm_loadh_pi(_mm_loadl_pi(_mm_setzero_ps(), (__m64 const *)(void const *)(bits + place[lane])), \
	(__m64 const *)(void const *)(bits + place[lane + 1]))
#if PORT_WIDE_LANES == 8
	__m256 p = PORT_M(insertf128_ps)(PORT_M(castps128_ps256)(PORT_W_TWO(0)), PORT_W_TWO(4), 1);
	__m256 q = PORT_M(insertf128_ps)(PORT_M(castps128_ps256)(PORT_W_TWO(2)), PORT_W_TWO(6), 1);
	out[0] = (wide_ivec)PORT_M(shuffle_ps)(p, q, 0x88);
	out[1] = (wide_ivec)PORT_M(shuffle_ps)(p, q, 0xdd);
#else
	__m128 p = PORT_W_TWO(0), q = PORT_W_TWO(2);
	out[0] = (wide_ivec)_mm_shuffle_ps(p, q, 0x88);
	out[1] = (wide_ivec)_mm_shuffle_ps(p, q, 0xdd);
#endif
#undef PORT_W_TWO
}

/* depth texels through the shadow compare (port_shadow_test): 1 where it
   holds, else 0 */
PORT_W_INLINE wide_vec PORT_W(compare)(DWORD function, wide_ivec words, wide_vec reference)
{
#if PORT_WIDE_LANES == 8
	wide_vec depth = (wide_vec)PORT_M(cvtepi32_ps)(PORT_M(srli_epi32)((__m256i)words, 8));
#else
	wide_vec depth = (wide_vec)_mm_cvtepi32_ps(_mm_srli_epi32((__m128i)words, 8));
#endif
	wide_ivec holds = { 0 };
	switch (function)
	{
	case 0x201: holds = depth < reference; break;
	case 0x202: holds = depth == reference; break;
	case 0x203: holds = depth <= reference; break;
	case 0x204: holds = depth > reference; break;
	case 0x205: holds = depth != reference; break;
	case 0x206: holds = depth >= reference; break;
	case 0x207: holds = port_w_splati(-1); break;
	}
	return (wide_vec)(holds & (wide_ivec)port_w_splat(1.0f));
}

/* a light's depth map read through the shadow compare for the span, by
   port_sample_shadow's steps: the place over q in texels, the four texels
   around it (or the nearest) each compared with the third coordinate over
   q, and the four answers weighed. A lane's texels are two loads, one a
   row, of two texels beside each other: held at the map's edge the two are
   the last two, and the first or the second stands for both. AT: the
   stage's four coordinates. A lane whose two columns are not beside each
   other (they come round the map's edge), or whose place is no number or
   too far away (as over a q of 0), is read by port_sample_shadow itself;
   the answer is whether any was */
static __attribute__((noinline)) int PORT_W(shadow)(struct port_pixel_state const *state,
	struct port_plan_texture const *t, struct port_sampler const *s, wide_vec const at[4], wide_vec const *lod, int live,
	wide_vec out[4])
{
	DWORD function = s->shadow_function;
	wide_vec const one = port_w_splat(1.0f), most = port_w_splat(8388608.0f);
	wide_vec q = at[3], u = at[0], v = at[1], reference = at[2];
	wide_vec half, a, b, c[4], top, bottom;
	wide_ivec minified = *lod > port_w_splat(0.0f), linear, i, j, x1, y0, y1, base, words[2], over0, over1, apart;
	wide_ivec last_x = port_w_splati((int)s->width - 1), last_y = port_w_splati((int)s->height - 1);
	wide_ivec wrap_u = port_w_splati(t->shadow_wrap[0]), wrap_v = port_w_splati(t->shadow_wrap[1]);
	int __attribute__((aligned(32))) place[2][PORT_WIDE_LANES], rows[2][PORT_WIDE_LANES], from[PORT_WIDE_LANES];
	int odd, lane, part, borders = s->address_u == 4 || s->address_v == 4;
	if (port_w_bits(q != one))
	{
		wide_vec over = one / q;
		u *= over;
		v *= over;
		reference *= over;
	}
	linear = (s->min_filter == D3DTEXF_LINEAR ? minified : minified ^ minified) |
		(s->mag_filter == D3DTEXF_LINEAR ? ~minified : minified ^ minified);
	half = (wide_vec)((wide_ivec)port_w_splat(0.5f) & linear);
	u -= half;
	v -= half;
	odd = port_w_bits(((wide_vec)((wide_ivec)u & 0x7fffffff) < most) & ((wide_vec)((wide_ivec)v & 0x7fffffff) < most)) ^
		PORT_W_ALL;
	i = PORT_W(floor)(u, &a) & wrap_u;
	j = PORT_W(floor)(v, &b) & wrap_v;
	a = (wide_vec)((wide_ivec)a & linear);
	b = (wide_vec)((wide_ivec)b & linear);
	/* the columns: BASE and the one after it are read; the first texel is
	   the second of the two where the place is held at the last column */
	base = PORT_W(hold)(i, last_x - 1);
	x1 = PORT_W(hold)((i + 1) & wrap_u, last_x);
	over0 = PORT_W(hold)(i, last_x) > base;
	over1 = x1 > base;
	apart = (((x1 - base) & ~1) != 0) & linear;
	odd |= port_w_bits(apart);
	y0 = PORT_W(hold)(j, last_y);
	y1 = PORT_W(hold)((j + 1) & wrap_v, last_y);
	*(wide_ivec *)from = base;
	*(wide_ivec *)rows[0] = y0;
	*(wide_ivec *)rows[1] = y1;
	for (part = 0; part < 2; part++)
	{
		for (lane = 0; lane < PORT_WIDE_LANES; lane++)
			place[part][lane] = rows[part][lane] * (int)s->pitch + from[lane] * 4;
		PORT_W(beside_two)(s->bits, place[part], words);
		top = PORT_W(compare)(function, words[0], reference);
		bottom = PORT_W(compare)(function, words[1], reference);
		c[2 * part] = port_w_select(over0, bottom, top);
		c[2 * part + 1] = port_w_select(over1, bottom, top);
	}
	top = c[0] + (c[1] - c[0]) * a;
	bottom = c[2] + (c[3] - c[2]) * a;
	out[0] = top + (bottom - top) * b;
	out[1] = out[2] = out[3] = out[0];
	if (borders)
	{
		/* the texels past an edge with a border: the border's part (red
		   first), each of its different ones weighed by itself */
		wide_ivec on_u = port_w_splati(-(s->address_u == 4)), on_v = port_w_splati(-(s->address_v == 4)), x[2], y[2];
		x[0] = ((i < 0) | (i > last_x)) & on_u;
		x[1] = ((i + 1 < 0) | (i + 1 > last_x)) & on_u;
		y[0] = ((j < 0) | (j > last_y)) & on_v;
		y[1] = ((j + 1 < 0) | (j + 1 > last_y)) & on_v;
		for (part = 0; part < 4 && port_w_bits(x[0] | x[1] | y[0] | y[1]); part++)
		{
			unsigned number = s->border >> (part == 3 ? 24 : 16 - 8 * part) & 0xff;
			wide_vec border = port_w_splat(port_over_255[number]), d[4];
			if (part && number == (s->border >> (part == 3 ? 0 : 24 - 8 * part) & 0xff))
			{
				out[part] = out[part - 1];
				continue;
			}
			for (lane = 0; lane < 4; lane++)
				d[lane] = port_w_select(x[lane & 1] | y[lane >> 1], border, c[lane]);
			top = d[0] + (d[1] - d[0]) * a;
			bottom = d[2] + (d[3] - d[2]) * a;
			out[part] = top + (bottom - top) * b;
		}
	}
	if (__builtin_expect(odd, 0))
	{
		unsigned long lookups = state->counts->shadow_lookups;
		for (lane = 0; lane < PORT_WIDE_LANES; lane++)
			if (odd & (1 << lane))
			{
				float coordinates[4], got[4];
				for (part = 0; part < 4; part++)
					coordinates[part] = at[part][lane];
				port_sample_shadow(state, s, coordinates, (*lod)[lane], got);
				for (part = 0; part < 4; part++)
					out[part][lane] = got[part];
			}
		state->counts->shadow_lookups = lookups;
	}
	state->counts->shadow_lookups += (unsigned long)__builtin_popcount((unsigned)live);
	return odd;
}

/* a stage of modes 1 to 4 on a span; whether a lane was read by itself */
PORT_W_INLINE int PORT_W(texture)(struct port_pixel_plan const *plan, struct port_pixel_state const *state,
	wide_vec const *in, wide_vec const lods[PORT_TEXTURE_STAGES], int live, unsigned band, DWORD stage, DWORD mode,
	wide_vec (*s)[4])
{
	struct port_plan_texture const *t = &plan->textures[stage];
	struct port_sampler const *sampler = &state->samplers[stage];
	struct port_plan_level const *base[PORT_WIDE_LANES];
	wide_vec const *at = &in[8 + 4 * stage];
	wide_vec *out = s[PORT_REG_T0 + stage], lod;
	int part, lane;
	if (mode == 4)
	{
		for (part = 0; part < 4; part++)
			out[part] = PORT_W(clamp)(at[part]);
		return 0;
	}
	if (t->shadow)
		return PORT_W(shadow)(state, t, sampler, at, &lods[stage], live, out);
	if (!t->fetch && !t->fetch_volume)
		return 0;
	if (plan->alike & (1u << stage))
	{
		for (part = 0; part < 4; part++)
			out[part] = port_w_splat(plan->alike_value[stage][part]);
		return 0;
	}
	lod = lods[stage];
	if (mode <= 2)
	{
		wide_vec q = at[3], over, place[3], one = port_w_splat(1.0f);
		place[0] = at[0];
		place[1] = at[1];
		q = port_w_select(q != port_w_splat(0.0f), q, one);
		over = one;
		if (port_w_bits(q != one))
		{
			over = one / q;
			place[0] *= over;
			place[1] *= over;
		}
		if (t->most > 1 && port_w_bits((wide_ivec)lods[PORT_PIXEL_SPREAD(stage)] > port_w_splati(1)))
			return PORT_W(spread)(state, t, sampler, place, &lod, &lods[PORT_PIXEL_SPREAD(stage)], live, band, stage, out);
#if PORT_WIDE_LANES == 8
		if (t->flat && PORT_W(flat)(state, t, sampler, t->level, place[0], place[1], &lod, live, band, stage, out))
			return 0;
#endif
		for (lane = 0; lane < PORT_WIDE_LANES; lane++)
			base[lane] = t->level;
		if (mode == 1)
			return PORT_W(sample)(state, t, sampler, base, place, &lod, live, band, stage, out);
		place[2] = at[2] * over;
		return PORT_W(sample_volume)(state, t, sampler, base, place, &lod, live, band, stage, out);
	}
	/* mode 3: port_plan_cube_lod's counts (0 where the triangle's levels
	   are its own: none counted), then the cube map's read */
	PORT_W(count_lod)(state, lod, live);
	return PORT_W(cube)(state, t, sampler, at, &lod, live, band, stage, out);
}

/* the texture stages of a span whose stages all go through the words;
   whether a lane of any was read by itself */
PORT_W_INLINE int PORT_W(textures)(struct port_pixel_plan const *plan, struct port_pixel_state const *state,
	wide_vec const *in, wide_vec const lods[PORT_TEXTURE_STAGES], int live, unsigned band, wide_vec (*s)[4])
{
	DWORD u;
	int odd = 0;
	for (u = 0; u < plan->used_count; u++)
		odd |= PORT_W(texture)(plan, state, in, lods, live, band, plan->used[u], state->texture_modes[plan->used[u]], s);
	return odd;
}

/* what the reads of a stage of mode 1 that is not read would have counted:
   the lanes that weigh a second level, once a read (PORT_W(sample_of)'s and
   PORT_W(spread)'s) */
PORT_W_INLINE void PORT_W(count_unread)(struct port_pixel_plan const *plan, struct port_pixel_state const *state,
	wide_vec const lods[PORT_TEXTURE_STAGES], int live, DWORD stage)
{
	struct port_plan_texture const *t = &plan->textures[stage];
	struct port_sampler const *s = &state->samplers[stage];
	wide_vec lod = lods[stage], rest;
	wide_ivec first;
	int weighed, i;
	if ((!t->fetch && !t->fetch_volume) || s->mip_filter != D3DTEXF_LINEAR || (plan->alike & (1u << stage)))
		return;
	lod = (wide_vec)((wide_ivec)lod & (lod > port_w_splat(0.0f)));
	first = port_w_whole(lod);
	rest = (wide_vec)((wide_ivec)(lod - port_w_float(first)) & (first < port_w_splati(s->mip_levels - 1)));
	weighed = port_w_bits(rest > port_w_splat(0.0f)) & live;
	if (!weighed)
		return;
	state->counts->mip_weighed += (unsigned long)__builtin_popcount((unsigned)weighed);
	for (i = 1; i < (int)t->most; i++)
		state->counts->mip_weighed += (unsigned long)__builtin_popcount((unsigned)(weighed &
			port_w_bits((wide_ivec)lods[PORT_PIXEL_SPREAD(stage)] > port_w_splati(i))));
}

/* the lanes whose parts PARTS of a register are all 0 */
PORT_W_INLINE int PORT_W(none_of)(wide_vec const r[4], unsigned parts)
{
	wide_ivec none = port_w_splati(-1);
	int part;
	for (part = 0; part < 4; part++)
		if (parts >> part & 1)
			none &= r[part] == port_w_splat(0.0f);
	return port_w_bits(none);
}

/* the lanes whose values from the corners are all numbers of a usual size
   (the two colours, the fog factor, the stages' coordinates): a sum with
   one that is none, or is past every bound, is none of a usual size. (A
   coordinate over a q near 0 may be past every bound too; a q of 0 stands
   for 1, and such a lane is worked out all the same) */
static __attribute__((noinline)) int PORT_W(numbers)(struct port_pixel_plan const *plan, struct port_pixel_state const *state,
	wide_vec const *in, wide_vec (*s)[4])
{
	wide_vec const most = port_w_splat(1099511627776.0f), least = port_w_splat(1.0f / 1099511627776.0f);
	wide_vec all = port_w_splat(0.0f);
	wide_ivec sound = port_w_splati(-1);
	DWORD u;
	int part;
#define PORT_W_SIZE(v) ((wide_vec)((wide_ivec)(v) & 0x7fffffff))
	for (part = 0; part < 4; part++)
	{
		if (plan->wide_reads & PORT_WIDE_READS_V0)
			all += s[PORT_REG_V0][part];
		if (plan->wide_reads & PORT_WIDE_READS_V1)
			all += s[PORT_REG_V1][part];
	}
	if (plan->fog)
		all += s[PORT_REG_FOG][3];
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD stage = plan->used[u], mode = state->texture_modes[stage];
		wide_vec const *at = &in[8 + 4 * stage];
		if (plan->alike & (1u << stage))
			continue;
		all += PORT_W_SIZE(at[0]) + PORT_W_SIZE(at[1]);
		/* (a third coordinate nothing reads may hold anything) */
		if (mode != 1)
			all += PORT_W_SIZE(at[2]);
		if (mode == 4)
			all += PORT_W_SIZE(at[3]);
		else if (mode != 3)
			sound &= PORT_W_SIZE(at[3]) > least;
	}
#undef PORT_W_SIZE
	return port_w_bits(sound & (all < most));
}

/* PORT_W(textures) for a draw that leaves a pixel as it was where a texel
   or a corner's colour is 0 (port_pixel_plan_dark); DARK: every live lane
   is such a one, and what was not read by then is left out */
PORT_W_INLINE int PORT_W(textures_dark)(struct port_pixel_plan const *plan, struct port_pixel_state const *state,
	wide_vec const *in, wide_vec const lods[PORT_TEXTURE_STAGES], int live, unsigned band, wide_vec (*s)[4], int *dark)
{
	DWORD u;
	/* (SOUND: PORT_W(numbers)' lanes, asked for once, when it matters) */
	int odd = 0, none = 0, sound = PORT_W_ALL, asked = 0, black[PORT_TEXTURE_STAGES] = { 0 };
	if (plan->dark_parts[PORT_TEXTURE_STAGES])
		none |= PORT_W(none_of)(s[PORT_REG_V0], plan->dark_parts[PORT_TEXTURE_STAGES]);
	if (plan->dark_parts[PORT_TEXTURE_STAGES + 1])
		none |= PORT_W(none_of)(s[PORT_REG_V1], plan->dark_parts[PORT_TEXTURE_STAGES + 1]);
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD stage = plan->dark_order[u];
		if (u >= plan->dark_read && !(live & ~none))
		{
			if (!asked)
				sound = PORT_W(numbers)(plan, state, in, s);
			asked = 1;
			if (!(live & ~(none & sound)))
			{
				PORT_W(count_unread)(plan, state, lods, live, stage);
				continue;
			}
		}
		odd |= PORT_W(texture)(plan, state, in, lods, live, band, stage, state->texture_modes[stage], s);
		if (plan->dark_parts[stage])
			none |= PORT_W(none_of)(s[PORT_REG_T0 + stage], plan->dark_parts[stage]);
		else if (plan->dark_twos[stage])
		{
			unsigned with = plan->dark_twos[stage];
			black[stage] = PORT_W(none_of)(s[PORT_REG_T0 + stage], (unsigned)plan->textures[stage].held & 7);
			for (; with && black[stage]; with &= with - 1)
				none |= black[stage] & black[__builtin_ctz(with)];
		}
	}
	if (!(live & ~none) && !asked)
		sound = PORT_W(numbers)(plan, state, in, s);
	*dark = !(live & ~(none & sound));
	return odd;
}

/* ---- the dot-product stages side by side ----

   A dot-product stage's (modes 9, 11, 12 and 17) place, and so its level
   of detail, come from the texel an earlier stage has just read, so the
   stages cannot each be read for the whole span at once. port_wideN_dots
   takes the span's stages in their order as port_plan_textures does, each
   step on every lane: the vector a texel makes (port_dot_vector), the
   products, the reflection, the level of detail from the coordinates'
   changes at the pixels (graphics_lod.h's lookup_rho, compiled at this
   width as the cube map's steps are), and the read. Each lane takes its
   pixel's own steps on its own numbers.

   A number that is not one may keep other bits here than there (which
   operand's it keeps is the compiler's), and nothing kept depends on
   those bits: a level of detail comes out of compares, which answer the
   same for any of them; a place that is not a number is read by itself,
   as in the stages above, through the reads of a pixel alone; and the
   vector of a texel such a lane read comes from port_dot_vector itself. */

/* the vectors a stage's mapping makes of the lanes' texels
   (port_dot_vector); ODD: the lanes some texel of which was read by
   itself, whose parts may be any number */
PORT_W_INLINE void PORT_W(dot_vector)(wide_vec const texel[4], DWORD mapping, int odd, wide_vec out[3])
{
	wide_vec bytes[4];
	int c, lane;
	if (mapping == 0)
	{
		for (c = 0; c < 3; c++)
			out[c] = texel[c];
		return;
	}
	/* (a half or more, and below 256: cut to the whole number below) */
	for (c = 0; c < (mapping < 4 ? 3 : 4); c++)
		bytes[c] = port_w_float(port_w_whole(PORT_W(clamp)(texel[c]) * port_w_splat(255.0f) + port_w_splat(0.5f)));
	if (mapping < 4)
		for (c = 0; c < 3; c++)
		{
			wide_vec byte = bytes[c];
			if (mapping == 1)
				out[c] = (byte - port_w_splat(128.0f)) / port_w_splat(127.0f);
			else if (mapping == 2)
				out[c] = port_w_select(byte >= port_w_splat(128.0f), byte - port_w_splat(255.5f),
					byte + port_w_splat(0.5f)) / port_w_splat(127.5f);
			else
				out[c] = port_w_select(byte >= port_w_splat(128.0f), byte - port_w_splat(256.0f), byte) /
					port_w_splat(127.0f);
		}
	else
	{
		wide_vec high = bytes[3] * port_w_splat(256.0f) + bytes[0], low = bytes[1] * port_w_splat(256.0f) + bytes[2];
		if (mapping == 4)
		{
			out[0] = high / port_w_splat(65535.0f);
			out[1] = low / port_w_splat(65535.0f);
			out[2] = port_w_splat(1.0f);
		}
		else
		{
			wide_vec most = port_w_splat(32768.0f), turn = port_w_splat(65536.0f), rest;
			out[0] = port_w_select(high >= most, high - turn, high) / port_w_splat(32767.0f);
			out[1] = port_w_select(low >= most, low - turn, low) / port_w_splat(32767.0f);
			rest = port_w_splat(1.0f) - out[0] * out[0] - out[1] * out[1];
			out[2] = port_w_root(port_w_most(port_w_splat(0.0f), rest));
		}
	}
	if (__builtin_expect(odd, 0))
		for (lane = 0; lane < PORT_WIDE_LANES; lane++)
			if (odd & (1 << lane))
			{
				float own[4], got[3];
				for (c = 0; c < 4; c++)
					own[c] = texel[c][lane];
				port_dot_vector(own, mapping, got);
				for (c = 0; c < 3; c++)
					out[c][lane] = got[c];
			}
}

/* a vector's product with a stage's first three coordinates */
PORT_W_INLINE wide_vec PORT_W(dot)(wide_vec const at[3], wide_vec const vector[3])
{
	return at[0] * vector[0] + at[1] * vector[1] + at[2] * vector[2];
}

/* the coordinates the stages of planes->needs have at the span's pixels
   and their changes across one, a coordinate a vector
   (port_pixel_plan_lods_at's point) */
static __attribute__((noinline)) void PORT_W(points)(struct port_lod_planes const *planes, int const *columns,
	int const *rows, wide_vec point[PORT_TEXTURE_STAGES][3][4])
{
	wide_vec across = port_w_float(*(wide_ivec const *)columns) - port_w_splat(planes->q[3]);
	wide_vec vd = port_w_float(*(wide_ivec const *)rows) - port_w_splat(planes->q[4]);
	wide_vec vq1 = port_w_splat(planes->q[1]), vq2 = port_w_splat(planes->q[2]);
	wide_vec vw = port_w_splat(1.0f) / ((port_w_splat(planes->q[0]) + vq1 * across) + vq2 * vd);
	DWORD stage;
	int c;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (planes->needs & (1u << stage))
			for (c = 0; c < 4; c++)
			{
				wide_vec p1 = port_w_splat(planes->p[stage][c][1]), p2 = port_w_splat(planes->p[stage][c][2]);
				wide_vec v = ((port_w_splat(planes->p[stage][c][0]) + p1 * across) + p2 * vd) * vw;
				point[stage][0][c] = v;
				point[stage][1][c] = (p1 - v * vq1) * vw;
				point[stage][2][c] = (p2 - v * vq2) * vw;
			}
}

/* a dot-product stage's level of detail (port_lookup_lod_with), counted */
PORT_W_INLINE wide_vec PORT_W(lookup_lod)(struct port_pixel_state const *state, float const n[8], DWORD stage,
	DWORD mode, wide_vec const (*point)[3][4], wide_vec const (*vectors)[3], int live)
{
	wide_vec rho, half, lod;
	/* (no level of its can matter) */
	if (port_level_free(&state->samplers[stage]))
		return port_w_splat(0.0f);
	rho = PORT_W(lod_lookup_rho)(stage, mode, point, vectors, port_w_splat(n[0]), port_w_splat(n[1]));
	if (n[2] == 0.0f && !(n[6] > 0.5f) && !port_w_bits(rho > port_w_splat(1.0f)))
		return port_w_splat(0.0f);
	if (n[5] > 0.5f || (!(n[6] > 0.5f) && n[2] != 0.0f))
		half = port_w_splat(0.5f) * PORT_W(log2)(rho);
	else
		half = port_w_splat(0.0f);
	lod = PORT_W(stage_lod)(rho, half, n);
	PORT_W(count_lod)(state, lod, live);
	return lod;
}

/* the texture stages of a span with dot products among them. POINT: the
   coordinates' changes at the pixels (none: a triangle without planes,
   whose levels are 0) */
static __attribute__((noinline)) int PORT_W(dots)(struct port_pixel_plan const *plan,
	struct port_pixel_state const *state, wide_vec const *in, wide_vec const lods[PORT_TEXTURE_STAGES],
	wide_vec const (*point)[3][4], int live, unsigned band, wide_vec (*s)[4])
{
	wide_vec zero = port_w_splat(0.0f), vectors[PORT_TEXTURE_STAGES][3], dots[PORT_TEXTURE_STAGES];
	wide_vec const nothing[4] = { zero, zero, zero, zero };
	unsigned made = 0;   /* the stages whose registers hold a texel; the others' are 0 */
	DWORD u;
	int odd = 0, c;
	for (u = 0; u < PORT_TEXTURE_STAGES; u++)
		dots[u] = vectors[u][0] = vectors[u][1] = vectors[u][2] = zero;
#define PORT_W_SOURCE(which) (made & (1u << state->input_textures[which]) ? \
	(wide_vec const *)s[PORT_REG_T0 + state->input_textures[which]] : nothing)
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD stage = plan->used[u], mode = state->texture_modes[stage];
		struct port_plan_texture const *t = &plan->textures[stage];
		struct port_sampler const *sampler = &state->samplers[stage];
		wide_vec *out = s[PORT_REG_T0 + stage], lod = zero;
		if (mode <= 4)
		{
			odd |= PORT_W(texture)(plan, state, in, lods, live, band, stage, mode, s);
			if (mode == 4 || t->fetch || t->fetch_volume || t->shadow)
				made |= 1u << stage;
			continue;
		}
		PORT_W(dot_vector)(PORT_W_SOURCE(stage), state->dot_mappings[stage], odd, vectors[stage]);
		dots[stage] = PORT_W(dot)(&in[8 + 4 * stage], vectors[stage]);
		if (mode == 17)
			continue;
		state->counts->dot_lookups += (unsigned long)__builtin_popcount((unsigned)live);
		if (!sampler->on)
			continue;
		if (mode == 9)
		{
			struct port_plan_level const *base[PORT_WIDE_LANES];
			wide_vec place[3];
			if (point)
				lod = PORT_W(lookup_lod)(state, t->numbers, stage, 9, point, (wide_vec const (*)[3])vectors, live);
			place[0] = dots[1];
			place[1] = dots[2];
			made |= 1u << stage;
#if PORT_WIDE_LANES == 8
			/* from one level as a flat stage's (the menus' warp reads a
			   level of 16 by 16 texels this way) */
			if (t->flat && PORT_W(flat)(state, t, sampler, t->level, place[0], place[1], &lod, live, band, stage, out))
				continue;
#endif
			for (c = 0; c < PORT_WIDE_LANES; c++)
				base[c] = t->level;
			odd |= PORT_W(sample)(state, t, sampler, base, place, &lod, live, band, stage, out);
		}
		else if (mode == 11)
		{
			wide_vec normal[3];
			PORT_W(dot_vector)(PORT_W_SOURCE(3), state->dot_mappings[3], odd, vectors[3]);
			normal[0] = dots[1];
			normal[1] = dots[2];
			normal[2] = PORT_W(dot)(&in[8 + 4 * 3], vectors[3]);
			if (point)
				lod = PORT_W(lookup_lod)(state, t->numbers, stage, 11, point, (wide_vec const (*)[3])vectors, live);
			odd |= PORT_W(cube)(state, t, sampler, normal, &lod, live, band, stage, out);
		}
		else
		{
			wide_vec eye[3], reflection[3], length, along;
			for (c = 0; c < 3; c++)
				eye[c] = in[8 + 4 * (1 + c) + 3];
			length = dots[1] * dots[1] + dots[2] * dots[2] + dots[3] * dots[3];
			along = dots[1] * eye[0] + dots[2] * eye[1] + dots[3] * eye[2];
			along = (wide_vec)((wide_ivec)(port_w_splat(2.0f) * along * (port_w_splat(1.0f) / length)) & (length > zero));
			for (c = 0; c < 3; c++)
				reflection[c] = dots[1 + c] * along - eye[c];
			if (point)
				lod = PORT_W(lookup_lod)(state, t->numbers, stage, 12, point, (wide_vec const (*)[3])vectors, live);
			odd |= PORT_W(cube)(state, t, sampler, reflection, &lod, live, band, stage, out);
		}
		made |= 1u << stage;
	}
#undef PORT_W_SOURCE
	return odd;
}

/* the span through port_wide_alone, four pixels at a time where they
   share a row, else one */
static __attribute__((noinline)) void PORT_W(alone)(struct port_pixel_plan *plan, unsigned band, unsigned lanes,
	struct port_pixel_state *state, struct port_lod_planes const *planes, int const *columns, int const *rows,
	wide_vec const *in, wide_vec *out)
{
	unsigned from = 0, lane, i;
	while (from < lanes)
	{
		port_vec part[25], got[4];
		int __attribute__((aligned(16))) own[PORT_SPAN];
		unsigned count = 1;
		while (count < PORT_SPAN && from + count < lanes && rows[from + count] == rows[from])
			count++;
		for (lane = 0; lane < PORT_SPAN; lane++)
		{
			unsigned which = from + (lane < count ? lane : 0);
			own[lane] = columns[which];
			for (i = 0; i < 25; i++)
				((float *)&part[i])[lane] = ((float const *)&in[i])[which];
			/* (a stage of one colour has no coordinates here: any place gives its
	   colour) */
			for (i = 0; plan->alike >> i; i++)
				if (plan->alike & (1u << i))
				{
					((float *)&part[8 + 4 * i])[lane] = ((float *)&part[9 + 4 * i])[lane] = ((float *)&part[10 + 4 * i])[lane] = 0.0f;
					((float *)&part[11 + 4 * i])[lane] = 1.0f;
				}
		}
		port_wide_alone(plan, band, count, state, planes, own, rows[from], part, got);
		for (lane = 0; lane < count; lane++)
			for (i = 0; i < 4; i++)
				((float *)&out[i])[from + lane] = ((float const *)&got[i])[lane];
		from += count;
	}
	for (; from < PORT_WIDE_LANES; from++)
		for (i = 0; i < 4; i++)
			((float *)&out[i])[from] = 0.0f;
}

/* port_wideN_levels' for a draw whose stages, or all but its dot
   products, go through the words */
PORT_W_INLINE int PORT_W(levels_of)(struct port_pixel_plan const *plan, struct port_pixel_state const *state,
	struct port_lod_planes const *planes, int const *columns, int const *rows, wide_vec lods[PORT_TEXTURE_STAGES])
{
	DWORD u;
	if (planes && !PORT_W(lods)(plan, planes, columns, rows, lods))
		return 0;
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD stage = plan->used[u], mode = state->texture_modes[stage];
		if (mode <= 2 && !(planes && (planes->stages & (1u << stage))))
		{
			lods[stage] = port_w_splat(state->lods[stage]);
			if (plan->textures[stage].most > 1)
				lods[PORT_PIXEL_SPREAD(stage)] = (wide_vec)port_w_splati(1);
		}
		else if (mode == 3 && !(planes && (planes->needs & ~(planes->needs >> PORT_LOD_NEAR_CUBES) & (1u << stage))))
			lods[stage] = port_w_splat(0.0f);
	}
	return 1;
}

/* each stage's level of detail at the span's pixels, a vector a stage
   (for port_wideN_shade): worked out from the triangle's PLANES where a
   stage's level is each pixel's own, else the triangle's one level, or 0
   for a cube map; 0 when a pixel's is not a number, or the plan's stages
   go pixel by pixel: the span then goes through port_wideN_span */
int PORT_W(levels)(struct port_pixel_plan const *plan, struct port_pixel_state const *state,
	struct port_lod_planes const *planes, int const *columns, int const *rows, void *levels)
{
	return plan->wide == 1 && PORT_W(levels_of)(plan, state, planes, columns, rows, (wide_vec *)levels);
}

#if PORT_WIDE_LANES == 8
/* the draw's own code on the registers S; by halves it does four pixels, so
   it runs for each half */
PORT_W_INLINE void PORT_W(program)(struct port_pixel_plan const *plan, wide_vec (*s)[4], void *out)
{
	plan->code_eight(s, out);
#ifdef PORT_WIDE_HALVES
	plan->code_eight((port_vec *)(void *)s + 1, (port_vec *)out + 1);
#endif
}
#endif

/* the program on the registers S through the four-pixel combiners (their
   code, or the plan's steps), the registers that the textures and colours
   do not fill given their numbers first */
PORT_W_INLINE void PORT_W(combine)(struct port_pixel_plan *plan, unsigned band, wide_vec (*s)[4], wide_vec *out)
{
	unsigned zero;
	int part;
#if PORT_WIDE_LANES == 8
	/* a half after the other, in the registers for four. What the textures'
	   parts do not hold (port_mix_make found that nothing comes of them) is
	   0 here and not what an earlier draw left: these combiners work it out
	   all the same, and 0 times a value that is no number would be none */
	port_vec (*four)[4] = port_plan_bands[band].s, got[4], none = port_vsplat(0.0f);
	int half, stage, slot;
	for (half = 0; half < 2; half++)
	{
		for (zero = plan->span_zero | plan->wide_zero; zero; zero &= zero - 1)
		{
			port_vec *r = four[__builtin_ctz(zero)];
			r[0] = r[1] = r[2] = r[3] = none;
		}
		for (slot = PORT_REG_V0; slot <= PORT_REG_V1; slot++)
			for (part = 0; part < 4; part++)
				four[slot][part] = plan->wide_reads & (PORT_WIDE_READS_V0 << (slot - PORT_REG_V0)) ?
					((port_vec const *)&s[slot][part])[half] : none;
		for (part = 0; part < 3 + !plan->fog; part++)
			four[PORT_REG_FOG][part] = port_vsplat(plan->fog_color[part]);
		if (plan->fog)
			four[PORT_REG_FOG][3] = ((port_vec const *)&s[PORT_REG_FOG][3])[half];
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		{
			unsigned held = plan->alike >> stage & 1 ? 15 : (unsigned)plan->textures[stage].held;
			slot = PORT_REG_T0 + stage;
			if (!(plan->wide_zero >> slot & 1))
				for (part = 0; part < 4; part++)
					four[slot][part] = held >> part & 1 ? ((port_vec const *)&s[slot][part])[half] : none;
		}
		four[PORT_REG_R0][3] = four[PORT_REG_T0][3];
		if (plan->code)
		{
			plan->code(four);
			memcpy(got, &port_plan_bands[band].span_work[12], sizeof(got));
		}
		else
			port_span_combine(plan, four, got);
		for (part = 0; part < 4; part++)
			((port_vec *)&out[part])[half] = got[part];
	}
#else
	for (zero = plan->span_zero | plan->wide_zero; zero; zero &= zero - 1)
	{
		wide_vec *r = s[__builtin_ctz(zero)];
		r[0] = r[1] = r[2] = r[3] = port_w_splat(0.0f);
	}
	for (part = 0; part < 3 + !plan->fog; part++)
		s[PORT_REG_FOG][part] = port_w_splat(plan->fog_color[part]);
	s[PORT_REG_R0][3] = s[PORT_REG_T0][3];
	if (plan->code)
	{
		plan->code(s);
		for (part = 0; part < 4; part++)
			out[part] = (wide_vec)port_plan_bands[band].span_work[12 + part];
	}
	else
		port_span_combine(plan, port_plan_bands[band].s, (port_vec *)out);
#endif
}

/* a span's colours from its inputs and its levels; POINT with DOTS: the
   draw has dot-product stages (port_wideN_dots) */
PORT_W_INLINE void PORT_W(shade_of)(struct port_pixel_plan *plan, unsigned band, unsigned lanes,
	struct port_pixel_state *state, wide_vec const *in, wide_vec const *lods, wide_vec const (*point)[3][4], int dots,
	wide_vec *out)
{
#if PORT_WIDE_LANES == 8
	wide_vec (*s)[4] = (wide_vec (*)[4])(void *)port_wide_registers[band].s;
#else
	wide_vec (*s)[4] = (wide_vec (*)[4])(void *)port_plan_bands[band].s;
#endif
	wide_ivec left_out = { 0 };
	int part, odd;
	if (plan->wide_reads & PORT_WIDE_READS_V0)
		for (part = 0; part < 4; part++)
			s[PORT_REG_V0][part] = PORT_W(clamp)(in[part]);
	if (plan->wide_reads & PORT_WIDE_READS_V1)
		for (part = 0; part < 4; part++)
			s[PORT_REG_V1][part] = PORT_W(clamp)(in[4 + part]);
	if (plan->fog)
		s[PORT_REG_FOG][3] = PORT_W(clamp)(in[24]);
	state->counts->shaded += lanes;
	if (!dots && plan->dark)
	{
		int dark;
		odd = PORT_W(textures_dark)(plan, state, in, lods, (1 << lanes) - 1, band, s, &dark);
		if (dark)
		{
			for (part = 0; part < 4; part++)
				out[part] = port_w_splat(0.0f);
			return;
		}
	}
	else
		odd = dots ? PORT_W(dots)(plan, state, in, lods, point, (1 << lanes) - 1, band, s) :
			PORT_W(textures)(plan, state, in, lods, (1 << lanes) - 1, band, s);
	/* the lanes a texel's alpha of 0 leaves out, before the program (which
	   may write the registers) */
	if (__builtin_expect(plan->kill != 0, 0))
	{
		for (part = 0; plan->kill >> part; part++)
			if (plan->kill >> part & 1)
				left_out |= (s[PORT_REG_T0 + part][3] < port_w_splat(PORT_ALPHA_KILLED)) &
					(s[PORT_REG_T0 + part][3] >= port_w_splat(-PORT_ALPHA_KILLED));
		state->counts->shaded -= (unsigned long)__builtin_popcount((unsigned)port_w_bits(left_out) & ((1u << lanes) - 1));
	}
#if PORT_WIDE_LANES == 8
	/* (its code knows the registers that hold one number, and an alpha of
	   1, which a lane read by itself may not have) */
	if (plan->code_eight && !odd)
	{
		PORT_W(program)(plan, s, out);
		if (__builtin_expect(plan->kill != 0, 0))
			out[3] = (wide_vec)((left_out & port_w_splati(PORT_PIXEL_LEFT_OUT)) | (~left_out & (wide_ivec)out[3]));
		return;
	}
#endif
	(void)odd;
	PORT_W(combine)(plan, band, s, out);
	if (plan->kill)
		out[3] = (wide_vec)((left_out & port_w_splati(PORT_PIXEL_LEFT_OUT)) | (~left_out & (wide_ivec)out[3]));
}

/* a span's colours from its inputs (as port_wideN_span's) and its levels:
   its pixels may be of several triangles */
void PORT_W(shade)(struct port_pixel_plan *plan, unsigned band, unsigned lanes, struct port_pixel_state *state,
	void const *inputs, void const *levels, void *colours)
{
	PORT_W(shade_of)(plan, band, lanes, state, (wide_vec const *)inputs, (wide_vec const *)levels, NULL, 0,
		(wide_vec *)colours);
}

/* the span of a draw with dot-product stages */
static __attribute__((noinline)) void PORT_W(span_dots)(struct port_pixel_plan *plan, unsigned band, unsigned lanes,
	struct port_pixel_state *state, struct port_lod_planes const *planes, int const *columns, int const *rows,
	wide_vec const *in, wide_vec const *lods, wide_vec *out)
{
	wide_vec point[PORT_TEXTURE_STAGES][3][4];
	int points = plan->points && planes && planes->needs;
	if (points)
		PORT_W(points)(planes, columns, rows, point);
	PORT_W(shade_of)(plan, band, lanes, state, in, lods, points ? (wide_vec const (*)[3][4])point : NULL, 1, out);
}

/* a span's colours. IN: the inputs, a vector a part (a pixel a lane; a
   lane past the span's LANES pixels holds its first pixel's): the first
   colour's four parts, the second's, the four stages' coordinates, the
   fog factor; those port_pixel_plan_wide leaves out may hold anything.
   COLUMNS and ROWS: the pixels' places. PLANES: the triangle's when its
   levels are worked out at each pixel, else none. OUT: red, green, blue,
   alpha. */
void PORT_W(span)(struct port_pixel_plan *plan, unsigned band, unsigned lanes, struct port_pixel_state *state,
	struct port_lod_planes const *planes, int const *columns, int const *rows, void const *inputs, void *colours)
{
	wide_vec lods[PORT_PIXEL_LEVELS];
	if (PORT_W(levels)(plan, state, planes, columns, rows, lods))
		PORT_W(shade)(plan, band, lanes, state, inputs, lods, colours);
	else if (plan->wide == 3 && PORT_W(levels_of)(plan, state, planes, columns, rows, lods))
		PORT_W(span_dots)(plan, band, lanes, state, planes, columns, rows, (wide_vec const *)inputs, lods,
			(wide_vec *)colours);
	else
		PORT_W(alone)(plan, band, lanes, state, planes, columns, rows, (wide_vec const *)inputs, (wide_vec *)colours);
}

#if PORT_WIDE_LANES == 8
/* ---- the stages of a pass over the screen as one step ----

   A pass over the screen (the menus' four blurs, a picture, the text's
   panels) reads each texture a whole texel further a pixel: across, a
   coordinate in texels is the column and a number K that is the same for
   the whole triangle, down the row and another. The coordinates are then
   not weighed at the pixels: K's whole part says which texel, its fraction
   is every pixel's weight, and eight pixels' texels are one load from the
   texture's row. The four stages of a blur read one texture a texel or two
   apart: a texel that two stages weigh is loaded and turned to numbers
   once.

   It must give each pixel the bits the longer way gives. That holds where
   every step of the longer way is exact: the step across is 1 and down 0
   (or the other way round) times a power of two, the corner's coordinate
   and place are multiples of 1/256 and at most PORT_EVEN_FAR, so every
   product, sum and difference on the way to the texel's number is a
   multiple of 1/256 below 2^15, which a float holds; q is 1. The weighing
   is PORT_W(weigh_large)'s. Stages of one colour are numbers in the
   program's code by now. The groups at a row's ends whose texels are
   held at the texture's edge, or come round, go the longer way.
   HALO2_PORT_PIXEL_EVEN=0: every group does

   A pass that makes a picture larger or smaller (the glow over the scene
   is a picture of 160 by 120 laid over 640 by 480, and is made by passes
   that step four texels a pixel) steps another power of two, from an
   eighth to eight. The sums are as exact, on a finer grid. Its pixels'
   weights along the row are not one number, but they are the same on every
   row, and so are the texels' columns: both are worked out once a draw. A
   row of the texture, weighed along itself for the pass's columns, eight at
   a time as they are asked for, is kept while the rows that weigh it are
   drawn: a picture made four times as high reads each of its rows four
   times and more, and only the weighing between two rows is left to a
   pixel. Each drawing thread has such rows of its own, two a stage, right
   for one draw. The steps are the longer way's in its order: along the row
   first, then between the rows.

   A place off that grid, or a step that is no power of two (half of the
   passes of a level's blur, the loading picture's), rounds at some pixels
   and not at others, so K and its like do not give it. But a coordinate
   that does not change down the screen is the same on every row as the
   longer way works it out, rounding and all, and one that does not change
   across it is the same in every column. So such a stage goes by rows too,
   with its places from the raster stage's own steps (PLACES, the function
   the longer way's coordinates come from): once a draw for the columns,
   once a row for the row.

   A pass may also move a picture's place by what it reads from another (the
   menus' background, the haze over a scene): stage 1 (mode 17) and stage 2
   (mode 9) each multiply the vector a texel of an earlier stage makes with
   their own coordinates, and stage 2 reads at the two products. Its other
   stages go by rows as above; the two products and the read are the longer
   way's own (port_wideN_dots), and need those two stages' coordinates
   weighed at the pixels. A group with a place the read does not take (a
   number that is none) goes the longer way from its start */
#ifdef PORT_WIDE_HALVES
#define PORT_WIDE_NO_CODE(plan) 0       /* (the program goes through the combiners for four) */
#else
#define PORT_WIDE_NO_CODE(plan) (!(plan)->code_eight)
#endif
#define PORT_EVEN_TEXELS 16
#define PORT_EVEN_FAR 4096.0f
#define PORT_EVEN_COLUMNS 640

#ifndef PORT_WIDE_HALVES   /* (once for both forms of eight) */
static int port_pixel_even_value = -1;

/* the inputs (PORT_W(span)'s 25) of the eight pixels from COLUMN of ROW on, of the
   triangle OF is about, as the longer way works them out */
typedef void (*port_even_places)(void const *of, long column, long row, void *inputs);

static struct __attribute__((aligned(64))) port_wide_even
{
	int texels, stages;
	int scaled;                      /* some stage steps another power of two: ROWS, below */
	int plain;                       /* every stage reads its four parts, none a grey */
	int moved;                       /* stage 2's place comes from a texel: modes 17 and 9 */
	int given;                       /* some stage's places are off the grid: from PLACES */
	port_even_places places;
	void const *of;
	long row;                                  /* the row AT is for */
	struct
	{
		uint32_t const *at;                    /* column 0's texel on that row */
		BYTE const *bits;
		size_t pitch;
		int x, y, last;                        /* its place from the pixel's; the last row */
		int hold;                              /* held at the first and last row, else come round */
		unsigned parts;                        /* those a stage weighs */
	} texel[PORT_EVEN_TEXELS];
	struct
	{
		int slot, weighed, own, grey;
		int from[4];                           /* its four texels (the first alone when it weighs none) */
		float a, b;
	} stage[PORT_TEXTURE_STAGES];
	/* the rows weighed along themselves, of the thread that walks the band */
	struct port_even_rows *rows;
	struct
	{
		int top, bottom;                       /* which of its two rows (bottom -1: it weighs one) */
		float b;
	} between[PORT_TEXTURE_STAGES];
} port_wide_evens[PORT_PLAN_BANDS];

/* a stage's rows: the pass's columns and what they read (all of it equal:
   the columns are still right), where the rows come from (that too: the
   rows are), the texels of each column and the weight between them, and
   two of the texture's rows, a part after another, 2^24 times as large as
   the parts are (PORT_W(weigh_large)) */
#define PORT_EVEN_UNITS (PORT_EVEN_COLUMNS / 8 + 1)
struct port_even_rows
{
	struct port_even_stage
	{
		struct port_even_across
		{
			long from, to;                     /* the columns, FROM a multiple of eight */
			float x, step;                     /* column 0's place in texels, and the step */
			float corner, scale;               /* GIVEN: the first corner's coordinate at X, a STEP a column, */
			int last, wrap, linear, given;     /* and the texels a unit */
		} across;
		struct port_even_down
		{
			unsigned long draw;                /* the plan's number, new for each draw */
			BYTE const *bits;
			size_t pitch;
			float y, step, corner, scale;
			int last, wrap, own, given;
		} down;
		long of[2];                            /* the texture's rows held (-1: none) */
		unsigned char have[2][PORT_EVEN_UNITS];   /* which eight columns of each are worked out */
		unsigned char how[PORT_EVEN_UNITS];    /* how eight columns' texels are read (port_even_fill) */
		int __attribute__((aligned(32))) at[2][8 * PORT_EVEN_UNITS];
		float __attribute__((aligned(32))) a[8 * PORT_EVEN_UNITS];
		float __attribute__((aligned(32))) number[2][4][8 * PORT_EVEN_UNITS];
	} stage[PORT_TEXTURE_STAGES];
};
static __thread struct port_even_rows *port_even_rows_own;
#endif

/* K, a coordinate's number of texels past the pixel's own place: from the
   first corner's coordinate C, SCALE texels a unit, and the corner's place
   F; its whole part and its fraction; 0 where a step may round */
static inline int PORT_W(even_place)(float c, float scale, float f, float half, int *whole, float *part)
{
	uint32_t bits;
	float place = c * scale, k;
	memcpy(&bits, &scale, sizeof(bits));
	if ((bits & 0x7fffff) || !(scale >= 1.0f && scale <= PORT_EVEN_FAR) || !(place >= -PORT_EVEN_FAR && place <= PORT_EVEN_FAR) ||
		!(f >= -PORT_EVEN_FAR && f <= PORT_EVEN_FAR) || place * 256.0f != (float)(int)(place * 256.0f) ||
		f * 256.0f != (float)(int)(f * 256.0f))
		return 0;
	k = place - f - half;
	*whole = (int)k;
	if ((float)*whole > k)
		--*whole;
	*part = k - (float)*whole;
	return 1;
}

/* the same for a step of STEP texels a pixel, a power of two from an eighth
   to eight: column 0's place; 0 where a step may round */
static inline int PORT_W(even_start)(float c, float scale, float f, float step, float half, float *start)
{
	uint32_t bits;
	float place = c * scale;
	memcpy(&bits, &scale, sizeof(bits));
	if ((bits & 0x7fffff) || !(scale >= 1.0f && scale <= PORT_EVEN_FAR) || !(place >= -PORT_EVEN_FAR && place <= PORT_EVEN_FAR) ||
		!(f >= -PORT_EVEN_FAR && f <= PORT_EVEN_FAR) || place * 256.0f != (float)(int)(place * 256.0f) ||
		f * 256.0f != (float)(int)(f * 256.0f))
		return 0;
	memcpy(&bits, &step, sizeof(bits));
	if ((bits & 0x7fffff) || !(step >= 0.125f && step <= 8.0f))
		return 0;
	*start = place - step * f - half;
	return 1;
}

/* eight columns of a stage (the UNITth) at PLACE, in texels: which texels
   each reads, and the weight between them */
static inline __attribute__((always_inline)) void PORT_W(even_columns)(struct port_even_stage *stage,
	struct port_even_across const *across, long unit, wide_vec place)
{
	wide_ivec last = port_w_splati(across->last), wrap = port_w_splati(across->wrap);
	wide_vec a;
	wide_ivec x0 = PORT_W(floor)(place, &a), x1 = x0 + 1;
	if (!across->linear)
		a = port_w_splat(0.0f);
	x0 = PORT_W(hold)(x0 & wrap, last);
	x1 = PORT_W(hold)(x1 & wrap, last);
	PORT_M(store_si256)((__m256i *)(void *)&stage->at[0][8 * unit], (__m256i)x0);
	PORT_M(store_si256)((__m256i *)(void *)&stage->at[1][8 * unit], (__m256i)x1);
	PORT_M(store_ps)(&stage->a[8 * unit], (__m256)a);
	/* the texels all in eight beside each other; or each column's two
	   beside each other; or neither */
	stage->how[unit] = x0[0] <= across->last - 7 && !port_w_bits(((x0 - x0[0]) | (x1 - x0[0])) > 7) &&
		!port_w_bits(((x0 - x0[0]) | (x1 - x0[0])) < 0) ? 0 : port_w_bits(x1 == x0 + 1) == PORT_W_ALL ? 1 : 2;
}

/* a stage of such a pass: its columns' texels and weights, unless the
   thread's last such stage had the same, and its rows' source. 1: its
   columns are still to be given (port_even_give) */
static __attribute__((noinline)) int PORT_W(even_stage_of)(struct port_even_stage *stage, struct port_even_across const *across,
	struct port_even_down const *down)
{
	long unit, units = (across->to - across->from) / 8 + 1;
	wide_vec const eight = (wide_vec){ 0.0f, 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f };
	int same = memcmp(&stage->across, across, sizeof(*across)) == 0;
	if (same && memcmp(&stage->down, down, sizeof(*down)) == 0)
		return 0;
	stage->down = *down;
	stage->of[0] = stage->of[1] = -1;
	if (same)
		return 0;
	if (across->given)
	{
		/* (no columns are right until they are all given) */
		stage->across.to = -1;
		return 1;
	}
	stage->across = *across;
	for (unit = 0; unit < units; unit++)
		PORT_W(even_columns)(stage, across, unit, port_w_splat(across->x) +
			port_w_splat(across->step) * (eight + port_w_splat((float)(across->from + 8 * unit))));
	return 0;
}

/* a coordinate's place in texels, with PORT_W(flat_level)'s steps */
static inline __attribute__((always_inline)) wide_vec PORT_W(even_texels)(wide_vec coordinate, float scale, int linear)
{
	coordinate *= port_w_splat(scale);
	if (linear)
		coordinate -= port_w_splat(0.5f);
	return coordinate;
}

/* the columns of the stages of WHICH, a bit each, from the raster stage's
   own coordinates; 0: one of them is no number */
static __attribute__((noinline)) int PORT_W(even_give)(struct port_wide_even *e, struct port_even_across const *columns, unsigned which)
{
	wide_vec in[25];
	long unit, units = 0;
	int k;
	for (k = 0; k < e->stages; k++)
		if (which >> k & 1)
			units = (columns[k].to - columns[k].from) / 8 + 1;
	for (unit = 0; unit < units; unit++)
	{
		/* (any row: these do not change down the screen) */
		e->places(e->of, columns[0].from + 8 * unit, 0, in);
		for (k = 0; k < e->stages; k++)
			if (which >> k & 1)
			{
				wide_vec place = PORT_W(even_texels)(in[8 + 4 * (e->stage[k].slot - PORT_REG_T0)], columns[k].scale, columns[k].linear);
				if (port_w_bits((wide_vec)((wide_ivec)place & 0x7fffffff) < port_w_splat(__builtin_inff())) != PORT_W_ALL)
					return 0;
				PORT_W(even_columns)(&e->rows->stage[k], &columns[k], unit, place);
			}
	}
	for (k = 0; k < e->stages; k++)
		if (which >> k & 1)
			e->rows->stage[k].across = columns[k];
	return 1;
}

/* whether a coordinate from corner C, STEP a pixel, SCALE texels a unit, of a
   triangle whose corner lies at F may be given: every place on the way is a number */
static inline int PORT_W(even_may)(float c, float step, float scale, float f)
{
	return c >= -1e6f && c <= 1e6f && step >= -1e6f && step <= 1e6f && scale > 0.0f && scale <= PORT_EVEN_FAR && f >= -1e6f && f <= 1e6f;
}

/* whether the draw is a pass with a moved read, as the part above has it:
   stage 1 of mode 17 and stage 2 of mode 9, each on the texel of an earlier
   stage of mode 1 all of whose parts are in its register, and a read of one
   level */
static int PORT_W(even_moved)(struct port_pixel_plan const *plan, struct port_pixel_state const *state)
{
	struct port_plan_texture const *t = &plan->textures[2];
	DWORD stage;
	if (state->texture_modes[1] != 17 || state->texture_modes[2] != 9 || state->texture_modes[3] > 1 || !state->samplers[2].on ||
		!t->flat || !t->any_level || plan->points)
		return 0;
	for (stage = 1; stage <= 2; stage++)
	{
		DWORD from = state->input_textures[stage];
		struct port_plan_texture const *source = &plan->textures[from];
		if (from >= stage || state->texture_modes[from] != 1 || (plan->alike & (1u << from)) || !state->samplers[from].on ||
			source->grey || (source->alpha_one && state->dot_mappings[stage] >= 4))
			return 0;
	}
	return 1;
}

/* whether every stage of the triangle's pixels goes this way: its first
   corner's four stages' coordinates, their planes, and that corner's place
   (FX, FY); its columns, from LEFT to RIGHT. LEAST and MOST: the first and
   the last column a group of eight may start at. PLACES, asked with OF: the
   pixels' inputs, for a stage whose places are off the grid. The answer's
   bits 2 and 3: the stages (1 and 2) whose coordinates the pixels need */
int PORT_W(even_begin)(struct port_pixel_plan const *plan, unsigned band, struct port_pixel_state const *state,
	struct port_lod_planes const *planes, float const (*corner)[4], float const (*across)[4], float const (*down)[4],
	float fx, float fy, long left, long right, long *least, long *most, port_even_places places, void const *of)
{
	struct port_wide_even *e = &port_wide_evens[band];
	struct port_even_across given[PORT_TEXTURE_STAGES];
	int scaled = 0;
	unsigned which = 0;
	float part;
	DWORD u;
	int k, j;
	if (port_pixel_even_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_EVEN");
		port_pixel_even_value = !(asked && strcmp(asked, "0") == 0);
	}
	if (!port_pixel_even_value || !(plan->wide == 1 || plan->wide == 3) || PORT_WIDE_NO_CODE(plan) || plan->kill)
		return 0;
	e->moved = plan->wide == 3;
	if (e->moved && !PORT_W(even_moved)(plan, state))
		return 0;
	e->texels = e->stages = e->given = 0;
	e->places = places;
	e->of = of;
	e->row = -1;
	*least = 0;
	*most = 1l << 20;
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD stage = plan->used[u];
		struct port_plan_level const *l = &plan->textures[stage].level[0];
		if (!(plan->alike & (1u << stage)) && state->texture_modes[stage] == 1 && plan->textures[stage].flat)
			scaled |= across[stage][0] * l->wide_a[0] != 1.0f || down[stage][1] * l->wide_a[1] != 1.0f ||
				!PORT_W(even_place)(corner[stage][0], l->wide_a[0], fx, 0.0f, &k, &part) ||
				!PORT_W(even_place)(corner[stage][1], l->wide_a[1], fy, 0.0f, &k, &part);
	}
	if (scaled)
	{
		if (left < 0 || right - (left & ~7l) >= PORT_EVEN_COLUMNS)
			return 0;
		if (!port_even_rows_own)
		{
			/* (on a cache line; a thread keeps its rows to its end) */
			char *room = (char *)calloc(1, sizeof(struct port_even_rows) + 64);
			if (!room)
				return 0;
			port_even_rows_own = (struct port_even_rows *)(void *)(room + (64 - ((size_t)room & 63)));
		}
		e->rows = port_even_rows_own;
		*least = left;
		*most = right - (PORT_WIDE_LANES - 1);
	}
	e->scaled = scaled;
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD stage = plan->used[u];
		struct port_plan_texture const *t = &plan->textures[stage];
		struct port_sampler const *s = &state->samplers[stage];
		struct port_plan_level const *l = &t->level[0];
		float const *c = corner[stage], *dx = across[stage], *dy = down[stage];
		BYTE const *bits = l->s.bits;
		size_t pitch = l->s.pitch;
		float a, b, half = s->mag_filter == D3DTEXF_LINEAR ? 0.5f : 0.0f;
		int x, y;
		if ((plan->alike & (1u << stage)) || (e->moved && (stage == 1 || stage == 2)))
			continue;
		if (state->texture_modes[stage] != 1 || !s->on || !t->flat || c[3] != 1.0f || dx[3] != 0.0f || dy[3] != 0.0f ||
			dx[1] != 0.0f || dy[0] != 0.0f)
			return 0;
		/* level 0 at every pixel, under the magnifying filter */
		if (!t->any_level && ((planes && (planes->stages & (1u << stage))) || !(state->lods[stage] <= 0.0f)))
			return 0;
		if (scaled)
		{
			struct port_even_across columns;
			struct port_even_down rows;
			memset(&columns, 0, sizeof(columns));
			memset(&rows, 0, sizeof(rows));
			columns.step = dx[0] * l->wide_a[0];
			rows.step = dy[1] * l->wide_a[1];
			if (!PORT_W(even_start)(c[0], l->wide_a[0], fx, columns.step, half, &columns.x) ||
				!PORT_W(even_start)(c[1], l->wide_a[1], fy, rows.step, half, &rows.y))
			{
				if (!PORT_W(even_may)(c[0], dx[0], l->wide_a[0], fx) || !PORT_W(even_may)(c[1], dy[1], l->wide_a[1], fy))
					return 0;
				columns.given = rows.given = 1;
				columns.x = fx;
				columns.step = dx[0];
				columns.corner = c[0];
				columns.scale = l->wide_a[0];
				rows.y = fy;
				rows.step = dy[1];
				rows.corner = c[1];
				rows.scale = l->wide_a[1];
			}
			if (t->flat != 3)
			{
				struct port_kept_level const *kept = port_kept_at(l);
				if (!kept)
					return 0;
				bits = (BYTE const *)kept->texels;
				pitch = (size_t)kept->row * 4;
			}
			columns.from = left & ~7l;
			columns.to = right;
			columns.last = l->wide_b[0];
			columns.wrap = (int)l->wrap_u;
			columns.linear = half > 0.0f;
			rows.draw = plan->draws;
			rows.bits = bits;
			rows.pitch = pitch;
			rows.last = l->wide_b[1];
			rows.wrap = (int)l->wrap_v;
			rows.own = t->own;
			which |= (unsigned)PORT_W(even_stage_of)(&e->rows->stage[e->stages], &columns, &rows) << e->stages;
			given[e->stages] = columns;
			e->given |= rows.given;
			e->stage[e->stages].slot = PORT_REG_T0 + (int)stage;
			e->stage[e->stages].own = t->own;
			e->stage[e->stages].grey = t->grey;
			e->stages++;
			continue;
		}
		if (!PORT_W(even_place)(c[0], l->wide_a[0], fx, half, &x, &a) || !PORT_W(even_place)(c[1], l->wide_a[1], fy, half, &y, &b))
			return 0;
		/* (the nearest texel weighs no other) */
		if (half == 0.0f)
			a = b = 0.0f;
		if (t->flat != 3)
		{
			struct port_kept_level const *kept = port_kept_at(l);
			if (!kept)
				return 0;
			bits = (BYTE const *)kept->texels;
			pitch = (size_t)kept->row * 4;
		}
		if (-x > *least)
			*least = -x;
		k = l->wide_b[0] - (PORT_WIDE_LANES - 1) - (a > 0.0f) - x;
		if (k < *most)
			*most = k;
		e->stage[e->stages].slot = PORT_REG_T0 + (int)stage;
		e->stage[e->stages].own = t->own;
		e->stage[e->stages].grey = t->grey;
		e->stage[e->stages].weighed = a > 0.0f || b > 0.0f;
		e->stage[e->stages].a = a;
		e->stage[e->stages].b = b;
		for (k = 0; k < 4; k++)
		{
			int at_x = x + ((k & 1) && a > 0.0f), at_y = y + ((k & 2) && b > 0.0f), hold = l->wrap_v == ~(DWORD)0;
			for (j = 0; j < e->texels; j++)
				if (e->texel[j].bits == bits && e->texel[j].x == at_x && e->texel[j].y == at_y && e->texel[j].pitch == pitch &&
					e->texel[j].last == l->wide_b[1] && e->texel[j].hold == hold)
					break;
			if (j == e->texels)
			{
				e->texel[j].bits = bits;
				e->texel[j].pitch = pitch;
				e->texel[j].x = at_x;
				e->texel[j].y = at_y;
				e->texel[j].last = l->wide_b[1];
				e->texel[j].hold = hold;
				e->texel[j].parts = 0;
				e->texels++;
			}
			if (a > 0.0f || b > 0.0f)
				e->texel[j].parts |= (unsigned)t->own;
			e->stage[e->stages].from[k] = j;
		}
		e->stages++;
	}
	if (which && !PORT_W(even_give)(e, given, which))
		return 0;
	e->plain = 1;
	for (k = 0; k < e->stages; k++)
		e->plain &= e->stage[k].own == 15 && e->stage[k].grey <= 1;
	return *least > *most ? 0 : e->moved ? 1 | 1 << 2 | 1 << 3 : 1;
}

/* the moved read of eight pixels (port_wideN_dots' steps for modes 17 and
   9), the stages it takes its vectors from in their registers; 0, with
   nothing counted: the read does not take these places */
static inline __attribute__((always_inline)) int PORT_W(even_move)(struct port_pixel_plan const *plan, struct port_pixel_state *state,
	unsigned band, wide_vec const *in, wide_vec (*s)[4])
{
	struct port_plan_texture const *t = &plan->textures[2];
	wide_vec vector[3], place[2], lod = port_w_splat(0.0f);
	PORT_W(dot_vector)((wide_vec const *)s[PORT_REG_T0 + state->input_textures[1]], state->dot_mappings[1], 0, vector);
	place[0] = PORT_W(dot)(&in[8 + 4 * 1], vector);
	/* (most often the same vector) */
	if (state->input_textures[2] != state->input_textures[1] || state->dot_mappings[2] != state->dot_mappings[1])
		PORT_W(dot_vector)((wide_vec const *)s[PORT_REG_T0 + state->input_textures[2]], state->dot_mappings[2], 0, vector);
	place[1] = PORT_W(dot)(&in[8 + 4 * 2], vector);
	if (!PORT_W(flat)(state, t, &state->samplers[2], t->level, place[0], place[1], &lod, (1 << PORT_WIDE_LANES) - 1, band, 2,
			s[PORT_REG_T0 + 2]))
		return 0;
	state->counts->dot_lookups += PORT_WIDE_LANES;
	return 1;
}

/* a part of eight texels, 2^24 times as large (PORT_W(weigh_large)) */
#define PORT_EVEN_NUMBER(words, part) ((wide_vec)PORT_W(even_number)(PORT_M(shuffle_epi8)((words), PORT_M(broadcastsi128_si256)( \
	_mm_load_si128(&port_wide_thrice[part])))))
static inline __attribute__((always_inline)) __m256 PORT_W(even_number)(__m256i thrice)
{
	__m256 n = PORT_M(cvtepi32_ps)(thrice);
	return PORT_M(fmadd_ps)(n, PORT_M(set1_ps)(PORT_WIDE_SMALL), n);
}

/* eight columns (the UNITth) of one of a stage's rows, weighed along the row */
static __attribute__((noinline)) void PORT_W(even_fill)(struct port_even_stage *stage, int which, long unit)
{
	int const *words = (int const *)(void const *)(stage->down.bits + (size_t)stage->of[which] * stage->down.pitch);
	int const *at = &stage->at[0][8 * unit], *beside = &stage->at[1][8 * unit];
	int part, own = stage->down.own;
	__m256i first, second;
	wide_vec a = (wide_vec)PORT_M(load_ps)(&stage->a[8 * unit]);
	stage->have[which][unit] = 1;
	if (stage->how[unit] == 0)
	{
		__m256i row = PORT_M(loadu_si256)((__m256i const *)(void const *)(words + at[0])), from = PORT_M(set1_epi32)(at[0]);
		first = PORT_M(permutevar8x32_epi32)(row, PORT_M(sub_epi32)(PORT_M(load_si256)((__m256i const *)(void const *)at), from));
		second = PORT_M(permutevar8x32_epi32)(row, PORT_M(sub_epi32)(PORT_M(load_si256)((__m256i const *)(void const *)beside), from));
	}
	else if (stage->how[unit] == 1)
	{
#define PORT_EVEN_TWO(k) _mm_loadh_pi(_mm_loadl_pi(_mm_setzero_ps(), (__m64 const *)(void const *)(words + at[k])), \
	(__m64 const *)(void const *)(words + at[k + 1]))
		__m256 p = PORT_M(insertf128_ps)(PORT_M(castps128_ps256)(PORT_EVEN_TWO(0)), PORT_EVEN_TWO(4), 1);
		__m256 q = PORT_M(insertf128_ps)(PORT_M(castps128_ps256)(PORT_EVEN_TWO(2)), PORT_EVEN_TWO(6), 1);
#undef PORT_EVEN_TWO
		first = PORT_M(castps_si256)(PORT_M(shuffle_ps)(p, q, 0x88));
		second = PORT_M(castps_si256)(PORT_M(shuffle_ps)(p, q, 0xdd));
	}
	else
	{
		first = PORT_M(setr_epi32)(words[at[0]], words[at[1]], words[at[2]], words[at[3]], words[at[4]], words[at[5]],
			words[at[6]], words[at[7]]);
		second = PORT_M(setr_epi32)(words[beside[0]], words[beside[1]], words[beside[2]], words[beside[3]], words[beside[4]],
			words[beside[5]], words[beside[6]], words[beside[7]]);
	}
	for (part = 0; part < 4; part++)
		if ((own >> part) & 1)
		{
			wide_vec c0 = PORT_EVEN_NUMBER(first, part), c1 = PORT_EVEN_NUMBER(second, part);
			PORT_M(store_ps)(&stage->number[which][part][8 * unit], (__m256)(c0 + (c1 - c0) * a));
		}
}

/* row AT of a stage's texture into one of its two, nothing of it worked out yet */
static inline void PORT_W(even_row)(struct port_even_stage *stage, int which, long at)
{
	stage->of[which] = at;
	memset(stage->have[which], 0, sizeof(stage->have[which]));
}

/* a row of the pass: each stage's two rows of its texture, and the weight
   between them */
static __attribute__((noinline)) void PORT_W(even_between)(struct port_wide_even *e, long row)
{
	int k, n;
	wide_vec in[25];
	if (e->given)
		e->places(e->of, e->rows->stage[0].across.from, row, in);
	for (k = 0; k < e->stages; k++)
	{
		struct port_even_stage *stage = &e->rows->stage[k];
		float b;
		long at[2], last = stage->down.last;
		int top, bottom = -1;
		if (stage->down.given)
		{
			wide_vec weight;
			/* (any column: these do not change across it) */
			at[0] = PORT_W(floor)(PORT_W(even_texels)(in[8 + 4 * (e->stage[k].slot - PORT_REG_T0) + 1], stage->down.scale,
				stage->across.linear), &weight)[0];
			b = stage->across.linear ? weight[0] : 0.0f;
		}
		else
		{
			float place = stage->down.y + stage->down.step * (float)row;
			at[0] = (long)place;
			at[0] -= (float)at[0] > place;
			b = stage->across.linear ? place - (float)at[0] : 0.0f;
		}
		at[1] = at[0] + 1;
		for (n = 0; n < 2; n++)
		{
			at[n] &= stage->down.wrap;
			at[n] = at[n] < 0 ? 0 : at[n] > last ? last : at[n];
		}
		top = stage->of[1] == at[0];
		if (stage->of[top] != at[0])
		{
			/* (not over the one the second row is in) */
			top = b > 0.0f && stage->of[0] == at[1];
			PORT_W(even_row)(stage, top, at[0]);
		}
		if (b > 0.0f)
		{
			bottom = at[1] == at[0] ? top : !top;
			if (stage->of[bottom] != at[1])
				PORT_W(even_row)(stage, bottom, at[1]);
		}
		e->between[k].top = top;
		e->between[k].bottom = bottom;
		e->between[k].b = b;
	}
}

/* eight pixels' colours, from COLUMN of ROW on; IN: the two colours, the
   fog and the coordinates of a moved read's stages as PORT_W(span)'s, where
   the draw reads them. 0: the longer way has to give them */
int PORT_W(even_shade)(struct port_pixel_plan *plan, unsigned band, struct port_pixel_state *state, long column, long row,
	void const *inputs, void *colours)
{
	struct port_wide_even *e = &port_wide_evens[band];
	wide_vec (*s)[4] = (wide_vec (*)[4])(void *)port_wide_registers[band].s, c[PORT_EVEN_TEXELS][4];
	wide_vec const *in = (wide_vec const *)inputs;
	__m256 const small = PORT_M(set1_ps)(PORT_WIDE_SMALL);
	int k, part;
	if (row != e->row)
	{
		if (e->scaled)
			PORT_W(even_between)(e, row);
		for (k = 0; k < e->texels; k++)
		{
			long y = row + e->texel[k].y, last = e->texel[k].last;
			y = !e->texel[k].hold ? y & last : y < 0 ? 0 : y > last ? last : y;
			e->texel[k].at = (uint32_t const *)(void const *)(e->texel[k].bits + (size_t)y * e->texel[k].pitch) + e->texel[k].x;
		}
		e->row = row;
	}
	if (plan->wide_reads & PORT_WIDE_READS_V0)
		for (part = 0; part < 4; part++)
			s[PORT_REG_V0][part] = PORT_W(clamp)(in[part]);
	if (plan->wide_reads & PORT_WIDE_READS_V1)
		for (part = 0; part < 4; part++)
			s[PORT_REG_V1][part] = PORT_W(clamp)(in[4 + part]);
	if (plan->fog)
		s[PORT_REG_FOG][3] = PORT_W(clamp)(in[24]);
	if (e->scaled)
	{
		for (k = 0; k < e->stages; k++)
		{
			struct port_even_stage *stage = &e->rows->stage[k];
			wide_vec *out = s[e->stage[k].slot], b = port_w_splat(e->between[k].b);
			int own = e->stage[k].own, top = e->between[k].top, bottom = e->between[k].bottom;
			long at = column - stage->across.from, unit;
			/* (a group may lie over two eights) */
			for (unit = at >> 3; unit <= (at + 7) >> 3; unit++)
			{
				if (!stage->have[top][unit])
					PORT_W(even_fill)(stage, top, unit);
				if (bottom >= 0 && !stage->have[bottom][unit])
					PORT_W(even_fill)(stage, bottom, unit);
			}
			for (part = 0; part < 4; part++)
				if ((own >> part) & 1)
				{
					wide_vec along = (wide_vec)PORT_M(loadu_ps)(&stage->number[top][part][at]);
					if (bottom >= 0)
						along = along + ((wide_vec)PORT_M(loadu_ps)(&stage->number[bottom][part][at]) - along) * b;
					out[part] = along * (wide_vec)small;
				}
			/* (a grey's other parts: the program reads the first) */
		}
		goto made;
	}
	if (e->plain)
	{
		/* every stage's four parts, as most passes read them: the same sums
		   with nothing asked at each part */
		for (k = 0; k < e->texels; k++)
			if (e->texel[k].parts)
			{
				__m256i words = PORT_M(loadu_si256)((__m256i const *)(void const *)(e->texel[k].at + column));
				c[k][0] = PORT_EVEN_NUMBER(words, 0);
				c[k][1] = PORT_EVEN_NUMBER(words, 1);
				c[k][2] = PORT_EVEN_NUMBER(words, 2);
				c[k][3] = PORT_EVEN_NUMBER(words, 3);
			}
		for (k = 0; k < e->stages; k++)
		{
			wide_vec *out = s[e->stage[k].slot];
			if (!e->stage[k].weighed)
			{
				__m256i words = PORT_M(loadu_si256)((__m256i const *)(void const *)(e->texel[e->stage[k].from[0]].at + column));
				out[0] = PORT_EVEN_NUMBER(words, 0) * (wide_vec)small;
				out[1] = PORT_EVEN_NUMBER(words, 1) * (wide_vec)small;
				out[2] = PORT_EVEN_NUMBER(words, 2) * (wide_vec)small;
				out[3] = PORT_EVEN_NUMBER(words, 3) * (wide_vec)small;
			}
			else
			{
				wide_vec const *c0 = c[e->stage[k].from[0]], *c1 = c[e->stage[k].from[1]], *c2 = c[e->stage[k].from[2]],
					*c3 = c[e->stage[k].from[3]];
				wide_vec a = port_w_splat(e->stage[k].a), b = port_w_splat(e->stage[k].b);
#pragma clang loop unroll(full)
				for (part = 0; part < 4; part++)
				{
					wide_vec top = c0[part] + (c1[part] - c0[part]) * a;
					wide_vec bottom = c2[part] + (c3[part] - c2[part]) * a;
					out[part] = (top + (bottom - top) * b) * (wide_vec)small;
				}
			}
		}
		goto made;
	}
	for (k = 0; k < e->texels; k++)
	{
		__m256i words;
		if (!e->texel[k].parts)
			continue;
		words = PORT_M(loadu_si256)((__m256i const *)(void const *)(e->texel[k].at + column));
		for (part = 0; part < 4; part++)
			if ((e->texel[k].parts >> part) & 1)
				c[k][part] = PORT_EVEN_NUMBER(words, part);
	}
	for (k = 0; k < e->stages; k++)
	{
		wide_vec *out = s[e->stage[k].slot], a = port_w_splat(e->stage[k].a), b = port_w_splat(e->stage[k].b);
		wide_vec const *c0 = c[e->stage[k].from[0]], *c1 = c[e->stage[k].from[1]], *c2 = c[e->stage[k].from[2]],
			*c3 = c[e->stage[k].from[3]];
		if (!e->stage[k].weighed)
		{
			/* (one texel a pixel: straight to the register) */
			__m256i words = PORT_M(loadu_si256)((__m256i const *)(void const *)(e->texel[e->stage[k].from[0]].at + column));
			for (part = 0; part < 4; part++)
				if ((e->stage[k].own >> part) & 1)
					out[part] = PORT_EVEN_NUMBER(words, part) * (wide_vec)small;
		}
		else
			for (part = 0; part < 4; part++)
				if ((e->stage[k].own >> part) & 1)
				{
					wide_vec top = c0[part] + (c1[part] - c0[part]) * a;
					wide_vec bottom = c2[part] + (c3[part] - c2[part]) * a;
					out[part] = (top + (bottom - top) * b) * (wide_vec)small;
				}
		for (part = 1; part < e->stage[k].grey; part++)
			out[part] = out[0];
	}
made:
	if (e->moved && !PORT_W(even_move)(plan, state, band, in, s))
		return 0;
	state->counts->shaded += PORT_WIDE_LANES;
#ifdef PORT_WIDE_HALVES
	if (plan->code_eight)
	{
		PORT_W(program)(plan, s, colours);
		return 1;
	}
	/* (what the wide code knows by itself, the combiners for four read: a
	   grey's other parts, an alpha of 1, a texture of one colour) */
	for (k = 0; k < e->stages; k++)
	{
		wide_vec *out = s[e->stage[k].slot];
		for (part = 1; part < e->stage[k].grey; part++)
			out[part] = out[0];
		if (plan->textures[e->stage[k].slot - PORT_REG_T0].alpha_one)
			out[3] = port_w_splat(1.0f);
	}
	for (k = 0; plan->alike >> k; k++)
		if (plan->alike >> k & 1)
			for (part = 0; part < 4; part++)
				s[PORT_REG_T0 + k][part] = port_w_splat(plan->alike_value[k][part]);
	PORT_W(combine)(plan, band, s, (wide_vec *)colours);
#else
	plan->code_eight(s, colours);
#endif
	return 1;
}
#undef PORT_EVEN_NUMBER
#undef PORT_WIDE_NO_CODE
#endif

#undef PORT_W
#undef PORT_M
#undef PORT_W_ALL
#undef port_w_splat
#undef port_w_splati
#undef port_w_whole
#undef port_w_float
#undef port_w_bits
#undef port_w_least
#undef port_w_most
#undef port_w_down
#undef port_w_root
#undef port_w_select
#undef PORT_W_INLINE
#undef wide_vec
#undef wide_ivec

#endif
