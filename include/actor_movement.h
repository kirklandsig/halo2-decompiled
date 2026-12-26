/* The movement update of an actor: it picks the direction to move in, runs the steering for the actor's
   unit or the kind of vehicle it drives, notices when the actor stays in one place and decides whether
   it crouches. */

#ifndef ACTOR_MOVEMENT_H
#define ACTOR_MOVEMENT_H

// actor_refresh_movement_state chooses the steering routine for this tick.
enum e_actor_steering_mode
{
	_actor_steer_unit = 0,
	_actor_skip_steering,
	_actor_steer_flight,
	_actor_steer_strafing_vehicle,
	_actor_steer_forward_flight,
	_actor_steer_by_arc
};

/* Direct movement bypasses path advancement. Otherwise the actor can reach several waypoints in one tick
   while it keeps moving. Vehicle and flight steering save the previous tick's values on pass 0. */
void __fastcall actor_update_movement(long actor_index);

#endif
