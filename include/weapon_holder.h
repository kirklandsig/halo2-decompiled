/* Questions about a weapon: whether it is idle, who holds and controls it and where, how far its trigger
   is charged, and whether the next shot of a barrel is due. */

#ifndef WEAPON_HOLDER_H
#define WEAPON_HOLDER_H

#include "base_definitions.h"

/* Tells whether the weapon is in the idle state with both triggers idle. */
long __fastcall weapon_is_idle(long object_index);

/* Gets the object that shows the weapon: the weapon itself, or its parent when it is hidden or has no
   model. */
long __fastcall weapon_get_visible_object(long object_index);

/* Gets the unit that has the weapon in its inventory, or -1. */
long __fastcall weapon_get_inventory_owner(long object_index);

/* Gets the slot of the weapon in the inventory of its holder, or -1. */
long __fastcall weapon_get_inventory_slot(long object_index);

/* Gets the unit that controls the weapon, or -1: the gunner of the unit that carries it, or that unit
   itself. */
long __fastcall weapon_find_operating_unit(long object_index);

/* Tests whether the barrel can fire again. */
bool __fastcall weapon_barrel_shot_is_due(short barrel_index, long object_index, bool *can_end_burst, bool *must_end_burst);

/* Gets how far a trigger is charged, from 0 to 1. */
real __fastcall weapon_trigger_get_charge_fraction(long object_index, short trigger_index);

#endif
