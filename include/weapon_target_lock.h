/* The targets of weapons: what a unit may lock on to, the target a weapon was given, and whether a charged
   shot may home on a target. */

#ifndef WEAPON_TARGET_LOCK_H
#define WEAPON_TARGET_LOCK_H

#include "base_definitions.h"

struct s_weapon_target_reference;

/* Gets the object and target marker the unit aims at, if that marker allows a lock on. */
bool __fastcall unit_get_lock_on_target(long object_index, long *out_index, byte *out_entry);

/* Gets the target the weapon was given within the last second, if it still exists. */
bool __fastcall weapon_get_recent_target(long object_index, long *out_index, byte *out_entry);

/* Tells whether a charged shot may home on the target, from the flags of the target and of its marker. */
bool __fastcall weapon_charged_shot_can_track(s_weapon_target_reference *target);

/* Tells whether the first trigger charges when it is held and is charged now. With flag set it need not be
   charged now. */
bool __fastcall weapon_has_charged_shot(long object_index, bool flag);

/* Creates the pool of the device groups, which has room for 1024. */
void __fastcall device_groups_initialize();

void __fastcall device_groups_dispose();

#endif
