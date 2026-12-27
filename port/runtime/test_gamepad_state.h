/* Read and check the game's view of a Linux gamepad in the stream and map tests. */
#ifndef PORT_TEST_GAMEPAD_STATE_H
#define PORT_TEST_GAMEPAD_STATE_H

#include "test.h"

static XINPUT_STATE g_state;

/* Returns true when the change counter advances, saving the new state and
   counter. Try up to 2,000 times, a millisecond apart. */
static bool next_state(HANDLE pad, DWORD *counter)
{
	for (long i = 0; i < 2000; i++)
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
static bool analog_only(BYTE a0, BYTE a1, BYTE a2, BYTE a3, BYTE a4, BYTE a5, BYTE a6, BYTE a7)
{
	const BYTE *b = g_state.Gamepad.bAnalogButtons;
	return b[0] == a0 && b[1] == a1 && b[2] == a2 && b[3] == a3 && b[4] == a4 && b[5] == a5 && b[6] == a6 && b[7] == a7;
}

#endif
