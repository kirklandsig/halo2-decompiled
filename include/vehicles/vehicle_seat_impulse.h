/* The push that a vehicle gets from the weight of somebody who gets in or out. */

#ifndef VEHICLE_SEAT_IMPULSE_H
#define VEHICLE_SEAT_IMPULSE_H

enum
{
	_seat_impulse_exit = 0,
	_seat_impulse_enter = 1
};

/* Applies one tick of the rider's weight at the rider's position, scaled for entry or exit.
   Does nothing unless the vehicle itself has a parent and the impulse scale is positive.
   physlib_component_last_mapped_body selects the last rigid body with bodies of the physics model, if any.
   On the console its preliminary search can hang if the seat node has a parent and neither node
   has a body in the physics model. */
void __fastcall biped_apply_vehicle_seat_impulse(long biped_index, long impulse_type);

#endif
