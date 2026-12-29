// @flags /O2 /arch:SSE /Gr
/* Sets a gamepad's default preferences and tells whether its player steers a hover or flight vehicle,
   for which pitch can be inverted separately. The file can also end an eligible movie when a gamepad
   is connected or removed, once a short grace period is over. */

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
#include "player_lifecycle.h"
#include "port_differences.h"
#include "gamepad_change_grace.h"

/* The look speeds of sensitivity 3, in degrees per second. */
#define k_default_look_sensitivity_horizontal 120.0f
#define k_default_look_sensitivity_vertical 60.0f

/* A gamepad that comes or goes does not end a movie before this time. */
enum { k_gamepad_change_grace_milliseconds = 2000 };

/* The bits of device_changes that stand for an inserted gamepad. The mask accepts bits 12 through 23.
   input_update_device_changes sets only 12 through 15, one for each port. */
enum { k_gamepad_insertions_mask = 0xfff000 };

/* Sets the default look speeds, button assignments and stick layout with both inversion settings off.
   The left stick moves the player and the right stick aims. */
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

/* The grace timer holds the GetTickCount time at which the current grace period began.
   input_gamepad_state_initialize, main_play_intro_movie and the wait for a map copy in loading.cpp restart it.
   The PC version keeps the grace timer in g_input_gamepad_globals so clearing the record resets it. */
CONSOLE_ONLY(dword g_input_gamepad_change_grace_start_time;)
dword g_input_gamepad_first_insertion_time;

/* Records the first gamepad insertion and ends eligible movies on a gamepad change.
   It ignores changes until gamepad preferences are initialized. Either the latest grace
   timer reset or the first recorded insertion must be at least two seconds ago.
   Movies allowed during map copying and movies that ignore gamepad changes keep playing. */
// @retail 0x2184a0
void input_on_gamepad_change(dword device_changes)
{
	if (((s_player_gamepad_storage *)g_input_gamepad_globals)->initialized)
	{
		if (device_changes)
		{
			if (GetTickCount() - g_input_gamepad_change_grace_start_time >= k_gamepad_change_grace_milliseconds ||
				(g_input_gamepad_first_insertion_time &&
				GetTickCount() - g_input_gamepad_first_insertion_time >= k_gamepad_change_grace_milliseconds))
			{
				if (g_movie_player_state.initialized && !(g_movie_player_state.flags &
					(k_movie_flag_allow_during_map_copy | k_movie_flag_ignores_gamepad_changes)))
				{
					bink_playback_end();
				}
			}
		}
		if ((device_changes & k_gamepad_insertions_mask) && !g_input_gamepad_first_insertion_time)
		{
			g_input_gamepad_first_insertion_time = GetTickCount();
		}
	}
}

static inline s_object_common_datum *input_object_get(long object_index)
{
	return OBJECT_DATUM_AT(object_index);
}

/* Returns true if the controller's player can steer a hover or flight vehicle from the current seat.
   Only then does the flight setting invert pitch. */
// @retail 0x218510
bool input_is_using_flight_controls(long controller_index)
{
	long player_index;
	long unit_index;
	bool result;

	// An unassigned controller cannot use flight controls.
	if (controller_index == NONE)
	{
		player_index = NONE;
	}
	else
	{
		// The full player globals also map controllers to players.
		player_index = ((s_players_globals *)g_local_player_assignments)->controller_player_indices[controller_index];
	}
	if (player_index == NONE)
	{
		unit_index = NONE;
	}
	else
	{
		unit_index = ((s_player_datum *)g_player_records->data)[player_index & k_player_slot_mask].unit_index;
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
				s_vehicle_tag_definition const *definition =
					(s_vehicle_tag_definition const *)g_tag_instances[parent->definition_index & k_tag_index_mask].bytes;
				short type = definition->type;

				// Passengers keep their usual aim even in flight.
				if (type == _vehicle_kind_hover || type == _vehicle_flight)
				{
					s_unit_seat_definition const *seats = (s_unit_seat_definition const *)definition->unit.seats.address;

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
