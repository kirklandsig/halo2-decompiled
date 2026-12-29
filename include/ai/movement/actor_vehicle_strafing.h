/* Steers vehicles that can strafe (move sideways) for the actors that drive them.
   Facing and throttle are set separately, so a vehicle can face one way and travel another. */

#ifndef ACTOR_VEHICLE_STRAFING_H
#define ACTOR_VEHICLE_STRAFING_H

union vector3f;

/* Set the vehicle's facing and throttle for travel toward the waypoint.
   Pass the address of the actor's path_direction as waypoint_offset so recovery from
   poor traction can change the direction and distance used on this pass.
   Strafe to keep a separate aim or goal facing, or when turn clearance scores below 0.9.
   Throttle gives forward and left input from -1 to 1 while the movement axis stays forward.
   The pass argument counts the steering passes within one tick. The first, number zero, saves
   the previous yaw and forward throttle. Initialize is_blocked before the call. Steering can
   clear it but never sets it. If it stays set, the actor cancels its boost request.
   Arrival sets reached_waypoint. Otherwise that flag stays unchanged. */
void __fastcall actor_update_strafing_vehicle(
	long actor_index, long object_index, vector3f const *waypoint_offset, vector3f *facing_out,
	short *movement_axis_out, vector3f *throttle_out, bool *is_blocked, bool *reached_waypoint,
	short pass);

#endif
