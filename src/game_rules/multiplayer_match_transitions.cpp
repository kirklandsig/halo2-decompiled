// @flags /O2 /arch:SSE /Gr
// Runs a multiplayer match tick by tick, from its first round to the final standings.
// Each tick has two halves. Before physics, game_engine_tick_gameplay updates the players and the rules of the game
// type. The host also advances the clock during active play.
// After physics, game_engine_update_round_transitions moves the host from one round to
// the next. When the match ends, it records the standings with game_engine_record_final_scores
// if results are enabled and not yet final.

#include "data_array.h"
#include "base_definitions.h"
#include "player_update_fields.h"
#include "player_datum.h"
#include "object_datum.h"
#include "globals.h"
#include "game_results_snapshot.h"
#include "game_engine_interface.h"
#include "game_engine_shared_rules.h"
#include "game_engine_events.h"
#include "x87_round.h"
#include "game_loop.h"
#include "game_engine_globals_update.h"
#include "multiplayer_match_transitions.h"
#include "simulation_event_senders.h"
#include "simulation_entity_create.h"
#include "player_queries.h"
#include "game_engine_state_queries.h"
#include "game_results_record_and_updates.h"
#include "game_engine_event_responses.h"
#include "game_engine_standings.h"
#include "game_results_queries.h"
#include "game_event_sounds.h"
#include "voice_recent_talker.h"
#include "player_marker_activity.h"
#include "teleporters.h"
#include "game_time.h"
#include "player_lifecycle.h"
#include "local_player_lookup.h"
#include "game_engine_team_lookup.h"

enum
{
	k_small_match_player_limit = 8,
	k_large_match_flag = 1,
	k_inactive_fade_delay_seconds = 4,
	k_round_results_seconds = 5
};

#define k_fade_to_black_per_second 1.0f
#define k_clear_fade_per_second 3.0f
#define k_earliest_fade_clear_seconds 1.5f

void game_engine_record_final_scores();

