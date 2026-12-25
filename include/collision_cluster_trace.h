/* Tests a line against the instances of the level's geometry in one cluster. */

#ifndef COLLISION_CLUSTER_TRACE_H
#define COLLISION_CLUSTER_TRACE_H

#include "base_definitions.h"

union point3f;
union vector3f;
struct s_collision_test_result;

/* Tests a line against the instances of the level's geometry in a cluster. */
bool __fastcall collision_trace_cluster_instances(
	long cluster_index, point3f const *point, vector3f const *vector, dword flags, dword test_flags,
	s_collision_test_result *result);

#endif
