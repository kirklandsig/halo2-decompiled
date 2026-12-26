/* An actor on foot turns, walks, jumps or climbs to reach the next point on its path. */

#ifndef ACTOR_BIPED_STEERING_H
#define ACTOR_BIPED_STEERING_H

union vector3f;

/* path_offset points from the actor to the waypoint. Writes the facing, walking axis (0 forward,
   1 backward, 2 right, 3 left) and throttle (positive i forward, positive j left).
   Writes turning only when deciding whether to turn in place. Pass the actor's has_reached_waypoint
   as reached because the walking test reads it back. Vertical steps can leave it unchanged. */
void __stdcall actor_update_biped_movement(
	long actor_index, vector3f const *path_offset, vector3f *facing_out, short *axis_out, vector3f *movement_out,
	bool *turning, bool *reached);

#endif
