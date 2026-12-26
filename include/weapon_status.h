/* The HUD reads a snapshot of heat, battery use, ammunition, barrel motion and target lock from weapon_get_status. */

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
	short reserve_capacity;
};
CHECK_SIZE(s_weapon_status_magazine, 0xa);

/* The HUD gets lock information only for a lock-on trigger with ammunition in the first magazine. */
struct s_weapon_status
{
	real heat;
	real battery_used_fraction;  /* zero when full, one when depleted */
	bool is_overheated;
	bool is_trigger_pressed;  /* primary input */
	byte unknown0a[2];
	real barrel_cycle_fraction;  /* wrapping barrel accumulator scaled to 0 through 1 */
	bool is_charged;  /* first press-and-hold trigger has reached full charge */
	bool target_available;  /* recent target while the trigger is idle */
	bool target_charging;
	bool target_ready;  /* lock complete */
	real target_fraction;  /* progress during target_charging, zero once locked */
	point3f target_position;  /* world position of the marker, zero if unavailable */
	short magazine_count;
	s_weapon_status_magazine magazines[k_weapon_magazine_slots];
};
CHECK_SIZE(s_weapon_status, 0x3c);
CHECK_OFFSET(s_weapon_status, magazine_count, 0x24);
CHECK_OFFSET(s_weapon_status, magazines, 0x26);

#endif
