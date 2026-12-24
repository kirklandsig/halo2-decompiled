#include "base_definitions.h"
#include "globals.h"
#include "multiplayer_mode_classes.h"
#include "data_array.h"
#include "game_engine_events.h"
#include "engine_object_definition.h"

// @flags /O2 /arch:SSE /Gr

/* TEAM_BALL_SCORING.CPP: the game engine whose vtable is at 0x45c7a8 (the second
   engine object at g_ball_possession_engine_object): its slots 30..50, which multiplayer_mode_classes.h numbers
   v0..v20 (its slots 0..28 are c_game_engine_derived's v22..v50 in
   game_engine_defaults.cpp), and the helpers they use. The engine keeps up to three
   marker indices in its state (g_oddball_game_state, defined by game_engine_defaults.cpp). */

struct s_game_engine_data;
extern s_game_engine_data *g_oddball_game_state;

/* the engine's state, as these functions read it */
struct s_oddball_state
{
	byte unknown00[0xc];
	long markers[3];
	/* each team's countdown to its next point while a player holds its
	   item, and the points counted so far in this hold */
	char point_timers[3];
	char point_tallies[3];
	/* how long each team's item has been away from home */
	short ticks_away[3];
};

long player_find_unit_item_of_type(long player_index, long type);
bool game_engine_is_team_game();
void game_results_add_player_counter(long player_index, bool by_team, long counter, long delta);

/* the engine object (g_ball_possession_engine_object; the engine pointer array at g_kill_scoring_mode_engine
   points at it) */
c_ball_possession_engine g_ball_possession_engine_object;
/* the engine pointer that start-up (0x378500) copies into g_game_engine_table */
c_game_engine *g_ball_possession_mode_engine = &g_ball_possession_engine_object;

__declspec(noinline) bool oddball_get_home_position(point3f *position, long index);

// Checks for a ball home marker and copies its position if requested.
// @retail 0x2bc1b0
bool oddball_get_home_position(point3f *position, long index)
{
	bool marker_found_flag = false;
	long marker_index = ((s_oddball_state *)g_oddball_game_state)->markers[index];

	if (marker_index != NONE)
	{
		s_marker_entry *marker = &g_scenario->marker_entries[marker_index];

		if (position)
		{
			*position = marker->position;
		}
		marker_found_flag = true;
	}
	return marker_found_flag;
}

// @retail 0x2bcc10
void c_ball_possession_engine::v0(long player_index, long other_player_index, bool flag, long)
{
	if (player_find_unit_item_of_type(other_player_index, 2) != NONE && !flag && player_index != NONE && player_index != other_player_index)
	{
		game_results_add_player_counter(player_index, game_engine_is_team_game(), 0x1a, 1);
	}
	if (player_index != NONE && !flag && player_index != other_player_index && player_find_unit_item_of_type(player_index, 2) != NONE)
	{
		game_results_add_player_counter(player_index, game_engine_is_team_game(), 0x19, 1);
	}
}

// @retail 0x2bcc90
bool c_ball_possession_engine::v5(long player_index, long type)
{
	bool result = false;

	if (player_find_unit_item_of_type(player_index, 2) != NONE)
	{
		if (type == 2)
			result = g_current_game_options->ball_carrier_damage == 0;
		else if (type == 1)
			result = g_current_game_options->flags22c_bits.bit1;
		else if (type == 3)
			result = g_current_game_options->flags22c_bits.grants_combat_trait;
	}
	else
		result = c_game_engine::v5(player_index, type);
	return result;
}

// @retail 0x2bcd20
long c_ball_possession_engine::v7(long player_index, byte *b)
{
	long result = NONE;

	*b = 1;
	if (player_find_unit_item_of_type(player_index, 2) != NONE)
		result = 0xe;
	return result;
}

struct s_team_entry;
struct s_spawn_influence_list;
s_team_entry *game_engine_find_team_entry(short team);
void game_engine_return_objective(point3f const *point, long object_index);

