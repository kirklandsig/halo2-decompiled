/* Questions about a weapon: who holds it, which unit controls it, how far a trigger is charged, whether it is
   idle and when its next shot is due. The holder and the controlling unit can differ, as on a vehicle
   with a gunner. */

#ifndef WEAPON_HOLDER_H
#define WEAPON_HOLDER_H

#include "base_definitions.h"

/* Tells whether the weapon is in the idle state with both triggers idle. */
long __fastcall weapon_is_idle(long object_index);

/* Returns the object that shows the weapon. That is its parent, if it has one, while the weapon is hidden,
   pending deletion or without a model. Otherwise it is the weapon itself. */
long __fastcall weapon_get_visible_object(long object_index);

/* Gets the unit that has the weapon in its inventory, or NONE. */
long __fastcall weapon_get_inventory_owner(long object_index);

/* Gets the slot of the weapon in the inventory of its holder, or NONE. */
long __fastcall weapon_get_inventory_slot(long object_index);

/* Returns the unit that controls the weapon: the carrier's gunner or else the carrier, or NONE without a
   carrying unit. If the carrier passes weapon control on, its parent unit and that unit's gunner count instead. */
long __fastcall weapon_find_operating_unit(long object_index);

/* Tells whether the barrel's next shot is due. At more than one shot per tick, a due shot also adds the full
   rate in shots per tick to shots_due, which pays for the barrel's extra shots.
   If the other hand holds an identical weapon, the shot waits while the matching barrel there
   is firing with its timer at zero. can_end_burst permits stopping on release.
   must_end_burst forces a stop even while the trigger is held, as after a dry fire.
   A barrel can record a dry fire when it lacks rounds or charge, when boosting blocks the shot
   or when the barrel is disabled. */
bool __fastcall weapon_barrel_shot_is_due(short barrel_index, long object_index, bool *can_end_burst,
	bool *must_end_burst);

/* Returns how far the trigger is charged: a fraction while charging, one at full charge and zero in other
   states or past the last trigger. trigger_index must be nonnegative. */
real __fastcall weapon_trigger_get_charge_fraction(long object_index, short trigger_index);

#endif
