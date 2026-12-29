/* Defines how the game reads a local player's controls and remembers them between frames.
   Start at player_control_read_gamepad. It fills s_player_input_sample with one frame of
   movement, view changes and action requests. s_player_control_action_state keeps each
   user's choices, targets and button history from frame to frame. s_player_look_settings
   holds the game's rules for turning, aim assist, sprinting and using objects. */

#ifndef PLAYER_CONTROL_GAMEPAD_INPUT_H
#define PLAYER_CONTROL_GAMEPAD_INPUT_H

#include "base_definitions.h"
#include "globals.h"
#include "input_gamepads.h"
#include "vector_magnitudes.h"
#include "player_action.h"
#include "unit_control_input.h"

/* Bits of s_player_input_sample::request_flags. The gamepad sets them before script restrictions and
   the camera filter them. */
enum
{
	_input_switch_weapon_bit = 0,
	_input_switch_grenade_bit = 1,
	_input_zoom_press_bit = 2,
	_input_zoom_hold_bit = 3,
	_input_confirm_bit = 4,
	_input_cancel_bit = 5,
	_input_lower_weapon_bit = 6,
	k_input_switch_weapon = 1 << _input_switch_weapon_bit,
	k_input_switch_grenade = 1 << _input_switch_grenade_bit,
	k_input_zoom_press = 1 << _input_zoom_press_bit,
	k_input_zoom_hold = 1 << _input_zoom_hold_bit,
	k_input_lower_weapon = 1 << _input_lower_weapon_bit
};

/* Set in the look_restrictions of g_player_control_globals while a script keeps players from looking around. */
enum { k_restrict_look = 1 };

/* The gamepad reports down and held for use and weapon switching, plus the first frame of confirm.
   On each simulation tick player_action_update_latches derives presses and releases in s_player_action::flags. */
enum
{
	_interaction_use_down_bit = 0,
	_interaction_use_held_bit = 1,
	_interaction_use_pressed_bit = 2,
	_interaction_use_released_bit = 3,
	_interaction_switch_down_bit = 4,
	_interaction_switch_held_bit = 5,
	_interaction_confirm_bit = 8,
	k_interaction_confirm = 1 << _interaction_confirm_bit
};

/* Bits of action_buttons, which the unit receives. One gamepad button can set several of them.
   Bit 14 is _input_offhand_trigger_14_bit in unit_control_input.h. */
enum
{
	_input_crouch_bit = 0,
	_input_jump_bit = 1,
	_input_light_bit = 2,
	_input_equipment_bit = 4, /* uses the carried power-up, from the melee button */
	_input_melee_bit = 5,
	_input_fire_bit = 6, /* fire as one press, for melee attacks. player_action_update_latches keeps only its first tick */
	_input_lean_left_bit = 7,
	_input_lean_right_bit = 8,
	_input_boost_bit = 11, /* k_unit_boost_button */
	_input_primary_fire_held_bit = 16, /* the main weapon's primary input while fire is held */
	_input_secondary_fire_held_bit = 17, /* the main weapon's secondary input, from the offhand trigger */
	_input_main_switch_bit = 20, /* turns the main weapon's switch on or off, from the flashlight button */
	_input_offhand_primary_fire_bit = 21,
	_input_offhand_switch_bit = 25, /* the same for the offhand weapon */
	_input_throw_grenade_bit = 26,
	_input_non_multiplayer_b_button_bit = 29 /* supplies the third input to both weapons, set only outside multiplayer */
};

/* Turning speeds up while a stick axis stays at or beyond ramp_threshold.
   Each axis has its own ramp. */
struct s_player_turn_ramp
{
	real seconds; /* until the full multiplier applies */
	real multiplier; /* of the turn speed at the end of the ramp */
};

