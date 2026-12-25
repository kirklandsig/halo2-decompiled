#ifndef PLAYER_ACTION_H
#define PLAYER_ACTION_H

#include "unit_weapon_set.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

/* What a player's input aims at (8 bytes). Type 0 is no target; the valid types are 0 to 8. */
struct s_player_action_target_reference
{
	union
	{
		long type;
		struct
		{
			short kind;
			union { short slot; byte value; };
		};
	};
	long index;
};
CHECK_SIZE(s_player_action_target_reference, 0x8);
CHECK_OFFSET(s_player_action_target_reference, type, 0x0);
CHECK_OFFSET(s_player_action_target_reference, kind, 0x0);
CHECK_OFFSET(s_player_action_target_reference, slot, 0x2);
CHECK_OFFSET(s_player_action_target_reference, value, 0x2);
CHECK_OFFSET(s_player_action_target_reference, index, 0x4);

struct s_player_action_target
{
	s_player_action_target_reference reference;
	long melee_target_index;
};
CHECK_SIZE(s_player_action_target, 0xc);
CHECK_OFFSET(s_player_action_target, reference, 0x0);
CHECK_OFFSET(s_player_action_target, melee_target_index, 0x8);

/* The targeting weights of a player's input (0xc bytes at +0x4c). Both scores are from 0 to 1. */
struct s_player_targeting_weights
{
	union { word flags; short signed_flags; };
	byte unknown02[2];
	real primary_score;
	real secondary_score;
};
CHECK_SIZE(s_player_targeting_weights, 0xc);
CHECK_OFFSET(s_player_targeting_weights, flags, 0x0);
CHECK_OFFSET(s_player_targeting_weights, signed_flags, 0x0);
CHECK_OFFSET(s_player_targeting_weights, primary_score, 0x4);
CHECK_OFFSET(s_player_targeting_weights, secondary_score, 0x8);

/* The buttons of a player's input as bits. */
struct s_player_action_buttons
{
	dword crouch_requested : 1;
	dword unknown1 : 3;
	dword equipment_requested : 1;
	dword melee_requested : 1;
	dword unknown6 : 10;
	dword primary_fire_held : 1;
	dword secondary_fire_held : 1;
	dword unknown18 : 8;
	dword grenade_requested : 1;
	dword unknown27 : 1;
	dword reload_requested : 1;
	dword unknown29 : 3;
};
CHECK_SIZE(s_player_action_buttons, 0x4);

/* The input of a player for one tick (0x5c bytes). In flags, bits 0, 2 and 3 tell that the action input is
   down, pressed or released in this tick, and bit 1 asks to use the target. Bits 4, 6 and 7 are the same
   three for the second weapon. Bit 5 requests a weapon pickup and bit 8 is the confirm button. */
struct s_player_action
{
	union
	{
		dword buttons;
		byte low_buttons;
		s_player_action_buttons button_bits;
	};
	union { real facing_yaw; long facing_yaw_bits; };
	union { real facing_pitch; long facing_pitch_bits; };
	union { real throttle_i; long throttle_i_bits; };
	union { real throttle_j; long throttle_j_bits; };
	real main_weapon_pressure;
	real offhand_weapon_pressure;
	union
	{
		dword interaction_bits;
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
					short weapon_set_identifier;
					union { char weapon_index; byte main_hand_slot; signed char signed_weapon_index; };
					union { char secondary_weapon_index; signed char signed_offhand_index; };
				};
				s_unit_weapon_set desired_weapons;
			};
			short next_grenade_index;
		};
	};
	union { short desired_zoom_level; word zoom_bits; };
	byte unknown26[2];
	s_player_action_target target;
	long target_object_index;
	long target_marker_index;
	long aimed_player_index;
	byte unknown40[0x4c - 0x40];
	s_player_targeting_weights targeting_weights;
	byte motion_sensor_active;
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
CHECK_OFFSET(s_player_action, main_hand_slot, 0x20);
CHECK_OFFSET(s_player_action, signed_weapon_index, 0x20);
CHECK_OFFSET(s_player_action, secondary_weapon_index, 0x21);
CHECK_OFFSET(s_player_action, signed_offhand_index, 0x21);
CHECK_OFFSET(s_player_action, next_grenade_index, 0x22);
CHECK_OFFSET(s_player_action, desired_zoom_level, 0x24);
CHECK_OFFSET(s_player_action, zoom_bits, 0x24);
CHECK_OFFSET(s_player_action, target, 0x28);
CHECK_OFFSET(s_player_action, target_object_index, 0x34);
CHECK_OFFSET(s_player_action, target_marker_index, 0x38);
CHECK_OFFSET(s_player_action, aimed_player_index, 0x3c);
CHECK_OFFSET(s_player_action, targeting_weights, 0x4c);
CHECK_OFFSET(s_player_action, motion_sensor_active, 0x58);

#endif