// Returns the team ball to the position of its home marker.
// @retail 0x2bc340
void oddball_return_ball_home(long team)
{
	long *entry = (long *)game_engine_find_team_entry((short)team);
	if (entry)
	{
		point3f position;
		oddball_get_home_position(&position, team);
		game_engine_return_objective(&position, *entry);
	}
}

void spawn_influence_add_by_type(long type, point3f const *point, s_spawn_influence_list *list);

struct s_effect_owner;
void object_placement_set_defaults(void *data, long tag_index, long object_index, s_effect_owner const *owner);
long __stdcall object_new_from_placement(void *creation);
void game_engine_register_objective(long object_index, short team);
void __stdcall simulation_object_create_entities(long object_index);
struct s_oddball_spawn_placement
{
	byte field_0[0x1c];
	point3f position;
	byte field_28[0xc4 - 0x28];
};

/* creates the team's item at its marker and sends the event for it */
// @retail 0x2bc1f0
void oddball_spawn_ball(long team)
{
	long tag_index = engine_object_definition(_engine_object_held_item);

	if (tag_index != NONE)
	{
		s_oddball_spawn_placement placement;
		object_placement_set_defaults(&placement, tag_index, NONE, 0);
		if (oddball_get_home_position(&placement.position, team))
		{
			long object_index = object_new_from_placement(&placement);
			if (object_index != NONE)
			{
				game_engine_register_objective(object_index, (short)team);
				{
					s_event event;

					game_engine_event_initialize_inline(&event, 4, 1);
					game_engine_event_send_inline(&event);
				}
				simulation_object_create_entities(object_index);
			}
		}
	}
}

struct s_oddball_object_header
{
	dword unknown00[2];
	byte *object;
};

struct s_oddball_position_view
{
	byte unknown00[0x30];
	point3f position;
};

// @retail 0x2bcd50
void c_ball_possession_engine::v2(long unused, long list_pointer)
{
	for (long i = 0; i < g_current_game_options->mode_setting; i++)
	{
		long *entry = (long *)game_engine_find_team_entry((short)i);

		if (entry && *entry != NONE)
		{
			long object_index = *entry;
			s_oddball_position_view *object = (s_oddball_position_view *)((s_oddball_object_header *)g_object_headers->data)[object_index & 0xffff].object;

			spawn_influence_add_by_type(6, &object->position, (s_spawn_influence_list *)list_pointer);
			spawn_influence_add_by_type(5, &object->position, (s_spawn_influence_list *)list_pointer);
		}
	}
}

bool game_engine_add_player_score(long delta, long player_index);
long game_engine_get_player_score(dword player_index);
void player_announce_points_to_win(long player_index, long score);
void item_get_carried_position(long item_index, point3f *position);
bool team_ball_away_from_home(long team);
bool item_is_below_kill_plane(long item_index);
void game_results_record_objective_holder(long player_index, long value14, long value10);
void oddball_award_carrier_point(long player_index);

/* a team's item, as these functions read it (game_engine_find_team_entry's entries) */
struct s_oddball_team_entry
{
	long object_index;
	short team;
	byte unknown06[0xc - 6];
	long player_index;
};

/* an item object, as oddball_update_ball reads it */
struct s_oddball_return_view
{
	long definition_index;
	dword flags;
	byte unknown08[0x14 - 8];
	long parent_index;
	byte unknown18[0x12c - 0x18];
	byte item_flags;
};

/* updates a team's item each tick: how long it has been away from home, its
   return home once it has waited too long, and the points of the player
   holding it */