// Advances multiplayer play for one tick, updating the round clock, map objects, players, game type and local views.
// Distributed clients leave teleporters, speed changes, survivor checks and the choice of round leaders to the host.
// @retail 0x15c150
void game_engine_tick_gameplay()
{
	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
	{
		// Advance the round clock and update objects placed on the map.
		game_engine_update_round_clock();
		game_event_sound_queue_update();
		game_engine_remove_abandoned_objects();
		game_engine_update_map_items(g_multiplayer_match_state->netgame_entries);
		voice_update_talking_ticks();
		if (g_current_game->simulation_mode != _simulation_distributed_client)
			teleporters_update();

		// Apply the shield rule and update each remaining player and marker.
		long player_count = 0;
		s_player_iterator iterator;
		iterator.data = g_player_records;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		while (player_iterator_next((long *)&iterator))
		{
			long index = iterator.datum_index;
			++player_count;
			// The pragmas keep the shield check as a separate call to match the original's code.
#pragma inline_depth(0)
			if (!game_engine_player_has_shields(index))
#pragma inline_depth()
			{
				s_player_datum *player = PLAYER_DATUM_AT(index);
				if (player->unit_index != NONE)
				{
					s_object_common_datum *unit = OBJECT_DATUM_AT(player->unit_index);
					unit->shield_vitality = 0.0f;
				}
			}
			game_engine_update_player_camouflage(index);
			game_engine_update_player_timers(index);
			player_name_update_target_fade(index);
			g_game_engine_table[g_multiplayer_match_state->engine_index]->update_player(index);
			player_marker_update(index);
		}
		s_multiplayer_match_state *globals = g_multiplayer_match_state;

		// With more than eight players, the next cleanup removes bodies and debris sooner.
		globals->cleanup_population = player_count > k_small_match_player_limit;
		if (player_count > k_small_match_player_limit)
			globals->match_size_flags |= (long)k_large_match_flag;
		else
			globals->match_size_flags_low &= ~(long)k_large_match_flag;
		if (game_engine_is_team_game())
		{
			for (long team = 0; team < k_variant_team_limit; ++team)
			{
				if (game_engine_team_has_players(team))
					game_engine_count_team_time_alive(team);
			}
		}

		// Run the game type on every machine. Distributed clients leave the result to the host.
		g_game_engine_table[globals->engine_index]->update();
		if (g_current_game->simulation_mode != _simulation_distributed_client)
		{
			game_engine_update_player_speeds();
			game_engine_check_round_survivors();
			game_engine_refresh_round_leaders();
		}
		game_engine_update_status_messages();
		game_engine_refresh_connection_statistics();
		game_engine_update_respawn_holds();

		// Track how long play has been inactive on this machine.
		globals = g_multiplayer_match_state;
		if (g_game_engine_table[globals->engine_index] && globals->round_state == _match_round_active &&
			(g_current_game->simulation_mode == _simulation_distributed_client ||
			globals->requested_round_state == _match_round_active))
			globals->inactive_ticks = 0;
		else
			++globals->inactive_ticks;

		// Fade each view after prolonged inactivity. Also fade it when a player still in play
		// has no unit and the respawn countdown has reached zero or less.
		for (long local = first_user_with_a_player(); local != NONE; local = local_player_next_inline(local))
		{
			long index = player_get_index(local);
			if (index != NONE)
			{
				s_player_datum *player = PLAYER_DATUM_AT(index);
				// The view fades to black in one second and clears in a third of a second.
				real *fade = &globals->local_fades[local];
				if (globals->inactive_ticks > g_game_time_globals->ticks_per_second * k_inactive_fade_delay_seconds)
				{
					real next_fade = *fade + k_fade_to_black_per_second / (real)g_game_time_globals->ticks_per_second;
					*fade = next_fade < 1.0f ? next_fade : 1.0f;
				}
				else if (player->unit_index == NONE && player->respawn_seconds <= 0 && game_engine_player_is_in_play(index))
				{
					real next_fade = *fade + k_fade_to_black_per_second / (real)g_game_time_globals->ticks_per_second;
					*fade = next_fade < 1.0f ? next_fade : 1.0f;
				}
				else
				{
					// Clear the fade once the player has a unit and the view no longer waits for geometry.
					// For a player without a unit who is out of play, clear it once the round is more than a second old.
					// No view clears in the first 1.5 seconds of game time.
					if ((!(globals->geometry_wait_flags & (1 << local)) && player->unit_index != NONE) ||
						(player->unit_index == NONE && !game_engine_player_is_in_play(index) &&
						(g_game_time_globals->game_time - globals->round_start_time < 0 ? 0 :
						g_game_time_globals->game_time - globals->round_start_time) >
						g_game_time_globals->ticks_per_second))
					{
						if (game_time_clock_tick_count() > real_to_long((real)g_game_time_globals->ticks_per_second *
							k_earliest_fade_clear_seconds))
						{
							real next_fade = *fade - k_clear_fade_per_second / (real)g_game_time_globals->ticks_per_second;
							*fade = next_fade < 0.0f ? 0.0f : next_fade;
						}
					}
				}
			}
		}
	}
}

// Sets the start of the round and gives back the same match state.
PRIVATE __forceinline s_multiplayer_match_state *transition_start_time_set(s_multiplayer_match_state *globals, long time)
{
	globals->round_start_time = time;
	return globals;
}

