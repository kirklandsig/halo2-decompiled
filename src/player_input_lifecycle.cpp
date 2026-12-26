// @flags /O2 /Gr
/* Sets up the preferences and states of the four gamepads when the game starts, and
   clears them when it ends. */

#include "base_definitions.h"
#include <string.h>
#include <xtl.h>
#include "globals.h"
#include "player_input_lifecycle.h"
#include "input_gamepad_preferences.h"

byte g_input_gamepad_globals[sizeof(s_player_gamepad_storage)];

// Clears gamepad preferences, button states and connection flags. Only the PC version also clears
// the start time of the grace period for gamepad changes.
// @retail 0x217c20
void player_input_clear_all(void)
{
	memset(g_input_gamepad_globals, 0, sizeof(g_input_gamepad_globals));
}

#if !GAME_BUILD // in the PC version this is a field of g_input_gamepad_globals (globals.h)
extern dword g_input_gamepad_change_grace_start_time;
#endif

/* Written this way to match the original's code: input_preferences_set_defaults is called, not expanded. */
#pragma inline_depth(0)

// Set defaults for all four gamepads and record which are connected. Start the two-second
// grace timer that input_on_gamepad_change checks before ending a movie.
// @retail 0x217bc0
void input_gamepad_state_initialize(void)
{
	memset(g_input_gamepad_globals, 0, sizeof(g_input_gamepad_globals));
	for (long index = 0; index != NONE; )
	{
		// The gamepad index stays on the stack across the call to input_preferences_set_defaults
		// to match the original's code.
		long const *index_reference = &index;
		input_preferences_set_defaults(&((s_player_gamepad_storage *)g_input_gamepad_globals)->preferences[*index_reference]);
		((s_player_gamepad_storage *)g_input_gamepad_globals)->has_mapped_state[index] =
			g_input_globals.gamepads[(short)index] != 0;
		long next = NONE;
		if (index >= 0 && index < (long)k_maximum_gamepads - 1)
			next = index + 1;
		index = next;
	}
	g_input_gamepad_change_grace_start_time = GetTickCount();
	((s_player_gamepad_storage *)g_input_gamepad_globals)->initialized = true;
}
#pragma inline_depth()
