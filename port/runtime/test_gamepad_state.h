/* port/runtime/test_gamepad_state.h: read and check the game's view of a Linux gamepad, for gamepad_test.cpp and
   gamepad_map_test.cpp. */
#ifndef PORT_TEST_GAMEPAD_STATE_H
#define PORT_TEST_GAMEPAD_STATE_H

#include "test.h"

static XINPUT_STATE g_state;

/* Wait for a state other than the one *COUNTER stands for, the change count
   the caller saw last. Return true with the new state in g_state and its
   count in *COUNTER. Try up to 10,000 times, a millisecond apart, then
   return false. */
static bool next_state(HANDLE pad, DWORD *counter)
{
	for (long i = 0; i < 10000; i++)
	{
		if (SUCCEEDED(XInputGetState(pad, &g_state)) && g_state.port_change_count != *counter)
		{
			*counter = g_state.port_change_count;
			return true;
		}
		Sleep(1);
	}
	return false;
}

/* Does the last state match all eight analog button pressures? */
static bool analog_only(BYTE a, BYTE b, BYTE x, BYTE y, BYTE black, BYTE white, BYTE left_trigger, BYTE right_trigger)
{
	const BYTE *pressures = g_state.Gamepad.bAnalogButtons;
	return pressures[0] == a && pressures[1] == b && pressures[2] == x && pressures[3] == y &&
		pressures[4] == black && pressures[5] == white && pressures[6] == left_trigger && pressures[7] == right_trigger;
}

#endif
