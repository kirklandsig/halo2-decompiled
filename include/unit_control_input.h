#ifndef UNIT_CONTROL_INPUT_H
#define UNIT_CONTROL_INPUT_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "unit_weapon_set.h"
#include "unit_aim_target.h"
#include "layout_checks.h"

/* What a unit is to do in one tick (unit_apply_control_state). name is the animation mode. The slots are the
   choice of weapons for the two hands, made for the weapon set weapon_set_identifier. */
struct s_unit_control_input
{
	long name;
	short aiming_mode;
	union
	{
		s_unit_weapon_set weapons;
		struct
		{
			short weapon_set_identifier;
			char main_hand_slot;
			char offhand_slot;
		};
	};
	short grenade_index;
	short magnification_step;
	byte unknown0e[2];
	union { long input_bits; dword buttons; };
	union
	{
		vector3f throttle;
		struct
		{
			long throttle_i_bits;
			long throttle_j_bits;
			real vertical_throttle;
		};
	};
	long main_fire_pull;
	long offhand_fire_pull;
	vector3f desired_heading;
	vector3f target_direction;
	vector3f head_direction;
	vector3f eye_target_point;
	s_unit_state_tail tail;
};

CHECK_SIZE(s_unit_control_input, 0x7c);
CHECK_OFFSET(s_unit_control_input, name, 0x0);
CHECK_OFFSET(s_unit_control_input, aiming_mode, 0x4);
CHECK_OFFSET(s_unit_control_input, weapons, 0x6);
CHECK_OFFSET(s_unit_control_input, weapon_set_identifier, 0x6);
CHECK_OFFSET(s_unit_control_input, main_hand_slot, 0x8);
CHECK_OFFSET(s_unit_control_input, offhand_slot, 0x9);
CHECK_OFFSET(s_unit_control_input, grenade_index, 0xa);
CHECK_OFFSET(s_unit_control_input, magnification_step, 0xc);
CHECK_OFFSET(s_unit_control_input, input_bits, 0x10);
CHECK_OFFSET(s_unit_control_input, buttons, 0x10);
CHECK_OFFSET(s_unit_control_input, throttle, 0x14);
CHECK_OFFSET(s_unit_control_input, throttle_i_bits, 0x14);
CHECK_OFFSET(s_unit_control_input, throttle_j_bits, 0x18);
CHECK_OFFSET(s_unit_control_input, vertical_throttle, 0x1c);
CHECK_OFFSET(s_unit_control_input, main_fire_pull, 0x20);
CHECK_OFFSET(s_unit_control_input, offhand_fire_pull, 0x24);
CHECK_OFFSET(s_unit_control_input, desired_heading, 0x28);
CHECK_OFFSET(s_unit_control_input, target_direction, 0x34);
CHECK_OFFSET(s_unit_control_input, head_direction, 0x40);
CHECK_OFFSET(s_unit_control_input, eye_target_point, 0x4c);
CHECK_OFFSET(s_unit_control_input, tail, 0x58);

#endif
