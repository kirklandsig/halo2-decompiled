/* The point of a prop at which an actor aims. */

#ifndef ACTOR_TARGET_POINT_H
#define ACTOR_TARGET_POINT_H

union point3f;
struct s_path_node_position;

/* Uses the current target's marker from actor_select_target_marker if available, else the stored torso
   point. */
bool __fastcall actor_get_prop_aim_point(
	long actor_index, long prop_ref_index, point3f *world_point_out, s_path_node_position *path_point_out);

#endif
