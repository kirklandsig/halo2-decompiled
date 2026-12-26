/* Each tick an actor steers its unit or vehicle, checks whether it is stuck and chooses whether to crouch. */

#ifndef ACTOR_MOVEMENT_H
#define ACTOR_MOVEMENT_H

/* actor_refresh_movement_state chooses the steering routine for this tick. */
enum e_actor_steering_mode
{
	_actor_steer_unit = 0,
	_actor_skip_steering,
	_actor_steer_flight,
	_actor_steer_strafing_vehicle,
	_actor_steer_forward_flight,
	_actor_steer_by_arc
};

/* Update steering, check progress and set the crouch request and update the idle animation.
   Direct movement bypasses path advancement. Otherwise the actor can reach several waypoints in one tick
   while it keeps moving. Vehicle and flight steering save the previous tick's values on pass 0. */
void __fastcall actor_update_movement(long actor_index);

#endif
