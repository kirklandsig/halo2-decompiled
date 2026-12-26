/* How the gamepad of a local player is set up: which button stands for each action, what the two sticks do and
   how fast the player looks around. */

#ifndef GAMEPAD_PREFERENCES_H
#define GAMEPAD_PREFERENCES_H

#include "base_definitions.h"
#include "layout_checks.h"

/* The actions that the buttons of a pad stand for, in the order of s_gamepad_preferences::button_map. */
enum e_gamepad_action
{
	_gamepad_action_jump = 0,
	_gamepad_action_switch_grenade,
	_gamepad_action_use_or_reload,
	_gamepad_action_switch_weapon,
	_gamepad_action_melee,
	_gamepad_action_flashlight,
	_gamepad_action_throw_grenade,
	_gamepad_action_fire,
	_gamepad_action_start,
	_gamepad_action_back,
	_gamepad_action_crouch,
	_gamepad_action_zoom,
	_gamepad_action_lean_left,
	_gamepad_action_lean_right,
	_gamepad_action_accept,
	_gamepad_action_cancel,
	k_gamepad_action_count
};

/* By default the left stick moves the player and the right stick aims. Swapped exchanges their roles.
   The mixed layouts put turning and forward movement on one stick, strafing and pitch on the other. */
enum e_stick_layout
{
	_stick_layout_default = 0,
	_stick_layout_swapped,
	_stick_layout_look_sideways_on_left,
	_stick_layout_look_sideways_on_right,
	k_stick_layout_count
};

/* The input system keeps one set per controller. Look speeds are degrees per second at full stick travel.
   Each action selects an e_gamepad_button. Several actions can share a button. */
struct s_gamepad_preferences
{
	real look_sensitivity_horizontal;
	real look_sensitivity_vertical;
	char button_map[k_gamepad_action_count];
	short stick_layout;
	bool is_look_inverted;
	bool is_flight_look_inverted;  /* Also invert pitch when steering a hover or flight vehicle. */
};
CHECK_SIZE(s_gamepad_preferences, 0x1c);

#endif
