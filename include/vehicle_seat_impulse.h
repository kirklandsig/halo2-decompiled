/* The push that a vehicle gets from the weight of somebody who gets in or out. */

#ifndef VEHICLE_SEAT_IMPULSE_H
#define VEHICLE_SEAT_IMPULSE_H

enum
{
	_seat_impulse_exit = 0,
	_seat_impulse_enter = 1
};

/* Applies one tick of the rider's weight at its position, scaled for entry or exit. Requires a vehicle
   with a parent, a positive impulse scale and a body mapped to the seat node. */
void __fastcall biped_apply_vehicle_seat_impulse(long biped_index, long impulse_type);

#endif
