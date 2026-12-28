// @flags /O2 /arch:SSE /Gr
// Handles spawning and returning Oddballs, scoring possession and giving carriers bonuses.
// Also counts kills by and of carriers and lets balls influence where players spawn.
// oddball_update_ball is one tick of a ball's life. c_ball_possession_engine::update in game_engine_defaults.cpp
// calls it for each ball with a home marker, or oddball_spawn_ball if the ball is missing. That file also starts a
// ball's scoring timer on pickup and stops it on drop. Each ball has its own objective slot.
// Its weapon tag, the definition stored in the map, identifies the item as a ball.

#include "object_placement_data.h"
#include "object_datum.h"
#include "object_lifecycle.h"
#include "team_ball_scoring.h"
#include "base_definitions.h"
#include "globals.h"
#include "multiplayer_mode_classes.h"
#include "data_array.h"
#include "game_engine_events.h"
#include "engine_object_definition.h"

#include "game_engine_defaults.h"
#include "player_queries.h"
#include "game_engine_state_queries.h"
#include "game_engine_shared_rules.h"
#include "game_engine_event_responses.h"
#include "game_engine_team_lookup.h"
#include "player_spawn_influences.h"
#include "object_transforms.h"
#include "object_creation.h"
#include "simulation_objects.h"
#include "game_engine_points.h"
#include "items.h"
#include "item_abandonment_tests.h"
#include "game_results_recording.h"
#include "weapon_definition.h"
#include "weapons.h"
#include "game_loop.h"
#include "game_variant_validation.h"
#include "game_engine_interface.h"

enum
{
	_notice_ball_carrier = 0xe,
	// The two entries for a ball in the table of spawn influences (player_spawn_influences.cpp). Each has radii and
	// a weight of its own. Which of them draws players to the ball or keeps them away is up to the tag and the map.
	_spawn_ball_first = 5,
	_spawn_ball_second = 6,
	_oddball_event_spawned = 1,
	_oddball_event_returned = 4,
	_oddball_event_five_possession_intervals = 5,
	_statistic_ball_time = 0x17
};

#define k_ball_return_seconds 40
#define k_ball_tally_announce_interval 5

c_ball_possession_engine g_ball_possession_engine_object;
// The game engine table uses this pointer at startup.
c_game_engine *g_ball_possession_mode_engine = &g_ball_possession_engine_object;

// Returns true if the ball has a home marker and copies its position if requested.
// The lookup stays out of line for both spawning and returning the ball to match the original's code.
__declspec(noinline) bool oddball_get_home_position(point3f *position, long ball_index);

