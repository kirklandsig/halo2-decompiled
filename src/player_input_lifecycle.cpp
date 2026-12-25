// @flags /O2 /Gr
/* Sets up the preferences and states of the four gamepads when the game starts, and
   clears them when it ends. */

#include "base_definitions.h"
#include <string.h>
#include <xtl.h>
#include "globals.h"
#include "player_input_lifecycle.h"
#include "input_gamepad_preferences.h"

byte g_input_gamepad_globals[0x6f * 4];

// Clears gamepad preferences, button states and connection flags. Only the PC version also clears
// the start time of the grace period for gamepad changes.
// @retail 0x217c20
void player_input_clear_all(void)
{
	memset(g_input_gamepad_globals, 0, sizeof(g_input_gamepad_globals));
}

struct s_gamepad_preferences
{
	real look_sensitivity_horizontal;
	real look_sensitivity_vertical;
	char button_map[16];
	short unknown18;
	bool unknown1a;
	bool unknown1b;
};
#if !GAME_BUILD // in the PC version this is a field of g_input_gamepad_globals (globals.h)
extern dword g_input_gamepad_change_grace_start_time;
#endif

/* Written this way to match the original's code: input_preferences_set_defaults is called, not expanded. */
#pragma inline_depth(0)

// Sets the four gamepads to their defaults and records which are connected. The grace period keeps
// a gamepad change from immediately ending a movie.
// @retail 0x217bc0
void input_gamepad_state_initialize(void)
{
	memset(g_input_gamepad_globals, 0, sizeof(g_input_gamepad_globals));
	for (long index = 0; index != NONE; )
	{
		long const *index_reference = &index;
		input_preferences_set_defaults(&((s_gamepad_preferences *)g_input_gamepad_globals)[*index_reference]);
		(g_input_gamepad_globals + 0x1b4)[index] = g_input_globals.gamepads[(short)index] != 0;
		long next = NONE;
		if (index >= 0 && index < 3)
			next = index + 1;
		index = next;
	}
	g_input_gamepad_change_grace_start_time = GetTickCount();
	g_input_gamepad_globals[0x1b8] = true;
}
#pragma inline_depth()
