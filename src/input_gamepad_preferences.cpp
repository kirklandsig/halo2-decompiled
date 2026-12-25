// @flags /O2 /arch:SSE /Gr
/* Local players start with a common gamepad layout and can invert pitch separately for flight.
   Connecting or removing a gamepad can also end a movie after a short grace period. */

#include "base_definitions.h"
#include "unit_record.h"
#include "units.h"
#include "player_datum.h"
#include "object_tag_definitions.h"
#include "vehicle_tag_definition.h"
#include <xtl.h>
#include <string.h>
#include "globals.h"
#include "data_array.h"
#include "input_gamepad_preferences.h"
#include "gamepad_preferences.h"
#include "movie_player.h"

/* The look speeds of sensitivity 3, in degrees per second. */
#define k_default_look_sensitivity_horizontal 120.0f
#define k_default_look_sensitivity_vertical 60.0f

/* A gamepad that comes or goes does not end a movie before this time. */
enum { k_gamepad_change_grace_milliseconds = 2000 };

/* The bits that input_on_gamepad_change takes for gamepads that were plugged in. */
enum { k_gamepad_insertions_mask = 0xfff000 };

/* A movie with one of these flags goes on when a gamepad comes or goes. */
enum { k_movie_ignores_gamepad_changes_mask = 0x500 };

/* The byte of g_input_gamepad_globals that input_gamepad_state_initialize sets. */
enum { k_input_gamepad_is_initialized_offset = 0x1b8 };

/* The left stick moves the player and the right stick aims. */
// @retail 0x218420
void input_preferences_set_defaults(s_gamepad_preferences *preferences)
{
	preferences->look_sensitivity_horizontal = k_default_look_sensitivity_horizontal;
	preferences->look_sensitivity_vertical = k_default_look_sensitivity_vertical;
	memset(preferences->button_map, NONE, sizeof(preferences->button_map));
	preferences->button_map[_gamepad_action_jump] = _gamepad_button_a;
	preferences->button_map[_gamepad_action_switch_grenade] = _gamepad_button_black;
	preferences->button_map[_gamepad_action_use_or_reload] = _gamepad_button_x;
	preferences->button_map[_gamepad_action_switch_weapon] = _gamepad_button_y;
	preferences->button_map[_gamepad_action_melee] = _gamepad_button_b;
	preferences->button_map[_gamepad_action_flashlight] = _gamepad_button_white;
	preferences->button_map[_gamepad_action_throw_grenade] = _gamepad_button_left_trigger;
	preferences->button_map[_gamepad_action_fire] = _gamepad_button_right_trigger;
	preferences->button_map[_gamepad_action_start] = _gamepad_button_start;
	preferences->button_map[_gamepad_action_back] = _gamepad_button_back;
	preferences->button_map[_gamepad_action_crouch] = _gamepad_button_left_stick;
	preferences->button_map[_gamepad_action_zoom] = _gamepad_button_right_stick;
	preferences->button_map[_gamepad_action_lean_left] = _gamepad_button_pad_left;
	preferences->button_map[_gamepad_action_lean_right] = _gamepad_button_pad_right;
	preferences->button_map[_gamepad_action_accept] = _gamepad_button_a;
	preferences->button_map[_gamepad_action_cancel] = _gamepad_button_b;
	preferences->stick_layout = _stick_layout_default;
	preferences->is_look_inverted = false;
	preferences->is_flight_look_inverted = false;
}

/* The PC version keeps the grace timer in g_input_gamepad_globals so clearing the record resets it. */
#if !GAME_BUILD
dword g_input_gamepad_change_grace_start_time;
#endif
dword g_input_gamepad_first_change_time;

/* Ends the movie that plays when a gamepad comes or goes. That can happen once the grace time has passed since
   either the start of the game or the first gamepad was plugged in. */
// @retail 0x2184a0
void input_on_gamepad_change(dword device_changes)
{
	if (g_input_gamepad_globals[k_input_gamepad_is_initialized_offset])
	{
		if (device_changes)
		{
			if (GetTickCount() - g_input_gamepad_change_grace_start_time >= k_gamepad_change_grace_milliseconds || (g_input_gamepad_first_change_time && GetTickCount() - g_input_gamepad_first_change_time >= k_gamepad_change_grace_milliseconds))
			{
				if (g_movie_player_state.initialized && !(g_movie_player_state.flags & k_movie_ignores_gamepad_changes_mask))
				{
					bink_playback_end();
				}
			}
		}
		if ((device_changes & k_gamepad_insertions_mask) && !g_input_gamepad_first_change_time)
		{
			g_input_gamepad_first_change_time = GetTickCount();
		}
	}
}

/* The part of g_local_player_assignments with the player of each controller, or NONE. */
struct s_local_player_table_view
{
	byte unknown00[0x1c];
	long player_indices[4];
};

/* The kinds of vehicle that fly (s_vehicle_tag_definition::type). */
enum
{
	_vehicle_type_first_flying = 3,
	_vehicle_type_second_flying = 5
};

static inline s_object_common_datum *input_object_get(long object_index)
{
	return OBJECT_DATUM_AT(object_index);
}

/* Tells whether a local player steers a vehicle that flies, for the setting that inverts the look only then. */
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
		unit_index = ((s_player_datum *)g_player_records->data)[player_index & 0xffff].unit_index;
	}

	result = false;
	if (unit_index != NONE)
	{
		s_unit_record *unit = (s_unit_record *)input_object_get(unit_index);
		long parent_index = unit->parent_index;

		if (parent_index != NONE)
		{
			short seat_index = unit->parent_seat_index;

			if (seat_index != NONE)
			{
				s_object_common_datum *parent = input_object_get(parent_index);
				byte *definition = g_tag_instances[parent->definition_index & 0xffff].bytes;
				short type = *(short *)(definition + offsetof(s_vehicle_tag_definition, type));

				if (type == _vehicle_type_first_flying || type == _vehicle_type_second_flying)
				{
					s_unit_seat_definition *seats = *(s_unit_seat_definition **)(definition + offsetof(s_unit_definition, unit.seats.address));

					if (TEST_FIELD_BIT(seats[seat_index].flags.can_steer))
					{
						result = true;
					}
				}
			}
		}
	}
	return result;
}