// The state global is read at each use (retail reloads it after every call that can move it and
// keeps no pointer across them), and the countdown is decremented through a pointer to its element
// while the NONE test reads the field itself: retail loads the timer, decrements a copy of it in a
// second register and tests that value copied back (`mov cl, al; dec cl; mov al, cl; test al, al`).
// The timer's reset also goes through a pointer to its element, which keeps the reset's store ahead
// of the tally's load as in retail.
// @retail 0x2bc990
void __stdcall oddball_update_ball(long team)
{
	s_oddball_team_entry *entry = (s_oddball_team_entry *)game_engine_find_team_entry((short)team);

	if (entry && entry->object_index != NONE)
	{
		s_oddball_return_view *object = (s_oddball_return_view *)((s_oddball_object_header *)g_object_headers->data)[entry->object_index & 0xffff].object;
		dword maximum = g_game_time_globals->ticks_per_second * 40;
		point3f position;

		item_get_carried_position(entry->object_index, &position);
		if (entry->player_index == NONE && team_ball_away_from_home(team))
		{
			dword ticks = ((s_oddball_state *)g_oddball_game_state)->ticks_away[team] + 1;

			if (ticks > maximum)
				ticks = maximum;
			((s_oddball_state *)g_oddball_game_state)->ticks_away[team] = (short)ticks;
		}
		else
		{
			((s_oddball_state *)g_oddball_game_state)->ticks_away[team] = 0;
		}

		/* the item's object, read again for its definition */
		s_oddball_return_view *current = (s_oddball_return_view *)((s_oddball_object_header *)g_object_headers->data)[entry->object_index & 0xffff].object;
		byte *definition = g_tag_instances[current->definition_index & 0xffff].bytes;

		if (*(short *)(definition + 0x290) == 2 && !(object->item_flags & 1) &&
			((dword)((s_oddball_state *)g_oddball_game_state)->ticks_away[team] >= maximum || item_is_below_kill_plane(entry->object_index)) &&
			object->parent_index == NONE && (bool)((object->flags >> 8) & 1))
		{
			s_event event;

			game_engine_event_initialize_inline(&event, 4, 4);
			game_engine_event_send(&event);
			oddball_return_ball_home(team);
		}
		if (entry->player_index != NONE)
		{
			if (((s_oddball_state *)g_oddball_game_state)->point_timers[team] != NONE)
			{
				char *timer = &((s_oddball_state *)g_oddball_game_state)->point_timers[team];

				(*timer)--;
				if (*timer <= 0)
				{
					game_results_record_objective_holder(entry->player_index, 3, entry->team);
					oddball_award_carrier_point(entry->player_index);
					char *timer_slot = &((s_oddball_state *)g_oddball_game_state)->point_timers[team];
					*timer_slot = (char)g_game_time_globals->ticks_per_second;
					((s_oddball_state *)g_oddball_game_state)->point_tallies[team]++;
					game_results_add_player_counter(entry->player_index, game_engine_is_team_game(), 0x17, 1);
					if (((s_oddball_state *)g_oddball_game_state)->point_tallies[team] % 5 == 0)
					{
						s_event event;

						game_engine_event_initialize_inline(&event, 4, 5);
						game_engine_event_set_cause_player(entry->player_index, &event);
						game_engine_event_send(&event);
					}
				}
			}
		}
		else
		{
			((s_oddball_state *)g_oddball_game_state)->point_tallies[team] = 0;
		}
	}
}

// Tries to award one point to the carrier and announces points remaining when the score changes.
// @retail 0x2bce70
void oddball_award_carrier_point(long player_index)
{
	if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->round_state == 1 &&
		(g_current_game_options->mode == 4 || g_multiplayer_match_state->requested_round_state == 1))
	{
		long old_score = game_engine_get_player_score(player_index);

		if (game_engine_add_player_score(1, player_index))
		{
			bool by_team = false;

			if (g_game_engine_table[g_multiplayer_match_state->engine_index])
			{
				by_team = TEST_FIELD_BIT(g_current_game_options->variant_flags.bit0);
			}
			game_results_add_player_counter(player_index, by_team, 0x17, 1);
		}
		long score = game_engine_get_player_score(player_index);
		if (old_score != score)
		{
			player_announce_points_to_win(player_index, score);
		}
	}
}
