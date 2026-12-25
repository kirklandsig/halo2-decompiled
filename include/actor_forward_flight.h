/* Forward flight of an actor. */

#ifndef ACTOR_FORWARD_FLIGHT_H
#define ACTOR_FORWARD_FLIGHT_H

union vector3f;

/* When idle or at a waypoint, the vehicle replaces path_offset with a point two units straight ahead. */
void __stdcall actor_update_forward_flight(
	long actor_index, long object_index, vector3f *path_offset, vector3f *facing_out,
	short *movement_axis_out, vector3f *throttle_out, bool *is_blocked_out, bool *reached_waypoint,
	short pass);

#endif
