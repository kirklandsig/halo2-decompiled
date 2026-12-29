/* One player's movement, weapon choices, interactions and aim for one simulation tick.
   s_player_action combines the button states with separate targets for use, melee and aim assist. */

#ifndef PLAYER_ACTION_H
#define PLAYER_ACTION_H

#include "unit_weapon_set.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

/* The low half of type holds e_interaction_kind (0 for none). The upper half holds the seat index
   or the pickup and swap flags for each hand (e_interaction_weapon_flags). See player_interaction.h. */
struct s_player_action_target_reference
{
	union
	{
		long type;
		struct
		{
			short kind;
			union
			{
				short vehicle_seat_index;
				byte weapon_flags;
				byte interaction_low_byte; /* Hints copy the low byte of the seat index or the weapon flags. */
			};
		};
	};
	long index; /* object index, required for every kind except none */
};
CHECK_SIZE(s_player_action_target_reference, 0x8);
CHECK_OFFSET(s_player_action_target_reference, type, 0x0);
CHECK_OFFSET(s_player_action_target_reference, kind, 0x0);
CHECK_OFFSET(s_player_action_target_reference, vehicle_seat_index, 0x2);
CHECK_OFFSET(s_player_action_target_reference, weapon_flags, 0x2);
CHECK_OFFSET(s_player_action_target_reference, index, 0x4);

/* The action keeps separate objects for use and melee. Either index can be NONE. */
struct s_player_action_target
{
	s_player_action_target_reference reference;
	long melee_target_index;
};
CHECK_SIZE(s_player_action_target, 0xc);
CHECK_OFFSET(s_player_action_target, reference, 0x0);
CHECK_OFFSET(s_player_action_target, melee_target_index, 0x8);

/* Bits of s_player_targeting_weights::flags. */
enum { k_aim_requires_target = 1 };
#define k_aim_target_has_point_flag 2

/* How far aim assist bends each weapon's shots toward the aim target. Each score runs from 0 to 1. primary_score
   is for the weapon in the main hand, secondary_score for the offhand weapon. Either nonzero score or flag
   bit 0 (k_aim_requires_target) requires a target object. Bit 1 (k_aim_target_has_point_flag) marks a
   valid target point. */
struct s_player_targeting_weights
{
	union
	{
		word flags;
		short signed_flags;
	};
	byte unknown02[2];
	real primary_score;
	real secondary_score;
};
CHECK_SIZE(s_player_targeting_weights, 0xc);
CHECK_OFFSET(s_player_targeting_weights, flags, 0x0);
CHECK_OFFSET(s_player_targeting_weights, signed_flags, 0x0);
CHECK_OFFSET(s_player_targeting_weights, primary_score, 0x4);
CHECK_OFFSET(s_player_targeting_weights, secondary_score, 0x8);

/* Unit commands in the action's button word. The gamepad sets several bits together for the
   flashlight and offhand trigger. The ..._replicated_... bits are the state of each hand's triggers in a control
   packet, from which the simulation rebuilds a remote player's action (simulation_control_to_action.cpp).
   Each switch bit flips a weapon's own switch (switch_target in weapons.h). It does not change weapons.
   The bits have more names: _input_..._bit in player_control_gamepad_input.h follows the control that sets
   a bit, _unit_input_..._bit in unit_object_type.h and .cpp the command that the unit gives its weapon. */
struct s_player_action_buttons
{
	dword crouch_requested : 1;
	dword jump_requested : 1;
	dword light_requested : 1;
	dword : 1;
	dword equipment_requested : 1;
	dword melee_requested : 1;
	dword fire_requested : 1;
	dword lean_left : 1;
	dword lean_right : 1;
	dword : 2;
	dword boost : 1;
	dword : 2;
	dword offhand_trigger_or_lower_weapon : 1;
	dword : 1;
	dword primary_fire_held : 1;
	dword secondary_fire_held : 1;
	dword main_replicated_primary : 1;
	dword main_replicated_secondary : 1;
	dword main_switch_requested : 1;
	dword offhand_primary_fire_held : 1;
	dword offhand_secondary_fire_held : 1;
	dword offhand_replicated_primary : 1;
	dword offhand_replicated_secondary : 1;
	dword offhand_switch_requested : 1;
	dword grenade_requested : 1;
	dword unit_weapon_lowered : 1;
	dword reload_requested : 1;
	dword non_multiplayer_b_button : 1;
	dword main_dry_fire : 1;
	dword offhand_dry_fire : 1;
};
CHECK_SIZE(s_player_action_buttons, 0x4);