// Tells whether a ball has a home marker, and copies the marker's position if position is given.
// @retail 0x2bc1b0
bool oddball_get_home_position(point3f *position, long ball_index)
{
	bool marker_found_flag = false;
	long marker_index = g_oddball_game_state->home_marker_indices[ball_index];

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

// Counts kills of ball carriers and kills by ball carriers. The killer can earn both on one kill.
// Uncredited kills and kills credited to the victim do not count.
// @retail 0x2bcc10
void c_ball_possession_engine::on_player_kill(long killer, long victim, bool kill_uncredited, long kill_award)
{
	if (player_find_unit_item_of_type(victim, _weapon_objective_ball) != NONE &&
		!kill_uncredited && killer != NONE && killer != victim)
	{
		game_results_add_player_counter(killer, game_engine_is_team_game(), _game_statistic_ball_carriers_killed, 1);
	}
	if (killer != NONE && !kill_uncredited && killer != victim &&
		player_find_unit_item_of_type(killer, _weapon_objective_ball) != NONE)
	{
		game_results_add_player_counter(killer, game_engine_is_team_game(), _game_statistic_kills_as_ball_carrier, 1);
	}
}

// Returns true if the player gets the requested bonus.
// Ball carriers use the Oddball options. Other players use the general rules.
// @retail 0x2bcc90
bool c_ball_possession_engine::player_has_bonus(long player_index, long bonus_type)
{
	bool result = false;

	if (player_find_unit_item_of_type(player_index, _weapon_objective_ball) != NONE)
	{
		if (bonus_type == _player_bonus_extra_damage)
			result = g_current_game->ball_carrier_damage == _variant_carrier_extra_damage;
		else if (bonus_type == _player_bonus_camouflage)
			result = g_current_game->oddball_rules.carrier_camouflage;
		else if (bonus_type == _player_bonus_damage_resistance)
			result = g_current_game->oddball_rules.carrier_damage_resistance;
	}
	else
		result = c_game_engine::player_has_bonus(player_index, bonus_type);
	return result;
}

// Returns the ball carrier status message if the player holds a ball, or NONE.
// Sets allow_shared_message so that the general status messages of all game types take precedence.
// @retail 0x2bcd20
long c_ball_possession_engine::get_player_status_message(long player_index, byte *allow_shared_message)
{
	long result = NONE;

	*allow_shared_message = 1;
	if (player_find_unit_item_of_type(player_index, _weapon_objective_ball) != NONE)
		result = _notice_ball_carrier;
	return result;
}

// Moves a ball back to its home marker.
// @retail 0x2bc340
void oddball_return_ball_home(long ball_index)
{
	s_game_engine_object_entry *entry = game_engine_find_objective_entry((short)ball_index);
	if (entry)
	{
		point3f position;
		oddball_get_home_position(&position, ball_index);
		game_engine_return_objective(&position, entry->object_index);
	}
}

/* Creates a ball at its home marker, registers it as an objective item and announces the spawn. */
// @retail 0x2bc1f0
void oddball_spawn_ball(long ball_index)
{
	long tag_index = engine_object_definition(_engine_object_held_item);

	if (tag_index != NONE)
	{
		s_object_placement_data placement;
		object_placement_set_defaults(&placement, tag_index, NONE, 0);
		if (oddball_get_home_position(&placement.position, ball_index))
		{
			long object_index = object_new_from_placement(&placement);
			if (object_index != NONE)
			{
				game_engine_register_objective(object_index, (short)ball_index);
				{
					s_event event;

					game_engine_event_initialize_inline(&event, _game_event_group_oddball, _oddball_event_spawned);
					game_engine_event_send_inline(&event);
				}
				simulation_object_create_entities(object_index);
			}
		}
	}
}

// Makes each ball influence where players spawn. Adds two influences around the center of the ball's bounds, as far
// as the list has room. The map can override the radii and the weight of each separately.
// @retail 0x2bcd50
void c_ball_possession_engine::add_spawn_influences(long player_index, long list_pointer)
{
	for (long ball_index = 0; ball_index < g_current_game->ball_count; ball_index++)
	{
		s_game_engine_object_entry *entry = game_engine_find_objective_entry((short)ball_index);

		if (entry && entry->object_index != NONE)
		{
			long object_index = entry->object_index;
			s_object_common_datum *object = OBJECT_DATUM_AT(object_index);

			spawn_influence_add_by_type(_spawn_ball_second, &object->bounds_center, (s_spawn_influence_list *)list_pointer);
			spawn_influence_add_by_type(_spawn_ball_first, &object->bounds_center, (s_spawn_influence_list *)list_pointer);
		}
	}
}

void oddball_award_carrier_point(long player_index);

/* Runs one tick of a ball. Returns a loose one after 40 seconds away from home or a fall below the kill plane, a
   height that the map sets.
   The carrier can score once a second. Every fifth interval triggers an announcement. */
// @retail 0x2bc990
void __stdcall oddball_update_ball(long ball_index)
{
	s_game_engine_object_entry *entry = game_engine_find_objective_entry((short)ball_index);

	if (entry && entry->object_index != NONE)
	{
		// Count how long a loose ball has been away from its home marker.
		s_object_common_datum *object = OBJECT_DATUM_AT(entry->object_index);
		dword maximum_away_ticks = g_game_time_globals->ticks_per_second * k_ball_return_seconds;
		point3f position;

		// The return test queries the carried position but checks distance from home separately.
		// This sample goes unused. The home and kill plane tests each obtain their own position.
		item_get_position_or_carrier_head(entry->object_index, &position);
		if (entry->carrier_player_index == NONE && ball_is_away_from_home(ball_index))
		{
			dword ticks = g_oddball_game_state->ticks_away[ball_index] + 1;

			if (ticks > maximum_away_ticks)
				ticks = maximum_away_ticks;
			g_oddball_game_state->ticks_away[ball_index] = (short)ticks;
		}
		else
		{
			g_oddball_game_state->ticks_away[ball_index] = 0;
		}

		// Return a loose ball when the timeout expires or it falls below the kill plane.
		// It must have no parent and still belong to a cluster, a region of the level.
		/* The object is read a second time to match the original's code. */
		s_object_common_datum *current = OBJECT_DATUM_AT(entry->object_index);
		s_weapon_definition *definition = (s_weapon_definition *)g_tag_instances[current->definition_index & k_tag_index_mask].bytes;

		// The weapon view exposes the low byte of the ball's item flags.
		if (definition->objective_type == _weapon_objective_ball &&
			!(((s_weapon_firing_view *)object)->item_flags & k_item_carried_flag) &&
			((dword)g_oddball_game_state->ticks_away[ball_index] >= maximum_away_ticks ||
				item_is_below_kill_plane(entry->object_index)) &&
			object->parent_index == NONE && (bool)((object->object_flags >> (long)_object_in_clusters_bit) & 1))
		{
			s_event event;

			game_engine_event_initialize_inline(&event, _game_event_group_oddball, _oddball_event_returned);
			game_engine_event_send(&event);
			oddball_return_ball_home(ball_index);
		}

		// Count possession even when the round state prevents a score.
		/* The repeated state reads and timer pointers match the original's code. */
		if (entry->carrier_player_index != NONE)
		{
			if (g_oddball_game_state->next_point_ticks[ball_index] != NONE)
			{
				char *timer = &g_oddball_game_state->next_point_ticks[ball_index];

				(*timer)--;
				if (*timer <= 0)
				{
					game_results_record_objective_holder(entry->carrier_player_index, _result_objective_ball,
						entry->objective_slot);
					oddball_award_carrier_point(entry->carrier_player_index);
					char *restart_timer = &g_oddball_game_state->next_point_ticks[ball_index];
					*restart_timer = (char)g_game_time_globals->ticks_per_second;
					g_oddball_game_state->possession_intervals[ball_index]++;

					/* A successful award also increments _statistic_ball_time in oddball_award_carrier_point. */
					game_results_add_player_counter(entry->carrier_player_index, game_engine_is_team_game(),
						_statistic_ball_time, 1);

					// Announce every fifth completed interval, even if the carrier earns no point.
					if (g_oddball_game_state->possession_intervals[ball_index] % k_ball_tally_announce_interval == 0)
					{
						s_event event;

						game_engine_event_initialize_inline(&event, _game_event_group_oddball,
							_oddball_event_five_possession_intervals);
						game_engine_event_set_cause_player(entry->carrier_player_index, &event);
						game_engine_event_send(&event);
					}
				}
			}
		}
		else
		{
			// Reset the streak only when an update finds no carrier.
			g_oddball_game_state->possession_intervals[ball_index] = 0;
		}
	}
}

// Awards the ball carrier one point during an active round.
// The requested round state must also be active unless this machine is a distributed client,
// which receives the results of the game rules from the host.
// If the score changes, the players may hear how many points are left to win.
// @retail 0x2bce70
void oddball_award_carrier_point(long player_index)
{
	if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->round_state == _match_round_active &&
		(g_current_game->simulation_mode == _simulation_distributed_client ||
			g_multiplayer_match_state->requested_round_state == _match_round_active))
	{
		long old_score = game_engine_get_player_score(player_index);

		if (game_engine_add_player_score(1, player_index))
		{
			bool by_team = false;

			if (g_game_engine_table[g_multiplayer_match_state->engine_index])
			{
				by_team = TEST_FIELD_BIT(g_current_game->variant_flags.teams_enabled);
			}
			game_results_add_player_counter(player_index, by_team, _statistic_ball_time, 1);
		}
		long score = game_engine_get_player_score(player_index);
		if (old_score != score)
		{
			player_announce_points_to_win(player_index, score);
		}
	}
}
