/* Finds a weapon by inventory slot and checks whether a hand's overheated weapon still awaits recovery.
   Each hand selects a slot. Each slot holds a weapon object index or NONE. */

#ifndef UNIT_WEAPON_QUERIES_H
#define UNIT_WEAPON_QUERIES_H

/* Returns the weapon object index in the slot, or NONE. Pass a slot from 0 to 3 or NONE for an empty hand. */
long __fastcall unit_inventory_weapon_index(long unit_index, short slot_index);

/* True while the primary (0) or offhand (1) weapon is overheated and has yet to start recovery. */
bool __fastcall unit_weapon_is_awaiting_recovery(long unit_index, long hand);

#endif
