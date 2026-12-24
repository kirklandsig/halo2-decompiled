#ifndef HAVOK_SIMD_SCALAR_H
#define HAVOK_SIMD_SCALAR_H
#include "base_definitions.h"
#include <xmmintrin.h>

// a value in the first term of a vector
struct s_havok_simd_scalar
{
	__m128 field_0;
	s_havok_simd_scalar(real arg_0);
};
#include "../src/havok_simd_scalar.cpp"
#endif
