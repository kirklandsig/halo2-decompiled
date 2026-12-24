// @flags /O2 /GL-
// The box overlap test uses this comparison to exclude nearly parallel edges from contact selection.
#include <xmmintrin.h>

// All four comparisons use the first component of limit. Wherever compare exceeds that threshold,
// the corresponding component of vector takes the first value in replacement.
// @retail 0x305990
void __cdecl havok_vector_replace_above_limit(__m128 *vector, const __m128 *replacement, const __m128 *compare, const __m128 *limit)
{
	__m128 bound = *limit;
	__m128 original = *vector;
	__m128 mask = _mm_cmpgt_ps(*compare, _mm_shuffle_ps(bound, bound, 0));
	__m128 value = *replacement;
	*vector = _mm_or_ps(_mm_and_ps(mask, _mm_shuffle_ps(value, value, 0)), _mm_andnot_ps(mask, original));
}
