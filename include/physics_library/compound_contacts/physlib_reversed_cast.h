/* A linear cast tests one shape along a straight path past another. Swapping the shapes
   reverses the direction of travel. c_physlib_flip_cast_collector in physlib_flip_collectors.h converts hits back
   to the caller's frame. */

#ifndef PHYSLIB_REVERSED_CAST_H
#define PHYSLIB_REVERSED_CAST_H

#include "physlib_flip_collectors.h"

enum { k_physlib_vector_lane_count = 4 };

/* A reversed cast copies the dispatch table, filter, distance tolerance and cast settings as four words. */
struct s_physlib_swapped_cast_header
{
	long dispatcher;
	long collision_filter;
	long tolerance; /* Float bits. */
	long cast_settings_address; /* Points to the cast tolerance and iteration limit. */
};

/* Like s_physlib_linear_cast_query, this copies the distance limits of s_physlib_linear_cast_input
   as float bits. Here the dispatcher is copied as a word too. */
struct s_physlib_swapped_cast_query
{
	s_physlib_swapped_cast_header header;
	__m128 displacement; /* Full movement of the first body, not a unit vector. */
	long minimum_approach; /* Motion along the starting normal must close the gap by more than this. */
	long extra_tolerance; /* Volume casts add the path length to the closest point search tolerance. */
};

/* Four words with only the sign bit set. An exclusive or with them negates a vector. */
extern __declspec(align(16)) const unsigned long g_physlib_vector_sign_mask[k_physlib_vector_lane_count];

/* Copies the cast query and reverses its direction of travel.
   The header, minimum approach and extra tolerance stay unchanged. */
inline void physlib_pair_reverse_cast_query(s_physlib_swapped_cast_query *swapped,
	s_physlib_swapped_cast_query const *query)
{
	swapped->header = query->header;
	swapped->minimum_approach = query->minimum_approach;
	swapped->extra_tolerance = query->extra_tolerance;
	swapped->displacement = _mm_xor_ps(query->displacement, *(__m128 const *)g_physlib_vector_sign_mask);
}

#endif
