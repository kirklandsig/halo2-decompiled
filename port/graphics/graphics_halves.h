/* port/graphics/graphics_halves.h: implements the software renderer's
   eight-lane operations with two four-lane registers.

   graphics_lanes.h selects these operations for SSE4.1 and for 64-bit ARM
   through graphics_neon.h. Processing eight pixels together lets them share
   decisions even when the arithmetic runs four pixels at a time.

   Only the operand combinations used by the renderer need to match AVX2.
   For example, port_halves_fmadd_ps multiplies and adds separately.
   Its callers in the renderer choose products that fit exactly in a float, so only the
   addition rounds, just as in the fused operation. */

#ifndef PORT_GRAPHICS_HALVES_H
#define PORT_GRAPHICS_HALVES_H

PORT_BUILT_FOR("sse4.1")
#define PORT_HALVES static inline __attribute__((always_inline))
PORT_HALVES __m128 port_halves_low(__m256 v) { return __builtin_shufflevector(v, v, 0, 1, 2, 3); }
PORT_HALVES __m128 port_halves_high(__m256 v) { return __builtin_shufflevector(v, v, 4, 5, 6, 7); }
PORT_HALVES __m256 port_halves_both(__m128 a, __m128 b)
{
	return __builtin_shufflevector(a, b, 0, 1, 2, 3, 4, 5, 6, 7);
}
PORT_HALVES __m128i port_halves_lowi(__m256i v) { return __builtin_shufflevector(v, v, 0, 1); }
PORT_HALVES __m128i port_halves_highi(__m256i v) { return __builtin_shufflevector(v, v, 2, 3); }
PORT_HALVES __m256i port_halves_bothi(__m128i a, __m128i b) { return __builtin_shufflevector(a, b, 0, 1, 2, 3); }
/* a step of one or two registers, done to each half */
#define PORT_HALVES_ONE(name, type, from, both, low, high) \
	PORT_HALVES type port_halves_##name(from v) { return both(_mm_##name(low(v)), _mm_##name(high(v))); }
#define PORT_HALVES_TWO(name, step, type, both, low, high) \
	PORT_HALVES type port_halves_##name(type a, type b) { return both(step(low(a), low(b)), step(high(a), high(b))); }
#define PORT_HALVES_WHOLE(name, step) \
	PORT_HALVES_TWO(name, step, __m256i, port_halves_bothi, port_halves_lowi, port_halves_highi)
#define PORT_HALVES_FLOAT(name, step) \
	PORT_HALVES_TWO(name, step, __m256, port_halves_both, port_halves_low, port_halves_high)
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
PORT_HALVES __m256i port_halves_setzero_si256(void)
{
	return port_halves_bothi(_mm_setzero_si128(), _mm_setzero_si128());
}
PORT_HALVES __m256i port_halves_setr_epi32(int a, int b, int c, int d, int e, int f, int g, int h)
{
	return port_halves_bothi(_mm_setr_epi32(a, b, c, d), _mm_setr_epi32(e, f, g, h));
}
#define port_halves_setr_epi8(a, b, c, d, e, f, g, h, i, j, k, l, m, n, o, p, ...) \
	port_halves_bothi(_mm_setr_epi8(a, b, c, d, e, f, g, h, i, j, k, l, m, n, o, p), _mm_setr_epi8(__VA_ARGS__))
PORT_HALVES __m256 port_halves_loadu_ps(float const *p)
{
	return port_halves_both(_mm_loadu_ps(p), _mm_loadu_ps(p + 4));
}
PORT_HALVES __m256 port_halves_load_ps(float const *p)
{
	return port_halves_both(_mm_load_ps(p), _mm_load_ps(p + 4));
}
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
/* Widen four lanes to eight. The x86 casts leave the upper half undefined.
   Every caller fills it next with an insert, so any value may stand there. */
#define port_halves_castps128_ps256(v) port_halves_both((v), (v))
#define port_halves_castsi128_si256(v) port_halves_bothi((v), (v))
/* WHICH is 1, the upper half, wherever it is asked for */
#define port_halves_insertf128_ps(v, half, which) port_halves_both(port_halves_low(v), (half))
#define port_halves_inserti128_si256(v, half, which) port_halves_bothi(port_halves_lowi(v), (half))
#define port_halves_extracti128_si256(v, which) port_halves_highi(v)
/* Swaps the two halves of v. This is right only for the arguments the
   renderer passes: the same register as v and as same, and 1 as order. */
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
/* Make a mask with bit n set in each lane (0 <= n <= 31).
   Adding n to the exponent of 1.0f gives 2^n. For n = 31 the result
   exceeds the signed integer range. The x86 conversion returns
   0x80000000 in that case, exactly the mask we need. graphics_neon.h
   gives the same result on ARM. */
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
/* All callers pass 1 for way, rounding down. */
#define port_halves_round_ps(v, way) \
	port_halves_both(_mm_floor_ps(port_halves_low(v)), _mm_floor_ps(port_halves_high(v)))
#define port_halves_shuffle_ps(a, b, order) \
	port_halves_both(_mm_shuffle_ps(port_halves_low(a), port_halves_low(b), order), \
		_mm_shuffle_ps(port_halves_high(a), port_halves_high(b), order))

/* Turns each lane's word index into the consecutive byte indices for
   port_halves_pick. The low three bits select the word. */
PORT_HALVES __m128i port_halves_picks(__m128i at)
{
	at = _mm_shuffle_epi8(_mm_slli_epi32(_mm_and_si128(at, _mm_set1_epi32(7)), 2),
		_mm_setr_epi8(0, 0, 0, 0, 4, 4, 4, 4, 8, 8, 8, 8, 12, 12, 12, 12));
	return _mm_add_epi8(at, _mm_set1_epi32(0x03020100));
}
/* Returns the 16 bytes that picks selects from the 32 bytes of v.
   Each shuffle reads one half. Adding 0x70 sets the high bit for indices
   16 to 31. Subtracting 0x10 sets it for indices 0 to 15. A shuffle gives
   zero for those bytes, so only the selected half contributes to the OR. */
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
	return _mm_movelh_ps(_mm_cvtpd_ps(__builtin_shufflevector(v, v, 0, 1)),
		_mm_cvtpd_ps(__builtin_shufflevector(v, v, 2, 3)));
}
#undef PORT_HALVES
PORT_BUILT_END

#endif
