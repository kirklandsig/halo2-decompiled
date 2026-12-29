/* An actor on foot turns, walks, jumps or climbs to reach the next point on its path. */

#ifndef ACTOR_BIPED_STEERING_H
#define ACTOR_BIPED_STEERING_H

union vector3f;

/* Chooses the biped's facing, walking axis and throttle for a path or a direct move.
   path_offset points from the actor to the waypoint or holds the requested movement vector.
   The walking axis is 0 forward, 1 backward, 2 right or 3 left.
   movement_out receives the throttle. Positive i moves forward and positive j moves left.
   turning receives true if the actor must turn in place before it can walk. It is written only while the
   actor is moving and has not reached its waypoint.
   reached receives true if horizontal distance is less than the arrival radius and false without a path to follow.
   Some jump, ledge and vertical steps set it by tests of their own. Pass the actor's has_reached_waypoint
   as reached because the walking test reads it back. Vertical steps can leave it unchanged. */
void __stdcall actor_update_biped_movement(
	long actor_index, vector3f const *path_offset, vector3f *facing_out, short *axis_out, vector3f *movement_out,
	bool *turning, bool *reached);

#endif
