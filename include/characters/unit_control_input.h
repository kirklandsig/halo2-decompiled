/* Movement, weapon choices and aim for one tick, supplied by a player, an actor or a recording. */

#ifndef UNIT_CONTROL_INPUT_H
#define UNIT_CONTROL_INPUT_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "unit_weapon_set.h"
#include "unit_aim_target.h"
#include "layout_checks.h"

/* Bit 14 of s_unit_control_input::buttons. The offhand trigger sets it for vehicles. A biped also uses it to
   lower its weapon. */
enum
{
	_input_offhand_trigger_14_bit = 14,
	k_biped_lower_weapon = 1 << _input_offhand_trigger_14_bit
};

/* The controls of one unit for one tick. unit_control_state_set_defaults fills in neutral values and
   unit_apply_control_state applies the fields to the unit. A grenade index of NONE leaves the pending request
   unchanged.
   unit_apply_control_state accepts the hand slots only when the weapon set identifier matches
   the unit's current weapon selection version. NONE leaves a hand empty. */
struct s_unit_control_input
{
	long stance_name; /* stance used to choose the animation mode */
	short aiming_mode; /* _unit_aim_casual scales the unit's maximum aiming speed and acceleration */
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
	short grenade_index; /* grenade type 0 or 1, NONE keeps the current selection */
	short magnification_step; /* player zoom level 0 to 3, NONE for no zoom */
	byte unknown0e[2];
	/* Button bits follow s_player_action_buttons (player_action.h), _input_*_bit
	   (player_control_gamepad_input.h) and _unit_input_*_bit (unit_object_type.h). */
	dword buttons;
	union
	{
		/* i is forward, j is left and k is up. A player's i and j are relative to desired_heading, and k is zero.
		   Control packets (s_simulation_control_packet) copy i and j as longs. */
		vector3f throttle;
		struct
		{
			long throttle_i_bits;
			long throttle_j_bits;
			real vertical_throttle;
		};
	};
	/* Each trigger pull holds the bits of a real. */
	long main_fire_pull;
	long offhand_fire_pull;
	vector3f desired_heading; /* direction to face */
	vector3f target_direction; /* direction to aim */
	vector3f head_direction; /* direction to look */
	vector3f eye_target_point; /* world position for the eyes when bit 15 of buttons (k_unit_eye_target in unit_animation_control.cpp) is set */
	s_unit_aim_target aim_target; /* the target and its aim assist scores, copied into the unit's aim_target */
};

CHECK_SIZE(s_unit_control_input, 0x7c);
CHECK_OFFSET(s_unit_control_input, stance_name, 0x0);
CHECK_OFFSET(s_unit_control_input, aiming_mode, 0x4);
CHECK_OFFSET(s_unit_control_input, weapons, 0x6);
CHECK_OFFSET(s_unit_control_input, weapon_set_identifier, 0x6);
CHECK_OFFSET(s_unit_control_input, main_hand_slot, 0x8);
CHECK_OFFSET(s_unit_control_input, offhand_slot, 0x9);
CHECK_OFFSET(s_unit_control_input, grenade_index, 0xa);
CHECK_OFFSET(s_unit_control_input, magnification_step, 0xc);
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
CHECK_OFFSET(s_unit_control_input, aim_target, 0x58);

#endif