// Applies the requested round state and sets up the wait for results, the next round or the start of play.
// The game type sees the request before the current state changes.
// The match's score table (statborg) is invalid between rounds. While it is invalid,
// game_engine_score_unit_death counts neither kills nor deaths.
// @retail 0x15c550
void game_engine_apply_round_state()
{
	s_multiplayer_match_state *globals = g_multiplayer_match_state;
	long requested = globals->requested_round_state;
	if (requested != globals->round_state)
	{
		switch (requested)
		{
		case _match_round_waiting:
			++globals->current_round_index;
			game_engine_globals_mark_changed(k_match_update_round_number);
			globals->round_transition_ticks = g_game_time_globals->ticks_per_second;
			break;
		case _match_round_ended:
			if (game_engine_get_statborg())
				game_engine_get_statborg()->valid = false;
			if (g_current_game->simulation_mode != _simulation_distributed_client && g_game_results.enabled)
				g_game_results.locked = true;
			globals->round_transition_ticks = g_game_time_globals->ticks_per_second * k_round_results_seconds;
			break;
		case _match_round_active:
			game_engine_prepare_round();
			if (game_engine_get_statborg())
				game_engine_get_statborg()->valid = true;
			globals = transition_start_time_set(g_multiplayer_match_state, g_game_time_globals->game_time);
			if (g_current_game->simulation_mode != _simulation_distributed_client)
			{
				// Replicate each player's new life count and mark the first spawn of the round.
				s_current_game *options = g_current_game;
				s_player_iterator iterator;
				iterator.data = g_player_records;
				iterator.index = NONE;
				iterator.datum_index = NONE;
				while (player_iterator_next((long *)&iterator))
				{
					long slot = iterator.datum_index & k_record_pool_index_mask;
					long lives = options->lives_per_round;
					// Unlimited lives use zero in the variant and NONE for players.
					iterator.player->remaining_life_count = (short)(lives ? lives : NONE);
					if (g_game_engine_table[globals->engine_index])
					{
						long entity = globals->player_entity_indices[(short)slot];
						if (entity != NONE)
							simulation_entity_mark_changed(entity, k_player_update_lives_flag);
					}
					iterator.player->flags_word |= (long)k_player_initial_spawn_flag;
				}
			}
			break;
		}

		// Let the game type see the request before publishing the new state.
		g_game_engine_table[globals->engine_index]->on_round_state_changed(globals->requested_round_state);
		globals = g_multiplayer_match_state;
		globals->round_state = (short)globals->requested_round_state;
		if (g_game_engine_table[globals->engine_index] && globals->globals_entity_index != NONE)
			simulation_entity_mark_changed(globals->globals_entity_index, k_match_update_round_state);
	}
}

// Counts down to the next round or ends the game at the round limit on the host.
// Once the finish countdown starts, the host adds the last round's scores to the match totals
// and sends the game over event once.
// @retail 0x15ca10
void game_engine_update_round_transitions()
{
	s_multiplayer_match_state *globals = g_multiplayer_match_state;
	if (g_game_engine_table[globals->engine_index] && g_current_game->simulation_mode != _simulation_distributed_client)
	{
		if (!g_current_game->finish_countdown_started)
		{
			// A finished round leads to a wait before the next round starts.
			switch (globals->round_state)
			{
			case _match_round_waiting:
				if (--globals->round_transition_ticks <= 0)
				{
					game_engine_request_round_state(_match_round_active);
					// Only s_game_engine_globals, the rules' view of the match state, has the flags as a field.
					((s_game_engine_globals *)globals)->flags |= k_scores_changed;
				}
				break;
			case _match_round_ended:
				if (--globals->round_transition_ticks <= 0)
				{
					if ((short)globals->current_round_index < k_last_round_index)
						game_engine_request_round_state(_match_round_waiting);
					else
						game_engine_finish_game();
				}
				break;
			}
			game_engine_apply_round_state();
		}
		else if (!globals->has_finished)
		{
			// Settle any active round before banking the scores.
			globals->has_finished = true;
			game_engine_globals_mark_changed(k_match_update_game_finished);
			if (globals->round_state == _match_round_active)
			{
				if (globals->requested_round_state == _match_round_active)
				{
					game_engine_win_round(game_engine_get_sole_leader(false), false);
					globals = g_multiplayer_match_state;
				}
				if (globals->requested_round_state != _match_round_active)
					game_engine_apply_round_state();
			}

			// Send the game over event once, even when results recording is off.
			game_engine_bank_round_scores();
			s_event event;
			game_engine_event_initialize_inline(&event, _game_event_group_general, _match_event_game_over);
			game_engine_event_send(&event);
			if (g_game_results.enabled && !g_game_results.final)
			{
				// Unlock the results just long enough to write standings and the end time.
				if (game_engine_get_statborg())
					game_engine_get_statborg()->valid = false;
				g_game_results.locked = false;
				game_engine_record_final_scores();
				game_results_set_end_time();
				g_game_results.locked = true;
				game_results_finish();
			}
		}
	}
}

// Returns the match's score table or NULL if no game engine is active.
// s_game_engine_globals, the rules' view of the match state, has the full table as its field statborg, so a cast
// reaches it without another lookup. In s_multiplayer_match_state the same bytes are score_view, which names only
// the round scores.
PRIVATE __forceinline s_statborg *transition_statistics(s_multiplayer_match_state *globals)
{
	s_statborg *result = NULL;
	if (g_game_engine_table[globals->engine_index])
		result = &((s_game_engine_globals *)globals)->statborg;
	return result;
}

