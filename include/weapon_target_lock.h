/* Tells which target a unit can lock on to, which one a weapon was given last, and whether a charged shot can
   home on a target. A marker here is an entry in the target array of the object's model. */

#ifndef WEAPON_TARGET_LOCK_H
#define WEAPON_TARGET_LOCK_H

#include "base_definitions.h"
#include "layout_checks.h"

/* A target object and the marker aimed at, the first two fields of the aiming unit's target. A projectile takes
   only the low short of the marker index (s_projectile_target). A union here would change the original's code. */
struct s_weapon_target_reference
{
	long target_object_index;  /* NONE without a target */
	long target_marker_index;  /* index in the model's target array or NONE */
};
CHECK_SIZE(s_weapon_target_reference, 8);

/* Gets the object and marker the unit aims at and returns true if the unit can lock on.
   A lock needs a marker that allows it and an aim assist score of at least 1 for the weapon in the
   unit's primary hand. On failure the function
   returns false and writes NONE for the object and 0xff for the marker. */
bool __fastcall unit_get_lock_on_target(long unit_index, long *out_object_index, byte *out_marker_index);

/* Gets the object and marker that the weapon was given as its target and returns true if that was less than one
   second ago and the object still exists. Failure leaves both outputs unchanged. */
bool __fastcall weapon_get_recent_target(long weapon_index, long *out_object_index, byte *out_marker_index);

/* Returns true if a charged shot can home on this target. Any object's model marker can allow
   homing. A biped can also allow it without a marker. Either can require shields to remain. */
bool __fastcall weapon_charged_shot_can_track(s_weapon_target_reference *target);

/* Returns true if the weapon's first trigger tells a press from a hold, charges on a hold and is fully charged
   now. With ignore_charge_state set it need not be charged. A trigger with _trigger_behavior_charge also charges
   while held, but gives false. */
bool __fastcall weapon_charges_on_hold(long weapon_index, bool ignore_charge_state);

#endif