/* The globals tag sets how players turn, aim, sprint and interact with objects. */
struct s_player_look_settings
{
	real aim_slowdown; /* share of the player's own turn that full aim assist takes away, clamped between 0 and 1 */
	real aim_tracking; /* share of the target's motion that full aim assist adds, clamped between 0 and 1 */
	byte unknown08[0x18 - 8];
	point2f screen_shift; /* Both camera offsets are fractions of half the view height. */
	real sprint_delay; /* seconds of forward movement before speed starts to rise */
	real sprint_duration; /* seconds to reach full sprint speed */
	real sprint_rest_scale; /* sprint ticks lost per tick of rest */
	real sprint_speed; /* at full sprint, adds this value minus one to the player's speed scale */
	real minimum_throttle; /* sprint requires a larger deflection */
	real maximum_throttle_angle; /* degrees either side of forward */
	byte unknown38[0x48 - 0x38];
	real ramp_threshold; /* absolute stick deflection needed to build up turn speed */
	s_player_turn_ramp yaw_ramp;
	s_player_turn_ramp pitch_ramp;
	real pitch_recenter_rate; /* radians toward level per unit of travel at 90 degrees of pitch error */
	byte unknown60[0x6e - 0x60];
	short recenter_delay_frames; /* pitch can recenter once recenter_frame_count exceeds this */
	real minimum_up_angle; /* vehicle up angle above horizontal in radians, below which players can flip it */
	short response_curve_count;
	byte unknown76[2];
	real *response_curve; /* evenly spaced samples from center to full deflection */
	real interaction_hold_seconds;
};
CHECK_OFFSET(s_player_look_settings, screen_shift, 0x18);
CHECK_OFFSET(s_player_look_settings, sprint_delay, 0x20);
CHECK_OFFSET(s_player_look_settings, sprint_speed, 0x2c);
CHECK_OFFSET(s_player_look_settings, maximum_throttle_angle, 0x34);
CHECK_OFFSET(s_player_look_settings, ramp_threshold, 0x48);
CHECK_OFFSET(s_player_look_settings, yaw_ramp, 0x4c);
CHECK_OFFSET(s_player_look_settings, pitch_ramp, 0x54);
CHECK_OFFSET(s_player_look_settings, pitch_recenter_rate, 0x5c);
CHECK_OFFSET(s_player_look_settings, recenter_delay_frames, 0x6e);
CHECK_OFFSET(s_player_look_settings, minimum_up_angle, 0x70);
CHECK_OFFSET(s_player_look_settings, response_curve_count, 0x74);
CHECK_OFFSET(s_player_look_settings, response_curve, 0x78);
CHECK_OFFSET(s_player_look_settings, interaction_hold_seconds, 0x7c);

/* What player_control_build_action shares with player_control_read_gamepad. The builder supplies the
   settings and a NULL gamepad. The reader fills in the gamepad if one is connected. */
struct s_player_control_input_context
{
	s_input_controller_sample *gamepad;
	s_player_look_settings *control_settings;
};

/* The target that aim assist has chosen for a local player. player_find_aim_target fills it, and the
   action builder copies it into the action at target_object_index.
   Missing indices are NONE. See s_player_targeting_weights for flags and scores. */
struct s_aim_target
{
	long object_index;
	long marker_index;
	long player_index;
	point3f point;
	short flags;
	byte unknown1a[2];
	real primary_score;
	real secondary_score;
};
CHECK_SIZE(s_aim_target, 0x24);
CHECK_OFFSET(s_aim_target, point, 0xc);
CHECK_OFFSET(s_aim_target, flags,
	offsetof(s_player_action, targeting_weights) - offsetof(s_player_action, target_object_index));

/* One frame of input for the action builder. The gamepad writes all four bytes of request_flags.
   The builder reads just the low byte. Look deltas are in radians. */
struct s_player_input_sample
{
	vector2f movement;
	real main_fire_pressure;
	real offhand_fire_pressure;
	real yaw_delta;
	real pitch_delta;
	dword action_buttons;
	union /* one field, read as two types to match the original's code */
	{
		dword request_flags;
		byte request_flags_low;
	};
	word interaction_flags;
	byte pad_22[2];
	real uninverted_pitch; /* stick input before the player preference reverses it */
	s_aim_target aim_target;
};
CHECK_SIZE(s_player_input_sample, 0x4c);
CHECK_OFFSET(s_player_input_sample, request_flags, 0x1c);
CHECK_OFFSET(s_player_input_sample, interaction_flags, 0x20);
CHECK_OFFSET(s_player_input_sample, aim_target, 0x28);

