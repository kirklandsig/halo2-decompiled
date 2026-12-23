/* COLLISION_TEST_POINTS.H: the collision query between two points, as 0xd6f90 and 0x10b850 expand it (0x16a040 is the same
   function out of line) */
#ifndef COLLISION_TEST_POINTS_H
#define COLLISION_TEST_POINTS_H

#include "unknown_0259d0.h"

struct s_collision_result_1697c0;

bool __stdcall function_1697c0(long flags, point3f const *point, vector3f const *vector,
	long ignore_object_index, long ignore_unit_index, s_collision_result_1697c0 *result);

static inline bool collision_test_points(long flags, point3f const *start, point3f const *end,
	long ignore_object_index, long ignore_unit_index, s_collision_result_1697c0 *result)
{
	vector3f vector;

	vector3d_from_points3d(start, end, &vector);
	return function_1697c0(flags, start, &vector, ignore_object_index, ignore_unit_index, result);
}

#endif
