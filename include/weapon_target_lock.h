/* Weapon target locks and homing for charged shots. */

#ifndef WEAPON_TARGET_LOCK_H
#define WEAPON_TARGET_LOCK_H

#include "base_definitions.h"
#include "layout_checks.h"

/* The first two fields of the aiming unit's target. A projectile takes only the low short of the
   marker index (s_projectile_target). A union here would change the original's code. */
struct s_weapon_target_reference
{
	long target_object_index;  /* NONE without a target */
	long target_marker_index;  /* index in the model's target array or NONE */
};
CHECK_SIZE(s_weapon_target_reference, 8);

/* Gets the object and marker the unit aims at and returns true if the unit can lock on.
   A lock needs full primary aim strength and a marker that allows it. On failure the function
   returns false and writes NONE for the object and 0xff for the marker. */
bool __fastcall unit_get_lock_on_target(long object_index, long *out_object_index, byte *out_marker_index);

/* Return the stored object and marker if the object still exists and the target is less than one second
   old. Failure leaves both outputs unchanged. */
bool __fastcall weapon_get_recent_target(long object_index, long *out_object_index, byte *out_marker_index);

/* Returns true if a charged shot can home on this target. Any object's model marker can allow
   homing. A biped can also allow it without a marker. Either can require shields to remain. */
bool __fastcall weapon_charged_shot_can_track(s_weapon_target_reference *target);

/* Test the first trigger for charge on hold. Unless ignore_charge_state is set it must be fully charged. */
bool __fastcall weapon_charges_on_hold(long object_index, bool ignore_charge_state);

#endif
