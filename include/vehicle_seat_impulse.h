/* The push that a vehicle gets from the weight of somebody who gets in or out. */

#ifndef VEHICLE_SEAT_IMPULSE_H
#define VEHICLE_SEAT_IMPULSE_H

enum
{
	_seat_impulse_exit = 0,
	_seat_impulse_enter = 1
};

/* Applies one tick of the rider's weight at the rider's position, scaled for entry or exit.
   Requires a vehicle with a parent and a positive impulse scale. The push goes to the last rigid
   body with model bodies (bodies of the physics model), if any. havok_component_last_mapped_body
   finds that rigid body. On the console its preliminary search can hang if the seat node has a parent
   and neither node has a body. */
void __fastcall biped_apply_vehicle_seat_impulse(long biped_index, long impulse_type);

#endif
