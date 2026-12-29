/* The test for something in the way between two points, for the files that expand it in place.
   collision_trace_between_points is the same test as an ordinary function. */
#ifndef COLLISION_TEST_POINTS_H
#define COLLISION_TEST_POINTS_H

#include "real_math_types.h"
#include "collision_queries.h"

struct s_collision_test_result;

/* Returns true on a hit and writes the nearest hit to result, or any hit if the flags request it.
   A miss writes end and fraction 1. Use NONE for either object that need not be excluded. */
static inline bool collision_test_points(long flags, point3f const *start, point3f const *end,
	long ignore_object_index, long other_ignored_object_index, s_collision_test_result *result)
{
	vector3f vector;

	vector3d_from_points3d(start, end, &vector);
	return collision_trace_line(flags, start, &vector, ignore_object_index, other_ignored_object_index, result);
}

#endif
