/* The state of a weapon as weapon_get_status reports it to the HUD: its heat, its battery, the rounds in its
   magazines, its charge and the target it locks on to. */

#ifndef WEAPON_STATUS_H
#define WEAPON_STATUS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

struct s_weapon_status_magazine
{
	bool active;
	bool idle;
	short loaded_round_count;
	short magazine_capacity;
	short reserve_round_count;
	short reserve_capacity;
};
CHECK_SIZE(s_weapon_status_magazine, 0xa);

/* target_charging is set while the weapon locks on to its target and target_ready once it has. */
struct s_weapon_status
{
	real heat;
	real battery_used_fraction;
	bool is_overheated;
	bool is_trigger_pressed;
	byte unknown0a[2];
	real fraction;
	bool charging;
	bool target_available;
	bool target_charging;
	bool target_ready;
	real target_fraction;
	point3f target_position;
	short magazine_count;
	s_weapon_status_magazine magazines[2];
};
CHECK_SIZE(s_weapon_status, 0x3c);
CHECK_OFFSET(s_weapon_status, magazine_count, 0x24);
CHECK_OFFSET(s_weapon_status, magazines, 0x26);

#endif
