/* Tests a line against the instances of the level's geometry in one cluster. */

#ifndef COLLISION_CLUSTER_TRACE_H
#define COLLISION_CLUSTER_TRACE_H

#include "base_definitions.h"

union point3f;
union vector3f;
struct s_collision_test_result;

/* Tests the segment from point to point + segment_offset against the cluster's tree of geometry instances,
   updating result and returning true if a new instance hit shortens the segment ending at result->t.
   The caller advances current_instance_stamp once before the first cluster of a line trace.
   All clusters in that trace share the stamp so each instance is tested at most once.
   flags holds the full query flags. test_flags holds bits 23 through 28 shifted down to bits 0 through 5
   by collision_flags_to_test_flags.
   With the any-hit flag, a hit sets the instance tree's cutoff to zero. The result keeps the hit fraction.
   This narrows the walk through the tree but does not end it at once, so the walk can still test
   further instances. */
bool __fastcall collision_trace_cluster_instances(
	long cluster_index, point3f const *point, vector3f const *segment_offset, dword flags, dword test_flags,
	s_collision_test_result *result);

#endif
