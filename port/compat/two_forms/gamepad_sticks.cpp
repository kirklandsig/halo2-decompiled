// Compares how input_apply_layouts maps gamepad sticks to movement and look controls.
// Tries every signed value of left X and right Y with random values on the other axes.
// Records the trigger pressures as well. The triggers stay released, so both are always 0.
// @part a agree: a gamepad's sticks

#include "../../../src/players/input_gamepad_mapping.cpp"
#include "numbers.h"

s_input_globals g_input_globals;
byte g_input_gamepad_globals[sizeof(s_player_gamepad_storage)];
bool input_is_using_flight_controls(long) { return true; }

static void port_test(void)
{
	s_player_control_gamepad_state *mapped = GAMEPAD_STORAGE->mapped;
	for (int i = 0; i < 65536; i += k_maximum_gamepads)
	{
		for (int j = 0; j < k_maximum_gamepads; j++)
		{
			s_input_controller_sample *state = &g_input_globals.gamepad_states[j];
			s_gamepad_preferences *preferences = &GAMEPAD_STORAGE->preferences[j];

			short const swept_value = (short)(i + j - 32768);
			g_input_globals.gamepads[j] = state;
			state->thumbsticks[_thumbstick_left_x] = swept_value;
			state->thumbsticks[_thumbstick_left_y] = (short)(port_step() >> 16);
			state->thumbsticks[_thumbstick_right_x] = (short)(port_step() >> 16);
			state->thumbsticks[_thumbstick_right_y] = swept_value;
			preferences->stick_layout = (short)((i / k_maximum_gamepads) % k_stick_layout_count);
			preferences->is_look_inverted = (port_step() >> 31) != 0;
		}
		input_apply_layouts();
		for (int j = 0; j < k_maximum_gamepads; j++)
		{
			s_player_control_gamepad_state const &pad = mapped[j];
			real const values[] = { pad.left_trigger_pressure, pad.right_trigger_pressure,
				pad.move_forward, pad.move_left, pad.look_yaw, pad.look_pitch, pad.uninverted_pitch };
			for (unsigned int k = 0; k < NUMBEROF(values); k++)
				port_put('a', false, 0, port_bits(values[k]));
		}
	}
}
