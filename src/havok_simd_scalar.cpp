// @flags /O2 /arch:SSE /Gr /GL-
// The inline constructor puts the value in the first component and clears the other three.
// havok_capsule_cast_segment gets this definition through havok_simd_scalar.h.
#ifndef UNKNOWN_1C58F0_INLINE
#define UNKNOWN_1C58F0_INLINE
#include "havok_simd_scalar.h"

// @retail 0x1c58f0
inline s_havok_simd_scalar::s_havok_simd_scalar(real value)
{
	scalar = _mm_set_ss(value);
}
#endif
