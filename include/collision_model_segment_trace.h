/* Tests a line against the collision model of an object, in the pose and with the permutations that the
   object has at the moment. */

#ifndef COLLISION_MODEL_SEGMENT_TRACE_H
#define COLLISION_MODEL_SEGMENT_TRACE_H

struct s_collision_model_lookup;
union point3f;
union vector3f;
struct s_lookup_ray_result;

/* Finds the nearest hit along the full offset direction, leaving the fraction at FLT_MAX on a miss. */
bool __fastcall collision_model_trace_segment(
	s_collision_model_lookup *lookup, long flags, const point3f *point, const vector3f *direction,
	s_lookup_ray_result *result);

#endif
