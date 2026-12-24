// @flags /O2 /Gr
/* PLAYER_INPUT_LIFECYCLE.CPP: a lifecycle callback (entry 10, dispose) */

#include "base_definitions.h"
#include <string.h>
#include <xtl.h>
#include "globals.h"

byte g_51ea18[0x6f * 4];

// Clears the gamepad preferences, button states, connection flags and input timer on shutdown.
// @retail 0x217c20
void player_input_clear_all(void)
{
	memset(g_51ea18, 0, sizeof(g_51ea18));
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
void input_preferences_set_defaults(s_gamepad_preferences *preferences);
#if !GAME_BUILD // a field of the input record in the whole game (globals.h)
extern dword g_51ebc8;
#endif

/* retail calls the defaults routine, which sits in a translation unit built
   without automatic inlining */
#pragma inline_depth(0)
// Applies default settings to four gamepads, records connections and starts the input timer.
// @retail 0x217bc0
void input_gamepad_state_initialize(void)
{
	memset(g_51ea18, 0, sizeof(g_51ea18));
	for (long index = 0; index != NONE; )
	{
		long const *index_reference = &index;
		input_preferences_set_defaults(&((s_gamepad_preferences *)g_51ea18)[*index_reference]);
		g_51ebcc[index] = g_4e61cc[(short)index] != 0;
		long next = NONE;
		if (index >= 0 && index < 3)
			next = index + 1;
		index = next;
	}
	g_51ebc8 = GetTickCount();
	g_51ebd0 = true;
}
#pragma inline_depth()
