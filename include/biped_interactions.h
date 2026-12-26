// Seat impulses and the reach and aim tests for trading weapons with an AI unit.

#ifndef BIPED_INTERACTIONS_H
#define BIPED_INTERACTIONS_H

enum
{
	_seat_impulse_exit = 0,
	_seat_impulse_enter = 1
};

/* The biped at biped_index pushes down at its position for one tick only if the vehicle itself has a
   parent. */
void __fastcall biped_apply_vehicle_seat_impulse(long biped_index, long impulse_type);

// Both units must be able to replace the weapon in their primary hand.
bool __stdcall player_can_trade_weapons(long player_index, long unit_index);

#endif
