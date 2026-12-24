/* COLLISION_TEST_POINTS.H: the collision query between two points, as 0xd6f90 and 0x10b850 expand it (0x16a040 is the same
   function out of line) */
#ifndef COLLISION_TEST_POINTS_H
#define COLLISION_TEST_POINTS_H

#include "real_math_types.h"

struct s_collision_test_result;

bool __stdcall collision_trace_line(long flags, point3f const *point, vector3f const *vector,
	long ignore_object_index, long ignore_unit_index, s_collision_test_result *result);

static inline bool collision_test_points(long flags, point3f const *start, point3f const *end,
	long ignore_object_index, long ignore_unit_index, s_collision_test_result *result)
{
	vector3f vector;

	vector3d_from_points3d(start, end, &vector);
	return collision_trace_line(flags, start, &vector, ignore_object_index, ignore_unit_index, result);
}

#endif
