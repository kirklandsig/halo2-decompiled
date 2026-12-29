/* Flying units and flying vehicles that can strafe switch between forward flight and hovering. */

#ifndef ACTOR_FLIGHT_MOVEMENT_H
#define ACTOR_FLIGHT_MOVEMENT_H

union vector3f;

/* Compute facing and throttle for a flying unit or a flying vehicle that can strafe.
   path_offset is the world vector from the object to the waypoint or the direct movement vector.
   Hover when the turn is too tight or an obstacle stops forward flight. At rest or on arrival, turn in place.
   The caller runs another pass in the same tick each time the actor reaches a waypoint and has a next one.
   Pass zero saves the previous turn and throttle. Each throttle component stays in [-1, 1].
   Arrival sets reached_waypoint and leaves throttle at zero. A flag already set on entry counts as arrival.
   Only forward flight clears is_blocked. All other cases leave it unchanged. */
void __stdcall actor_update_flight_movement(
	long actor_index, long object_index, vector3f const *path_offset, vector3f *facing_out,
	short *movement_axis_out, vector3f *throttle_out, bool *is_blocked, bool *reached_waypoint,
	short pass);

#endif
