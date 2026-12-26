/* An actor on foot turns, walks, jumps or climbs to reach the next point on its path. */

#ifndef ACTOR_BIPED_STEERING_H
#define ACTOR_BIPED_STEERING_H

union vector3f;

/* Chooses the biped's facing, walking axis and throttle for a path or a direct move.
   path_offset points from the actor to the waypoint or holds the requested movement vector.
   The walking axis is 0 forward, 1 backward, 2 right or 3 left.
   Positive throttle i moves forward and positive j moves left.
   Writes turning only when deciding whether to turn in place. Pass the actor's has_reached_waypoint
   as reached because the walking test reads it back. Vertical steps can leave it unchanged. */
void __stdcall actor_update_biped_movement(
	long actor_index, vector3f const *path_offset, vector3f *facing_out, short *axis_out, vector3f *movement_out,
	bool *turning, bool *reached);

#endif
