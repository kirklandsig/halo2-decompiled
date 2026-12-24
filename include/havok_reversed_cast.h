// When a linear cast swaps the two shapes, it reverses the direction of travel. The cast collector
// converts hits back to the caller's frame.

#ifndef HAVOK_REVERSED_CAST_H
#define HAVOK_REVERSED_CAST_H
#include "havok_flip_collectors.h"

struct s_havok_swapped_cast_header
{
	long field_0;
	long field_4;
	long field_8;
	long field_c;
};

struct s_havok_swapped_cast_query
{
	s_havok_swapped_cast_header header;
	__m128 direction;
	long minimum_approach;
	long extra_tolerance;
};

typedef c_havok_flip_cast_collector c_havok_reversed_cast_collector;

extern __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4];

// Reversing the cast leaves the minimum approach and extra tolerance unchanged.
inline void havok_pair_reverse_cast_query(s_havok_swapped_cast_query *swapped, s_havok_swapped_cast_query const *query)
{
	swapped->header = query->header;
	swapped->minimum_approach = query->minimum_approach;
	swapped->extra_tolerance = query->extra_tolerance;
	swapped->direction = _mm_xor_ps(query->direction, *(__m128 const *)g_havok_vector_sign_mask);
}

#endif
