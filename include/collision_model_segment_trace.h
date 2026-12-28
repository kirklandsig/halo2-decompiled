/* Tests a line segment against an object's collision model in its current pose.
   The object selects a version of each model region, called a permutation. */

#ifndef COLLISION_MODEL_SEGMENT_TRACE_H
#define COLLISION_MODEL_SEGMENT_TRACE_H

#include "collision_bsp_queries.h"
struct s_collision_model_lookup;
union point3f;
union vector3f;

/* The result of collision_model_trace_segment: the hit, and the BSP, node and region it belongs to.
   Each BSP divides space with planes. Its leaves lead to surfaces of the model.
   node_index selects the model node whose transform places the BSP in the world.
   The hit keeps the model node and region separately as well as in the packed BSP key. */
struct s_lookup_ray_result
{
	dword bsp_key;
	short node_index;
	short region_index;
	s_bsp_trace_result hit;
};

/* Returns true if the world-space segment hits the object's collision model.
   Tests the full displacement. test_flags has the few flags of a test of one tree, which s_bsp_trace_context
   (collision_bsp_queries.h) describes, not the query flags of collision_flags.h. A hit gives the nearest fraction,
   the BSP key, node and region, and a plane in node space. A miss returns false with fraction FLT_MAX.
   The leaf list belongs to the last BSP tested, even if another supplied the hit.
   If the walk selects no BSP, the leaf count and list stay untouched. */
bool __fastcall collision_model_trace_segment(
	s_collision_model_lookup *lookup, long test_flags, const point3f *point, const vector3f *segment_offset,
	s_lookup_ray_result *result);

#endif