// Records final player and team scores, standings, completions and wins.
// A rank is twice the number of competitors ahead, plus one for a tie. Half of it is the standing, zero for first
// place and the same for all who tie. Once the finish countdown starts, use_totals ranks by the whole game
// (_rank_whole_game). That ranking adds the last round's score to totals that already include it. The scores
// recorded here are the totals alone.
// Players who left keep their scores but get no credit for completion or a win.
// A tie for first counts as a win unless everyone ties. A lone free-for-all player counts as a winner.
// @retail 0x15c6f0
void game_engine_record_final_scores()
{
	s_multiplayer_match_state *globals = g_multiplayer_match_state;
	if (game_engine_is_team_variant())
	{
		// Track the teams already scored while visiting players in slot order.
		bool all_tied = game_engine_teams_are_all_tied();
		dword recorded_teams = 0;
		for (long slot = 0; slot < k_results_slot_count; ++slot)
		{
			globals = g_multiplayer_match_state;
			if (slot != NONE && slot >= 0 && slot < g_player_records->high_water_index)
			{
				s_player_datum *player = (s_player_datum *)(g_player_records->data + slot * g_player_records->size);
				short salt = player->identifier;
				char team = player->team;
				if (salt && team != NONE)
				{
					// Departed players still get a score and standing.
					long player_index = (salt << k_record_pool_salt_shift) | slot;
					s_statborg *statistics = transition_statistics(globals);
					short score = statistics->players[player_index & k_record_pool_index_mask].total_score;
					bool use_totals = g_current_game->finish_countdown_started;
					long standing = game_engine_get_player_rank(player_index, NONE, use_totals != 0) / 2;
					game_results_set_player_score(slot, score, (short)standing);
					if (!(player->flags & k_player_has_left_flag))
					{
						long player_team = player->team;
						if (player_team != NONE)
						{
							game_results_set_statistic(slot, player_team, _game_statistic_games_completed, 1);
							if (!all_tied && game_engine_rank_team(player_team) == 0)
								game_results_set_statistic(slot, player->team, _game_statistic_games_won, 1);
						}
					}
					// Record each team's score only once, at its first player.
					if (player->team != NONE && !((word)recorded_teams & (1 << player->team)))
					{
						// Score and rank use a pointer to the player's team field to match the original's code.
						char const *team_index = &player->team;
						globals = g_multiplayer_match_state;
						statistics = transition_statistics(globals);
						score = statistics->teams[*team_index].total_score;
						use_totals = g_current_game->finish_countdown_started;
						standing = game_engine_get_team_rank(*team_index, use_totals != 0) / 2;
						game_results_set_team_score(*team_index, score, (char)standing);
						recorded_teams |= 1 << *team_index;
					}
				}
			}
		}
	}
	else
	{
		// In free-for-all play only the individual scores count.
		bool all_tied = game_engine_players_are_all_tied();
		for (long slot = 0; slot < k_results_slot_count; ++slot)
		{
			globals = g_multiplayer_match_state;
			if (slot != NONE && slot >= 0 && slot < g_player_records->high_water_index)
			{
				s_player_datum *player = (s_player_datum *)(g_player_records->data + slot * g_player_records->size);
				short salt = player->identifier;
				if (salt && player->team != NONE)
				{
					long player_index = (salt << k_record_pool_salt_shift) | slot;
					s_statborg *statistics = transition_statistics(globals);
					short score = statistics->players[player_index & k_record_pool_index_mask].total_score;
					bool use_totals = g_current_game->finish_countdown_started;
					long standing = game_engine_get_player_rank(player_index, NONE, use_totals != 0) / 2;
					game_results_set_player_score(slot, score, (short)standing);
					if (!(player->flags & k_player_has_left_flag))
					{
						// Every remaining player with a team completes the game. A tie among all players gives no wins.
						game_results_set_statistic(slot, NONE, _game_statistic_games_completed, 1);
						if (!all_tied)
						{
							bool use_totals = g_current_game->finish_countdown_started;
							if (game_engine_get_player_rank(player_index, NONE, use_totals != 0) / 2 == 0)
								game_results_set_statistic(slot, NONE, _game_statistic_games_won, 1);
						}
					}
				}
			}
		}
	}
}
