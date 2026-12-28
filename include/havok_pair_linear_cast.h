/* A linear cast sweeps the first shape past the second to find when they touch. */

#ifndef HAVOK_PAIR_LINEAR_CAST_H
#define HAVOK_PAIR_LINEAR_CAST_H

#include <xmmintrin.h>

/* The first two rows hold a moving body's previous and current centers of mass or a placed query shape's
   bounds. The last four hold three rotation columns and the translation, as in s_havok_query_placement. */
enum
{
	_havok_placement_row_translation = 5,
	k_havok_placement_row_count = 6
};

// The cast copies all six vectors one at a time and changes only the translation in the last row.
struct s_havok_placement_vectors
{
	__m128 rows[k_havok_placement_row_count];

	s_havok_placement_vectors(const s_havok_placement_vectors &other);
};

/* Sweeps the moving body past the target and reports when they touch.
   Each body has the fields of s_havok_collidable_body in havok_collidable_body.h. query has the layout of
   c_havok_linear_cast_path in havok_linear_cast_path.h.
   The query's displacement is the full movement of the moving body. Before testing approach, the nearest initial point
   below the query tolerance goes to the optional start collector. The fourth component of its contact
   position holds the signed gap.
   The hit collector gets the fraction of travel in that same component, and only if the sweep closes the gap
   and exceeds the minimum approach along the initial normal. If iterations run out, it gets the last estimate. */
void __cdecl havok_pair_linear_cast(
	void const *moving_body, void const *target_body, void const *query,
	void *hit_collector, void *start_collector);

#endif
