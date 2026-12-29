/* What the HUD shows of one weapon: heat, battery use, ammunition, barrel motion and target lock.
   weapon_get_status fills an s_weapon_status with it. */

#ifndef WEAPON_STATUS_H
#define WEAPON_STATUS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"
#include "weapons.h"

/* One magazine in the HUD snapshot. Reserve rounds include matching weapons held by the same unit. */
struct s_weapon_status_magazine
{
	bool active;  /* reloading or chambering, including waits between stages */
	bool idle;
	short loaded_round_count;
	short magazine_capacity;
	short reserve_round_count;
	short reserve_capacity;  /* this weapon's limit alone, even when reserve_round_count includes other weapons */
};
CHECK_SIZE(s_weapon_status_magazine, 0xa);

/* The snapshot of one weapon. The lock fields stay zero unless the first trigger supports lock-on and the
   first magazine has at least one round loaded. */
struct s_weapon_status
{
	real heat;
	real battery_used_fraction;  /* zero when full, one when depleted */
	bool is_overheated;
	bool is_trigger_pressed;  /* primary input */
	byte unknown0a[2];
	real barrel_cycle_fraction;  /* position in a repeating cycle from 0 to 1 that both barrels advance as they fire and wind down */
	bool is_charged;  /* the first trigger uses press-and-hold, charges on hold and is fully charged */
	bool can_lock_on;  /* recent target while the trigger is idle */
	bool is_locking_on;
	bool has_target_lock;  /* lock complete */
	real target_fraction;  /* progress while is_locking_on is set, zero once locked */
	point3f target_position;  /* marker's world position while locking on or locked, zero if missing or idle */
	short magazine_count;
	s_weapon_status_magazine magazines[k_weapon_magazine_slots];
};
CHECK_SIZE(s_weapon_status, 0x3c);
CHECK_OFFSET(s_weapon_status, barrel_cycle_fraction, 0xc);
CHECK_OFFSET(s_weapon_status, magazine_count, 0x24);
CHECK_OFFSET(s_weapon_status, magazines, 0x26);

#endif
