/* The capsule cast uses a scalar stored in the first component of a vector. */

#ifndef PHYSLIB_SIMD_SCALAR_H
#define PHYSLIB_SIMD_SCALAR_H

#include "base_definitions.h"
#include <xmmintrin.h>

/* The low component holds the fraction along the capsule axis used to find the side normal.
   The other three components are zero. */
struct s_physlib_simd_scalar
{
	__m128 scalar;
	s_physlib_simd_scalar(real value);
};

/* The capsule cast uses the inline constructor. */
#include "physlib_simd_scalar.cpp"

#endif
