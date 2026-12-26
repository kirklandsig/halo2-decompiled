/* Actors and vehicles that can hover or fly forward use the next waypoint to choose a facing and throttle. */

#ifndef ACTOR_FLIGHT_MOVEMENT_H
#define ACTOR_FLIGHT_MOVEMENT_H

union vector3f;

/* Hover when the turn is too tight or an obstacle stops forward flight. At rest or on arrival, turn in place.
   Pass zero saves the previous turn and throttle. Each pass limits throttle to [-1, 1] on each object axis. */
void __stdcall actor_update_flight_movement(
	long actor_index, long object_index, vector3f const *path_offset, vector3f *facing_out,
	short *movement_axis_out, vector3f *throttle_out, bool *is_blocked_out, bool *reached_waypoint,
	short pass);

#endif
