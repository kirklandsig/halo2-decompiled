// port/compat/two_forms/gamepad_sticks.cpp: the sticks of a gamepad, input_apply_layouts.
// @part a agree: a gamepad's sticks

#include "../../../src/input_gamepad_mapping.cpp"
#include "numbers.h"

s_input_globals g_input_globals;
byte g_input_gamepad_globals[0x1bc];
bool input_is_using_flight_controls(long) { return true; }

static void port_test(void)
{
	for (int i = 0; i < 65536; i += 4)
	{
		for (int j = 0; j < 4; j++)
		{
			s_input_state *state = (s_input_state *)&g_input_globals.gamepad_states[j];
			s_gamepad_preferences *preferences = &((s_gamepad_preferences *)g_input_gamepad_globals)[j];

			g_input_globals.gamepads[j] = state;
			state->thumbsticks[0] = (short)(i + j - 32768);
			state->thumbsticks[1] = (short)(port_step() >> 16);
			state->thumbsticks[2] = (short)(port_step() >> 16);
			state->thumbsticks[3] = (short)(i + j - 32768);
			preferences->stick_layout = (short)(i >> 2) & 3;
			preferences->is_look_inverted = (port_step() >> 31) != 0;
		}
		input_apply_layouts();
		for (int j = 0; j < 4; j++)
			for (int k = 0; k < 7; k++)
				port_put('a', false, 0, port_bits((&((s_mapped_gamepad_state *)(g_input_gamepad_globals + 0x70))[j].left_trigger)[k]));
	}
}
