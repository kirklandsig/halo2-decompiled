/* Actors driving vehicles that can strafe steer and control throttle separately. */

#ifndef ACTOR_VEHICLE_STRAFING_H
#define ACTOR_VEHICLE_STRAFING_H

union vector3f;

/* Strafe to keep aiming off the path or to avoid a blocked turn. Sideways motion goes into throttle
   while the movement axis stays forward. Pass zero saves the starting yaw and throttle for this tick. */
void __fastcall actor_update_strafing_vehicle(
	long actor_index, long object_index, vector3f const *waypoint_offset, vector3f *facing_out,
	short *movement_axis_out, vector3f *throttle_out, bool *is_blocked_out, bool *reached_waypoint,
	short pass);

#endif