/* The simulation takes one action per player per tick. In flags, bits 0 to 3 mean down, held long
   enough, pressed and released for use. Bits 4 to 7 do the same for switching weapons. Bit 8 marks
   the first frame of confirm. The bits are named _interaction_..._bit in player_control_gamepad_input.h,
   bits 6 and 7 in player_lifecycle.cpp. */
struct s_player_action
{
	union
	{
		dword buttons;
		byte low_buttons; /* the first eight buttons */
		s_player_action_buttons button_bits;
	};
	/* Facing is in radians. The throttle is the movement stick, i forward and j left, each from -1 to 1.
	   The ..._bits members read the same reals as longs, to copy them unchanged. */
	union
	{
		real facing_yaw;
		long facing_yaw_bits;
	};
	union
	{
		real facing_pitch;
		long facing_pitch_bits;
	};
	union
	{
		real throttle_i;
		long throttle_i_bits;
	};
	union
	{
		real throttle_j;
		long throttle_j_bits;
	};
	/* Both pressures must be finite. Only the main hand is checked against the range 0 to 1. */
	real main_weapon_pressure;
	real offhand_weapon_pressure;
	union
	{
		dword interaction_bits; /* flags in the low half, weapon_set_identifier in the high half */
		struct
		{
			union
			{
				struct
				{
					byte low_flags;
					byte confirm_flags;
				};
				word flags;
			};
			union
			{
				struct
				{
					short weapon_set_identifier; /* The unit accepts both slots only for its current inventory version. */
					union /* one field, read as two types to match the original's code */
					{
						char weapon_index;
						byte weapon_index_byte;
					};
					char secondary_weapon_index;
				};
				s_unit_weapon_set desired_weapons; /* distinct slots 0 to 3, or NONE for either hand */
			};
			short next_grenade_index; /* grenade type 0 or 1, or NONE to keep the unit's selection */
		};
	};
	short desired_zoom_level; /* 0 to 3, or NONE for no zoom */
	byte unknown26[2];
	s_player_action_target target;
	/* Aim assist is independent of use and melee. Each missing index is NONE. */
	long target_object_index;
	long target_marker_index;
	long aimed_player_index;
	point3f target_point;
	s_player_targeting_weights targeting_weights;
	byte shows_on_motion_sensor; /* From a control packet: the player's unit moves fast enough to show on the motion sensor. */
	byte unknown59[3];
};
CHECK_SIZE(s_player_action, 0x5c);
CHECK_OFFSET(s_player_action, buttons, 0x0);
CHECK_OFFSET(s_player_action, button_bits, 0x0);
CHECK_OFFSET(s_player_action, low_buttons, 0x0);
CHECK_OFFSET(s_player_action, facing_yaw, 0x4);
CHECK_OFFSET(s_player_action, facing_yaw_bits, 0x4);
CHECK_OFFSET(s_player_action, facing_pitch, 0x8);
CHECK_OFFSET(s_player_action, facing_pitch_bits, 0x8);
CHECK_OFFSET(s_player_action, throttle_i, 0xc);
CHECK_OFFSET(s_player_action, throttle_i_bits, 0xc);
CHECK_OFFSET(s_player_action, throttle_j, 0x10);
CHECK_OFFSET(s_player_action, throttle_j_bits, 0x10);
CHECK_OFFSET(s_player_action, main_weapon_pressure, 0x14);
CHECK_OFFSET(s_player_action, offhand_weapon_pressure, 0x18);
CHECK_OFFSET(s_player_action, low_flags, 0x1c);
CHECK_OFFSET(s_player_action, flags, 0x1c);
CHECK_OFFSET(s_player_action, interaction_bits, 0x1c);
CHECK_OFFSET(s_player_action, confirm_flags, 0x1d);
CHECK_OFFSET(s_player_action, weapon_set_identifier, 0x1e);
CHECK_OFFSET(s_player_action, desired_weapons, 0x1e);
CHECK_OFFSET(s_player_action, weapon_index, 0x20);
CHECK_OFFSET(s_player_action, weapon_index_byte, 0x20);
CHECK_OFFSET(s_player_action, secondary_weapon_index, 0x21);
CHECK_OFFSET(s_player_action, next_grenade_index, 0x22);
CHECK_OFFSET(s_player_action, desired_zoom_level, 0x24);
CHECK_OFFSET(s_player_action, target, 0x28);
CHECK_OFFSET(s_player_action, target_object_index, 0x34);
CHECK_OFFSET(s_player_action, target_marker_index, 0x38);
CHECK_OFFSET(s_player_action, aimed_player_index, 0x3c);
CHECK_OFFSET(s_player_action, target_point, 0x40);
CHECK_OFFSET(s_player_action, targeting_weights, 0x4c);
CHECK_OFFSET(s_player_action, shows_on_motion_sensor, 0x58);

#endif
