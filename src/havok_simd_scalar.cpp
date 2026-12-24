// @flags /O2 /arch:SSE /Gr /GL-
// The constructor is inline: Havok's capsule cast (0x2de1b0,
// src/havok_capsule_ray_cast.cpp) sees its body through include/havok_simd_scalar.h.
#ifndef UNKNOWN_1C58F0_INLINE
#define UNKNOWN_1C58F0_INLINE
#include "havok_simd_scalar.h"

// Stores a real value in the first component of a vector and sets the other components to zero.
// @retail 0x1c58f0
inline s_havok_simd_scalar::s_havok_simd_scalar(real arg_0)
{
	field_0 = _mm_set_ss(arg_0);
}
#endif
