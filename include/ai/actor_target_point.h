/* An actor aims at a marker or the last known torso position of a prop (an object or swarm). */

#ifndef ACTOR_TARGET_POINT_H
#define ACTOR_TARGET_POINT_H

union point3f;
struct s_path_node_position;

/* Finds the prop's aim point in world or path coordinates. If the actor has chosen a marker for
   its current target, look for it on the outermost parent. Use the stored torso point
   for all other cases, including a missing marker. Either output can be NULL.
   Returns true unless a requested path conversion fails. On failure, it writes world
   coordinates to each requested point and leaves the path's binding_index unchanged. */
bool __fastcall actor_get_prop_aim_point(
	long actor_index, long prop_ref_index, point3f *world_point_out, s_path_node_position *path_point_out);

#endif
