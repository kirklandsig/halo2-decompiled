/* Tests a line against the instances of the level's geometry in one cluster. */

#ifndef COLLISION_CLUSTER_TRACE_H
#define COLLISION_CLUSTER_TRACE_H

#include "base_definitions.h"

union point3f;
union vector3f;
struct s_collision_test_result;

/* Returns true if a new instance hit shortens the segment ending at result->t. Skips instances
   already tested in this walk. flags holds the query flags and test_flags their conversion
   for the BSP. The any-hit flag stops the search at the first hit. */
bool __fastcall collision_trace_cluster_instances(
	long cluster_index, point3f const *point, vector3f const *vector, dword flags, dword test_flags,
	s_collision_test_result *result);

#endif
