/* The test for something in the way between two points, for the files that expand it in place.
   collision_trace_between_points is the same test as an ordinary function. */
#ifndef COLLISION_TEST_POINTS_H
#define COLLISION_TEST_POINTS_H

#include "real_math_types.h"

struct s_collision_test_result;

bool __stdcall collision_trace_line(long flags, point3f const *point, vector3f const *vector,
	long ignore_object_index, long ignore_unit_index, s_collision_test_result *result);

/* Tests the line from start to end, with the query flags of collision_trace_line, and leaves out the two
   objects to ignore (NONE for none). */
static inline bool collision_test_points(long flags, point3f const *start, point3f const *end,
	long ignore_object_index, long ignore_unit_index, s_collision_test_result *result)
{
	vector3f vector;

	vector3d_from_points3d(start, end, &vector);
	return collision_trace_line(flags, start, &vector, ignore_object_index, ignore_unit_index, result);
}

#endif
