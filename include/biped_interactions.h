/* Seat impulses and the reach and aim tests for trading weapons with an AI unit. */

#ifndef BIPED_INTERACTIONS_H
#define BIPED_INTERACTIONS_H

enum
{
	_seat_impulse_exit = 0,
	_seat_impulse_enter = 1
};

/* Applies one tick of the rider's weight at its position, scaled for entry or exit. Requires a vehicle
   with a parent, a positive impulse scale and a body mapped to the seat node. */
void __fastcall biped_apply_vehicle_seat_impulse(long biped_index, long impulse_type);

/* The player must aim at an actor facing them, with heads less than one unit apart and not coincident.
   Both must be able to replace their primary weapon with the other's. */
bool __stdcall player_can_trade_weapons(long player_index, long unit_index);

#endif
