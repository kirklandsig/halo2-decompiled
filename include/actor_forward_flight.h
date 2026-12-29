/* Flying vehicles that cannot strafe steer around obstacles and keep flying past a waypoint. */

#ifndef ACTOR_FORWARD_FLIGHT_H
#define ACTOR_FORWARD_FLIGHT_H

union vector3f;

/* Compute the facing and throttle for forward flight toward the next waypoint.
   When idle or at a waypoint, replace path_offset with a vector two units straight ahead.
   The caller runs another pass in the same tick when the actor advances to the next waypoint.
   Pass zero saves the previous turn and throttle. Each throttle component stays in [-1, 1].
   With vehicle settings, clear is_blocked even if clearance fails. Without them, leave path_offset
   and both flags unchanged and give zero throttle. */
void __stdcall actor_update_forward_flight(
	long actor_index, long object_index, vector3f *path_offset, vector3f *facing_out,
	short *movement_axis_out, vector3f *throttle_out, bool *is_blocked, bool *reached_waypoint,
	short pass);

#endif
