/* Tests a line against the instances of the level's geometry in one cluster. */

#ifndef COLLISION_CLUSTER_TRACE_H
#define COLLISION_CLUSTER_TRACE_H

#include "base_definitions.h"

union point3f;
union vector3f;
struct s_collision_test_result;

/* Returns true if a new instance hit shortens the segment ending at result->t.
   The caller advances current_instance_stamp once before the first cluster of a line trace.
   All clusters in that trace share the stamp so each instance is tested at most once.
   flags holds the query flags and test_flags holds their conversion for the BSP.
   With the any-hit flag, a hit sets the tree's cutoff to zero. The result keeps the hit fraction.
   The tree still tests whether the other child is reachable at that cutoff. */
bool __fastcall collision_trace_cluster_instances(
	long cluster_index, point3f const *point, vector3f const *vector, dword flags, dword test_flags,
	s_collision_test_result *result);

#endif
