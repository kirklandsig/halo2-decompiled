/* The buttons of a gamepad, in the order in which the input system keeps them (s_input_controller_sample):
   the eight that measure how hard they are pressed, then the eight that are only up or down. */

#ifndef GAMEPAD_BUTTONS_H
#define GAMEPAD_BUTTONS_H

enum e_gamepad_button
{
	_gamepad_button_a = 0,
	_gamepad_button_b,
	_gamepad_button_x,
	_gamepad_button_y,
	_gamepad_button_black,
	_gamepad_button_white,
	_gamepad_button_left_trigger,
	_gamepad_button_right_trigger,
	_gamepad_button_pad_up,
	_gamepad_button_pad_down,
	_gamepad_button_pad_left,
	_gamepad_button_pad_right,
	_gamepad_button_start,
	_gamepad_button_back,
	_gamepad_button_left_stick,
	_gamepad_button_right_stick,
	k_all_gamepad_buttons_count
};

#endif
