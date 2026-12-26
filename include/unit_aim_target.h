/* The object and model target under the unit's sights, used by weapon lock and the HUD. */

#ifndef UNIT_AIM_TARGET_H
#define UNIT_AIM_TARGET_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

/* Each tick the unit copies this part of s_unit_control_input into aim_target.
   The default controls set all three indices to NONE. The player's aim assist scores range
   from 0 to 1. Weapon lock requires full primary strength.
   s_object_relevance_source in simulation_aim_target.h reads aim_flags as an unsigned word. */
struct s_unit_state_tail
{
	long target_object_index;
	long target_marker_index; /* index in the model's array of s_model_target, or NONE for the object itself */
	long aimed_player_index;
	point3f target_point; /* Stored shot target in distributed play. World coordinates when aim_flags bit 1 is set. */
	union
	{
		short aim_flags; /* bit 0 blocks marker lookup, bit 1 marks a valid target point */
		byte aim_flags_low; /* Shot direction uses the low byte. */
	};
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
CHECK_OFFSET(s_unit_state_tail, target_point, 0xc);
CHECK_OFFSET(s_unit_state_tail, aim_flags, 0x18);

#endif
