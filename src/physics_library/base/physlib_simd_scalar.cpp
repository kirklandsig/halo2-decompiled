// @flags /O2 /arch:SSE /Gr /GL-
// The inline constructor puts the value in the first component and clears the other three.
// physlib_capsule_cast_segment gets this definition through physlib_simd_scalar.h.
#ifndef PHYSLIB_SIMD_SCALAR_INLINE
#define PHYSLIB_SIMD_SCALAR_INLINE
#include "physlib_simd_scalar.h"

// @retail 0x1c58f0
inline s_physlib_simd_scalar::s_physlib_simd_scalar(real value)
{
	scalar = _mm_set_ss(value);
}
#endif
