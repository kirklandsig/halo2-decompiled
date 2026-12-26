/* Tests a line against the collision model of an object, in the pose and with the permutations that the
   object has at the moment. */

#ifndef COLLISION_MODEL_SEGMENT_TRACE_H
#define COLLISION_MODEL_SEGMENT_TRACE_H

#include "collision_bsp_queries.h"
struct s_collision_model_lookup;
union point3f;
union vector3f;

/* The hit keeps the node and region separately as well as in the packed BSP key. */
struct s_lookup_ray_result
{
	dword bsp_key;
	short node_index;
	short region_index;
	s_bsp_trace_result hit;
};

/* Returns true if the world-space segment hits the object's collision model.
   Tests the full displacement using BSP test flags. A hit gives the nearest fraction,
   the BSP key, node and region, and a plane in node space. A miss returns false with fraction FLT_MAX.
   The leaf list belongs to the last BSP tested, even if another supplied the hit. */
bool __fastcall collision_model_trace_segment(
	s_collision_model_lookup *lookup, long flags, const point3f *point, const vector3f *direction,
	s_lookup_ray_result *result);

#endif
