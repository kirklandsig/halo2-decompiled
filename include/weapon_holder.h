/* The weapon's holder can differ from the unit that controls it. These queries identify both units
   and check trigger charge, idle state and when the next shot is due. */

#ifndef WEAPON_HOLDER_H
#define WEAPON_HOLDER_H

#include "base_definitions.h"

/* Tells whether the weapon is in the idle state with both triggers idle. */
long __fastcall weapon_is_idle(long object_index);

/* Return the parent if one exists and the weapon is hidden, pending deletion or has no model.
   Otherwise return the weapon itself. */
long __fastcall weapon_get_visible_object(long object_index);

/* Gets the unit that has the weapon in its inventory, or NONE. */
long __fastcall weapon_get_inventory_owner(long object_index);

/* Gets the slot of the weapon in the inventory of its holder, or NONE. */
long __fastcall weapon_get_inventory_slot(long object_index);

/* Return the carrier's gunner or the carrier itself, or NONE without a carrying unit. If the carrier
   inherits weapon control, use its parent unit and gunner instead. */
long __fastcall weapon_find_operating_unit(long object_index);

/* Return whether another shot is due and accumulate shots owed above one per tick. Identical weapons
   in both hands wait for each other's matching barrel to advance past tick zero. can_end_burst
   permits stopping on release. must_end_burst forces a stop even while held, including on dry fire. */
bool __fastcall weapon_barrel_shot_is_due(short barrel_index, long object_index, bool *can_end_burst,
	bool *must_end_burst);

/* Return the fraction built while charging, one at full charge and zero in other states or past the
   last trigger. trigger_index must be nonnegative. */
real __fastcall weapon_trigger_get_charge_fraction(long object_index, short trigger_index);

#endif
