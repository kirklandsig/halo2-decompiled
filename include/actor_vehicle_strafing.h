/* Actors driving vehicles that can strafe steer and control throttle separately. */

#ifndef ACTOR_VEHICLE_STRAFING_H
#define ACTOR_VEHICLE_STRAFING_H

union vector3f;

/* Set the vehicle's facing and throttle for travel toward the waypoint.
   Pass the address of the actor's path_direction as waypoint_offset so recovery from
   poor traction can change the direction and distance used on this pass.
   Strafe to keep a separate aim or goal facing, or when turn clearance scores below 0.9.
   Throttle gives forward and left input from -1 to 1 while the movement axis stays forward.
   Pass zero saves yaw and forward throttle. Steering can clear is_blocked_out but never sets it.
   Arrival sets reached_waypoint. Otherwise that flag stays unchanged. */
void __fastcall actor_update_strafing_vehicle(
	long actor_index, long object_index, vector3f const *waypoint_offset, vector3f *facing_out,
	short *movement_axis_out, vector3f *throttle_out, bool *is_blocked_out, bool *reached_waypoint,
	short pass);

#endif
