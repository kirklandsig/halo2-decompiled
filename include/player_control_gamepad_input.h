/* Converts gamepad input into movement, view changes and action requests for one local player per frame. */

#ifndef PLAYER_CONTROL_GAMEPAD_INPUT_H
#define PLAYER_CONTROL_GAMEPAD_INPUT_H

#include "base_definitions.h"
#include "globals.h"
#include "input_gamepads.h"
#include "vector_magnitudes.h"
#include "player_action.h"

// The gamepad sets these requests before script restrictions and the camera filter them.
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
	k_input_lower_weapon = 1 << _input_lower_weapon_bit,
	_interaction_use_down_bit = 0,
	_interaction_use_held_bit = 1,
	_interaction_use_pressed_bit = 2,
	_interaction_use_released_bit = 3,
	_interaction_switch_down_bit = 4,
	_interaction_switch_held_bit = 5,
	_interaction_confirm_bit = 8,
	k_interaction_confirm = 1 << _interaction_confirm_bit,
	k_restrict_look = 1
};

// The same button can drive several actions. Retain the separate bits sent to the unit.
enum
{
	_input_crouch_bit = 0,
	_input_jump_bit = 1,
	_input_light_bit = 2,
	_input_equipment_bit = 4,
	_input_melee_bit = 5,
	_input_fire_bit = 6,
	_input_lean_left_bit = 7,
	_input_lean_right_bit = 8,
	_input_offhand_trigger_11_bit = 11,
	_input_weapon_lowered_bit = 14,
	_input_primary_fire_held_bit = 16,
	_input_secondary_fire_held_bit = 17,
	_input_light_20_bit = 20,
	_input_offhand_trigger_21_bit = 21,
	_input_light_25_bit = 25,
	_input_throw_grenade_bit = 26,
	_input_non_multiplayer_b_button_bit = 29,
	k_input_weapon_lowered = 1 << _input_weapon_lowered_bit
};

// The look settings of the globals tag. A turn ramp has a duration and a final speed multiplier.
struct s_player_turn_ramp
{
	real seconds;
	real multiplier;
};

struct s_player_look_settings
{
	real aim_slowdown;
	real aim_tracking;
	byte unknown08[0x18 - 8];
	point2f screen_shift;
	byte unknown20[0x48 - 0x20];
	real ramp_threshold;
	s_player_turn_ramp yaw_ramp;
	s_player_turn_ramp pitch_ramp;
	real pitch_recenter_rate;
	byte unknown60[0x6e - 0x60];
	short recenter_delay_frames;
	byte unknown70[4];
	short response_curve_count;
	byte unknown76[2];
	real *response_curve;
	real interaction_hold_seconds;
};
CHECK_OFFSET(s_player_look_settings, screen_shift, 0x18);
CHECK_OFFSET(s_player_look_settings, ramp_threshold, 0x48);
CHECK_OFFSET(s_player_look_settings, yaw_ramp, 0x4c);
CHECK_OFFSET(s_player_look_settings, pitch_ramp, 0x54);
CHECK_OFFSET(s_player_look_settings, pitch_recenter_rate, 0x5c);
CHECK_OFFSET(s_player_look_settings, recenter_delay_frames, 0x6e);
CHECK_OFFSET(s_player_look_settings, response_curve_count, 0x74);
CHECK_OFFSET(s_player_look_settings, response_curve, 0x78);
CHECK_OFFSET(s_player_look_settings, interaction_hold_seconds, 0x7c);

struct s_player_control_input_context
{
	s_input_state *gamepad;
	s_player_look_settings *control_settings;
};

// player_find_aim_target supplies the target copied into the action at target_object_index.
struct s_aim_target
{
	long object_index;
	long marker_index;
	long player_index;
	byte field_c[0xc];
	short flags;
	byte field_1a[2];
	real primary_score;
	real secondary_score;
};
CHECK_SIZE(s_aim_target, 0x24);
CHECK_OFFSET(s_aim_target, flags, offsetof(s_player_action, targeting_weights) - offsetof(s_player_action, target_object_index));

// The gamepad writes all four bytes of request_flags. The action builder reads just the low byte.
struct s_player_input_sample
{
	vector2f movement;
	real main_fire_pressure;
	real offhand_fire_pressure;
	real yaw_delta;
	real pitch_delta;
	dword action_buttons;
	union { dword request_flags; byte requests; };
	word interaction_flags;
	byte unknown22[2];
	real uninverted_pitch;
	s_aim_target aim_target;
};
CHECK_SIZE(s_player_input_sample, 0x4c);
CHECK_OFFSET(s_player_input_sample, request_flags, 0x1c);
CHECK_OFFSET(s_player_input_sample, interaction_flags, 0x20);
CHECK_OFFSET(s_player_input_sample, aim_target, 0x28);

// One entry of g_player_control_globals. Movement and stick hold times persist across frames.
struct s_player_control_action_state
{
	long unit_index;
	dword action_buttons;
	short interaction_flags;
	byte unknown0a[2];
	union { word blocked_buttons; short signed_blocked_buttons; };
	union { word blocked_until_release; short signed_blocked_until_release; };
	union
	{
		struct { real facing_yaw, facing_pitch; };
		s_view_angles facing;
	};
	vector2f movement;
	real main_fire_pressure;
	real offhand_fire_pressure;
	short weapon_set_identifier;
	char main_hand_slot;
	char offhand_slot;
	short next_grenade_index;
	short desired_zoom_level;
	union { bool can_recenter_pitch; byte can_recenter_pitch_byte; };
	char recenter_frame_count;
	byte unknown32[2];
	vector3f carrier_forward;
	long carrier_object_index;
	s_aim_target aim_target;
	bool has_aim_assist;
	byte unknown69[3];
	s_player_action_target interaction_targets;
	real yaw_hold_time;
	real pitch_hold_time;
	real minimum_pitch;
	real maximum_pitch;
	byte is_crouch_held;
	union { bool is_zoom_held; byte zoom_held_byte; };
	short previous_zoom_level;
	short zoom_hold_frame_count;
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

/* Samples the gamepad for player_control_build_action. */
void __stdcall player_control_read_gamepad(
	long controller_index, long user_index, real frame_seconds, real elapsed_seconds,
	s_player_control_input_context *input_context, s_player_input_sample *input_sample);

#endif
