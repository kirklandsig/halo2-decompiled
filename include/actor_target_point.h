/* The point of a prop at which an actor aims. */

#ifndef ACTOR_TARGET_POINT_H
#define ACTOR_TARGET_POINT_H

union point3f;
struct s_path_node_position;

/* Use the current target's marker if available, otherwise its stored torso point.
   Either output can be NULL. Only a requested path conversion can fail, after writing the world point. */
bool __fastcall actor_get_prop_aim_point(
	long actor_index, long prop_ref_index, point3f *world_point_out, s_path_node_position *path_point_out);

#endif
