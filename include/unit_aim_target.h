#ifndef UNIT_AIM_TARGET_H
#define UNIT_AIM_TARGET_H

#include "base_definitions.h"
#include "layout_checks.h"

/* what a unit's aim is locked on, and how strongly for each hand: the end of its control input
   (s_unit_control_input) */
struct s_unit_state_tail
{
	long target_object_index;
	long target_marker_index;
	long aimed_player_index;
	byte unknown0c[0x18 - 0xc];
	short aim_flags;
	byte unknown1a[2];
	real primary_aim_strength;
	real secondary_aim_strength;
};
CHECK_SIZE(s_unit_state_tail, 0x24);
CHECK_OFFSET(s_unit_state_tail, primary_aim_strength, 0x1c);
CHECK_OFFSET(s_unit_state_tail, secondary_aim_strength, 0x20);
CHECK_OFFSET(s_unit_state_tail, target_object_index, 0x0);
CHECK_OFFSET(s_unit_state_tail, target_marker_index, 0x4);
CHECK_OFFSET(s_unit_state_tail, aimed_player_index, 0x8);
CHECK_OFFSET(s_unit_state_tail, aim_flags, 0x18);

#endif
