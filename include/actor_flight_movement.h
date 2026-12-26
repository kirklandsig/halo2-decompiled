/* Flying units and vehicles that can strafe switch between forward flight and hovering near a waypoint. */

#ifndef ACTOR_FLIGHT_MOVEMENT_H
#define ACTOR_FLIGHT_MOVEMENT_H

union vector3f;

/* Compute facing and throttle for a flying unit or a vehicle that can strafe.
   Hover when the turn is too tight or an obstacle stops forward flight. At rest or on arrival, turn in place.
   Pass zero saves the previous turn and throttle. Each throttle component stays in [-1, 1].
   Arrival sets reached_waypoint and leaves throttle at zero. Hovering leaves is_blocked_out unchanged. */
void __stdcall actor_update_flight_movement(
	long actor_index, long object_index, vector3f const *path_offset, vector3f *facing_out,
	short *movement_axis_out, vector3f *throttle_out, bool *is_blocked_out, bool *reached_waypoint,
	short pass);

#endif
