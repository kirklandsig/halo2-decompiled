/* Converts gamepad input into movement, view changes and action requests for one local player per frame. */

#ifndef PLAYER_CONTROL_GAMEPAD_INPUT_H
#define PLAYER_CONTROL_GAMEPAD_INPUT_H

#include "base_definitions.h"

struct s_player_control_input_context;
struct s_player_input_sample;

/* Samples the gamepad for player_control_build_action. */
void __stdcall player_control_read_gamepad(
	long controller_index, long user_index, real frame_seconds, real elapsed_seconds,
	s_player_control_input_context *input_context, s_player_input_sample *input_sample);

#endif
