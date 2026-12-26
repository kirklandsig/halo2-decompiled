/* A linear cast sweeps the first shape past the second to find when they touch. */

#ifndef HAVOK_PAIR_LINEAR_CAST_H
#define HAVOK_PAIR_LINEAR_CAST_H

#include <xmmintrin.h>

// The cast copies all six vectors one at a time and changes only the translation in the last row.
struct s_havok_placement_vectors
{
	__m128 rows[6];

	s_havok_placement_vectors(const s_havok_placement_vectors &other);
};

/* The query direction is the full displacement. Before testing approach, send the nearest initial point
   below the query tolerance to the optional start collector, with the signed gap in w.
   The hit collector gets the fraction of travel in w only if the sweep closes the gap and exceeds the
   minimum approach along the initial normal. If iterations run out, report the last estimate. */
void __cdecl havok_pair_linear_cast(
	void const *moving_body, void const *target_body, void const *query,
	void *hit_collector, void *start_collector);

#endif
