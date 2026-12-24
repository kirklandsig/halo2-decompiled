// @flags /O2 /arch:SSE /Gr
/* INPUT_GAMEPAD_PREFERENCES.CPP: the end of retail's input_gamepad_preferences.cpp (its
   start, 0x217bc0 and 0x217c40, is not decompiled yet): the default gamepad
   preferences, the reaction to gamepad changes during a movie, and whether a
   local player sits in a seat that takes over its controls */

#include "base_definitions.h"
#include <xtl.h>
#include <string.h>
#include "globals.h"
#include "data_array.h"

/* the gamepad preferences of a player (0x1c bytes) */
struct s_gamepad_preferences
{
	real look_sensitivity_horizontal;
	real look_sensitivity_vertical;
	char button_map[16];
	short stick_layout;
	bool is_look_inverted;
	bool is_flight_look_inverted;
};

// @retail 0x218420
void input_preferences_set_defaults(s_gamepad_preferences *preferences)
{
	preferences->look_sensitivity_horizontal = 120.0f;
	preferences->look_sensitivity_vertical = 60.0f;
	memset(preferences->button_map, NONE, sizeof(preferences->button_map));
	preferences->button_map[0] = 0;
	preferences->button_map[1] = 4;
	preferences->button_map[2] = 2;
	preferences->button_map[3] = 3;
	preferences->button_map[4] = 1;
	preferences->button_map[5] = 5;
	preferences->button_map[6] = 6;
	preferences->button_map[7] = 7;
	preferences->button_map[8] = 12;
	preferences->button_map[9] = 13;
	preferences->button_map[10] = 14;
	preferences->button_map[11] = 15;
	preferences->button_map[12] = 10;
	preferences->button_map[13] = 11;
	preferences->button_map[14] = 0;
	preferences->button_map[15] = 1;
	preferences->stick_layout = 0;
	preferences->is_look_inverted = false;
	preferences->is_flight_look_inverted = false;
}

/* the time of the last input and the time gamepads changed while nothing was played */
#if !GAME_BUILD // a field of the input record in the whole game (globals.h)
dword g_input_gamepad_change_grace_start_time;
#endif
dword g_input_gamepad_first_change_time;

void bink_playback_end(void);

/* told about gamepad insertions and removals: ends a movie that plays
   while the gamepads change, after two seconds without input */
// @retail 0x2184a0
void input_on_gamepad_change(dword device_changes)
{
	if (g_input_gamepad_globals[0x1b8])
	{
		if (device_changes)
		{
			if (GetTickCount() - g_input_gamepad_change_grace_start_time >= 2000 || (g_input_gamepad_first_change_time && GetTickCount() - g_input_gamepad_first_change_time >= 2000))
			{
				if (g_movie_player_state.initialized && !(g_movie_player_state.flags & 0x500))
				{
					bink_playback_end();
				}
			}
		}
		if ((device_changes & 0xfff000) && !g_input_gamepad_first_change_time)
		{
			g_input_gamepad_first_change_time = GetTickCount();
		}
	}
}

/* the local players' player indices */
struct s_local_player_table_view
{
	byte unknown00[0x1c];
	long player_indices[4];
};

/* a player (0x21c bytes) */
struct s_input_player_view
{
	byte unknown00[0x2c];
	long unit_index;
	byte unknown30[0x21c - 0x30];
};

/* an object header (12 bytes) */
struct s_input_object_header
{
	byte unknown00[8];
	byte *object;
};

/* a seat of a unit definition (0xb0 bytes) */
struct s_input_unit_seat
{
	dword flag0 : 1;
	dword flag1 : 1;
	dword controls_player : 1;
	dword unknown03 : 29;
	byte unknown04[0xb0 - 4];
};

static inline byte *input_object_get(long object_index)
{
	return ((s_input_object_header *)g_object_headers->data)[object_index & 0xffff].object;
}

/* whether a local player's unit sits in a seat with its third flag set */
// @retail 0x218510
bool input_is_using_flight_controls(long local_player_index)
{
	long player_index;
	long unit_index;
	bool result;

	if (local_player_index == NONE)
	{
		player_index = NONE;
	}
	else
	{
		player_index = ((s_local_player_table_view *)g_local_player_assignments)->player_indices[local_player_index];
	}
	if (player_index == NONE)
	{
		unit_index = NONE;
	}
	else
	{
		unit_index = ((s_input_player_view *)g_player_records->data)[player_index & 0xffff].unit_index;
	}

	result = false;
	if (unit_index != NONE)
	{
		byte *unit = input_object_get(unit_index);
		long parent_index = *(long *)(unit + 0x14);

		if (parent_index != NONE)
		{
			short seat_index = *(short *)(unit + 0x1fc);

			if (seat_index != NONE)
			{
				byte *parent = input_object_get(parent_index);
				byte *definition = g_tag_instances[*(long *)parent & 0xffff].bytes;
				short type = *(short *)(definition + 0x1f0);

				if (type == 3 || type == 5)
				{
					s_input_unit_seat *seats = *(s_input_unit_seat **)(definition + 0x1cc);

					if (TEST_FIELD_BIT(seats[seat_index].controls_player))
					{
						result = true;
					}
				}
			}
		}
	}
	return result;
}
