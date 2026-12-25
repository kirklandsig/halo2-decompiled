/* Two effects of a biped on what is near it: the push that it gives a vehicle when it gets in, gets out or
   boards, and the test whether a player can trade weapons with an allied AI unit. */

#ifndef BIPED_INTERACTIONS_H
#define BIPED_INTERACTIONS_H

/* The biped at biped_index pushes down at its position for one tick only if the vehicle itself has a
   parent. */
void __fastcall biped_apply_vehicle_seat_impulse(long biped_index, long entering);

/* Both the player and the AI unit must be able to trade the weapon in hand 0 (modes[2]). */
bool __stdcall player_can_trade_weapons(long player_index, long unit_index);

#endif
