/* Tests a line against the collision model of an object, in the pose and with the permutations that the
   object has at the moment. */

#ifndef COLLISION_MODEL_SEGMENT_TRACE_H
#define COLLISION_MODEL_SEGMENT_TRACE_H

struct s_collision_model_lookup;
union point3f;
union vector3f;
struct s_lookup_ray_result;

/* Tests the full displacement using BSP test flags. Returns the nearest hit or false with
   fraction FLT_MAX. The leaf list belongs to the last BSP tested, even if another supplied the hit. */
bool __fastcall collision_model_trace_segment(
	s_collision_model_lookup *lookup, long flags, const point3f *point, const vector3f *direction,
	s_lookup_ray_result *result);

#endif
