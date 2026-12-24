// @flags /O2 /arch:SSE /Gr
/* The rules of the ball game (Oddball) for its balls: placing them at their home markers, bringing back those
   left lying too long, and the points for the player who holds one. game_engine_defaults.cpp has the other
   rules of this mode. The balls are kept in the list of objective items under the team numbers 0 to 2, so
   team is the index of a ball in this file. */

#include "base_definitions.h"
#include "globals.h"
#include "multiplayer_mode_classes.h"
#include "data_array.h"
#include "game_engine_events.h"
#include "engine_object_definition.h"

struct s_game_engine_data;
extern s_game_engine_data *g_oddball_game_state;

/* the state of the ball game, with the values of up to three balls */
struct s_oddball_state
{
	byte unknown00[0xc];
	long markers[3]; /* the home markers, or NONE */
	/* the ticks until the player who holds the ball gets the next point, or NONE while nobody holds it, and
	   the points of this player since the ball was picked up */
	char point_timers[3];
	char point_tallies[3];
	/* how long the ball has been lying away from its home marker */
	short ticks_away[3];
};

long player_find_unit_item_of_type(long player_index, long type);
bool game_engine_is_team_game();
void game_results_add_player_counter(long player_index, bool by_team, long counter, long delta);

c_ball_possession_engine g_ball_possession_engine_object;
/* the pointer that is copied into g_game_engine_table when the game starts */
c_game_engine *g_ball_possession_mode_engine = &g_ball_possession_engine_object;

__declspec(noinline) bool oddball_get_home_position(point3f *position, long index);

// Tells whether a ball has a home marker, and copies the marker's position if position is given.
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

// A player was killed: the killer, the victim and whether it was a betrayal. Gives the killer statistic 0x1a
// for killing a player who holds a ball and 0x19 for holding a ball during the kill. Betrayals and suicides
// do not count.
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

// Tells whether a player who holds a ball gets a bonus from the options of the game: 1 camouflage, 2 more
// damage, 3 less damage taken. The general rules decide for the others.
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

// Chooses the status message of a player: 0xe for one who holds a ball, or NONE. Sets b to let the general
// messages come first.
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

// Moves a ball back to its home marker.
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

/* Creates a ball at its home marker, adds it to the objective items and sends event 4 (subtype 1). */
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

// Adds two influences on the choice of spawn points, of types 6 and 5, around each ball of the game.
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

/* a ball in the list of objective items; player_index is the player who holds it, or NONE */
struct s_oddball_team_entry
{
	long object_index;
	short team;
	byte unknown06[0xc - 6];
	long player_index;
};

/* the ball as an object, as oddball_update_ball reads it */
struct s_oddball_return_view
{
	long definition_index;
	dword flags;
	byte unknown08[0x14 - 8];
	long parent_index;
	byte unknown18[0x12c - 0x18];
	byte item_flags;
};

/* Updates a ball in every tick. A ball that lies away from its home for 40 seconds or falls below the kill
   plane goes back there, with event 4 (subtype 4). The player who holds it gets a point each second, and
   every fifth point in a row sends event 4 (subtype 5). Statistic 0x17 counts the points here and once more
   in oddball_award_carrier_point. The state is read again at each use, and the timer is changed through
   pointers, to match the original's code. */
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

		/* The object is read a second time to match the original's code. */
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

// Gives one point to the player who holds a ball while a round is running. If the score changed, the players
// may hear how many points are left to win.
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
