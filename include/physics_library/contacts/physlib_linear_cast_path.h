#ifndef PHYSLIB_LINEAR_CAST_PATH_H
#define PHYSLIB_LINEAR_CAST_PATH_H

#include <xmmintrin.h>
#include "layout_checks.h"

/* A linear cast sweeps one body along a straight path past another. Its input holds
   a copy of the world's pair query settings in the first four words, then the displacement
   and its length. Setting the path replaces the contact margin in the copy with the requested
   tolerance. physlib_pair_linear_cast reads tolerance and minimum_approach as floats. It adds the path
   length in extra_tolerance to every closest point search tolerance to include gaps the sweep can close.
   Reversing the cast copies tolerance, minimum_approach and extra_tolerance as words. */
class c_physlib_linear_cast_path
{
public:
	long dispatcher; /* Address of the dispatcher, which picks a query by the two shape types. */
	long collision_filter; /* Address of the filter. */
	long tolerance; /* Float bits. */
	long config; /* Address of the pair cast's tolerance and iteration settings. */
	__m128 displacement; /* Full displacement of the moving body. */
	long minimum_approach; /* Float bits. The cast rejects motion that closes the gap by this amount or less. */
	float extra_tolerance; /* Length of the displacement. */

	/* Stores the full displacement, its length and the requested tolerance. */
	void set(__m128 const *displacement, long tolerance_bits);
};

CHECK_OFFSET(c_physlib_linear_cast_path, displacement, 0x10);
CHECK_OFFSET(c_physlib_linear_cast_path, minimum_approach, 0x20);
CHECK_OFFSET(c_physlib_linear_cast_path, extra_tolerance, 0x24);

#endif
