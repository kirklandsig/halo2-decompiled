/* The point of a prop at which an actor aims. */

#ifndef ACTOR_TARGET_POINT_H
#define ACTOR_TARGET_POINT_H

union point3f;
struct s_path_node_position;

/* For the current target, look for the chosen marker on its outermost parent. Otherwise use
   the prop's stored torso point. Either output can be NULL. A failed path conversion returns
   false and writes world coordinates to both requested points, leaving the path's output_index unchanged. */
bool __fastcall actor_get_prop_aim_point(
	long actor_index, long prop_ref_index, point3f *world_point_out, s_path_node_position *path_point_out);

#endif
