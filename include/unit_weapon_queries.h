/* Two questions about a unit's weapons: which weapon is in a slot, and whether the one in a hand has
   overheated and still has to recover. */

#ifndef UNIT_WEAPON_QUERIES_H
#define UNIT_WEAPON_QUERIES_H

/* Returns the weapon in one of the unit's four slots, or NONE. The slot may be NONE, as it is for an empty
   hand. */
long __fastcall unit_inventory_weapon_index(long unit_index, short weapon_index);

/* Checks whether the weapon in the given hand is overheated and has yet to start its recovery animation. */
bool __fastcall unit_weapon_is_awaiting_recovery(long unit_index, long equipped_slot_index);

#endif
