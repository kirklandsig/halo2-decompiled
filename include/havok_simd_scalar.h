// The capsule cast uses a scalar stored in the first component of a vector.
#ifndef HAVOK_SIMD_SCALAR_H
#define HAVOK_SIMD_SCALAR_H
#include "base_definitions.h"
#include <xmmintrin.h>

struct s_havok_simd_scalar
{
	__m128 scalar;
	s_havok_simd_scalar(real value);
};
#include "../src/havok_simd_scalar.cpp"
#endif
