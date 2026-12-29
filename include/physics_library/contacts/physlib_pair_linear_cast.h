/* A linear cast sweeps the first shape past the second to find when they touch. */

#ifndef PHYSLIB_PAIR_LINEAR_CAST_H
#define PHYSLIB_PAIR_LINEAR_CAST_H

#include <xmmintrin.h>

/* The first two rows hold a moving body's previous and current centers of mass or a placed query shape's
   bounds. The last four hold three rotation columns and the translation, as in s_physlib_query_placement. */
enum
{
	_physlib_placement_row_translation = 5,
	k_physlib_placement_row_count = 6
};

// The cast copies all six vectors one at a time and changes only the translation in the last row.
struct s_physlib_placement_vectors
{
	__m128 rows[k_physlib_placement_row_count];

	s_physlib_placement_vectors(const s_physlib_placement_vectors &other);
};

/* Sweeps the moving body past the target and reports when they touch.
   Each body has the fields of s_physlib_collidable_body in physlib_collidable_body.h. query has the layout of
   c_physlib_linear_cast_path in physlib_linear_cast_path.h.
   The query's displacement is the full movement of the moving body.
   Both collectors have the layout of c_physlib_collision_point_collector in physlib_flip_collectors.h.
   The optional start_collector gets the nearest starting point if its signed gap is below the query
   tolerance, even if the sweep misses. The fourth component of the contact position holds the gap.
   hit_collector gets the fraction of travel in that component. The sweep must close the gap and approach
   the target by more than minimum_approach along the initial normal.
   The cast refines the fraction by moving a copy of the body in steps. If it reaches the iteration limit,
   hit_collector gets the last estimate. */
void __cdecl physlib_pair_linear_cast(
	void const *moving_body, void const *target_body, void const *query,
	void *hit_collector, void *start_collector);

#endif