/* One local user's entry in g_player_control_globals. Facing and pitch limits are in radians.
   Movement and stick hold times persist across frames. */
struct s_player_control_action_state
{
	long unit_index; /* NONE when the user has no unit */
	dword action_buttons;
	short interaction_flags;
	byte unknown0a[2];
	union
	{
		word blocked_buttons; /* Both masks use one bit per e_gamepad_action. The game clears them and never sets a bit. */
		short signed_blocked_buttons;
	};
	union
	{
		word blocked_until_release;
		short signed_blocked_until_release;
	};
	union
	{
		struct
		{
			real facing_yaw;
			real facing_pitch;
		};
		s_view_angles facing;
	};
	vector2f movement;
	real main_fire_pressure;
	real offhand_fire_pressure;
	/* Weapon slots run from 0 to 3, the grenade type is 0 or 1 and the zoom level runs from 0 to 3.
	   Each can be NONE.
	   The first three fields have the layout of s_unit_weapon_set and are copied as one long. */
	short weapon_set_identifier; /* the unit's inventory version when the slots were chosen */
	char main_hand_slot;
	char offhand_slot;
	short next_grenade_index;
	short desired_zoom_level;
	union
	{
		bool can_recenter_pitch;
		byte can_recenter_pitch_byte;
	};
	char recenter_frame_count; /* frames of strong forward or backward input with pitch delta below 0.0001 radians,
		at most 127. player_control_build_action has the full conditions. */
	byte unknown32[2];
	/* A biped turns with its carrier, the object it stands on, from the second frame aboard. */
	vector3f carrier_forward;
	long carrier_object_index; /* NONE without a carrier */
	s_aim_target aim_target;
	bool has_aim_assist;
	byte unknown69[3];
	s_player_action_target interaction_targets;
	real yaw_hold_time; /* real seconds past the ramp threshold on each axis */
	real pitch_hold_time;
	real minimum_pitch;
	real maximum_pitch;
	byte is_crouch_held;
	union
	{
		bool is_zoom_held;
		byte zoom_held_byte;
	};
	short previous_zoom_level; /* restored on release if zoom_hold_frame_count exceeds 15 */
	short zoom_hold_frame_count;
	/* s_weapon_selection_view and s_player_view_entry read these two bytes as bools. */
	byte is_weapon_switch_held;
	byte is_switch_blocked;
	byte is_dual_fire_held;
	bool wants_weapon_lowered;
	bool is_lower_button_held;
	byte is_jump_blocked;
};
CHECK_SIZE(s_player_control_action_state, 0x94);
CHECK_OFFSET(s_player_control_action_state, blocked_buttons, 0xc);
CHECK_OFFSET(s_player_control_action_state, facing_yaw, 0x10);
CHECK_OFFSET(s_player_control_action_state, weapon_set_identifier, 0x28);
CHECK_OFFSET(s_player_control_action_state, desired_zoom_level, 0x2e);
CHECK_OFFSET(s_player_control_action_state, carrier_forward, 0x34);
CHECK_OFFSET(s_player_control_action_state, aim_target, 0x44);
CHECK_OFFSET(s_player_control_action_state, interaction_targets, 0x6c);
CHECK_OFFSET(s_player_control_action_state, yaw_hold_time, 0x78);
CHECK_OFFSET(s_player_control_action_state, is_zoom_held, 0x89);
CHECK_OFFSET(s_player_control_action_state, is_weapon_switch_held, 0x8e);
CHECK_OFFSET(s_player_control_action_state, is_jump_blocked, 0x93);

/* Samples the controller for a local user. Turns use real frame_seconds. The part of a turn that follows
   the aim assist target also uses elapsed_seconds of game time. A missing controller still sends a
   neutral sample through script filters. */
void __stdcall player_control_read_gamepad(
	long controller_index, long user_index, real frame_seconds, real elapsed_seconds,
	s_player_control_input_context *input_context, s_player_input_sample *input_sample);

#endif
