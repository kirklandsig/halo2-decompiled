// @flags /O2 /arch:SSE /Gr
// Multiplayer rules run before physics each tick. After physics, the host applies round
// changes and records the final standings when the match ends.

#include "base_definitions.h"
#include "player_datum.h"
#include "object_datum.h"
#include "globals.h"
#include "game_results_snapshot.h"
#include "engine_peer.h"
#include "game_engine_shared_rules.h"
#include "game_engine_events.h"
#include "slot_handler.h"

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
#include "game_engine_scoreboard.h"
#include "teleporters.h"
#include "game_time_and_random.h"
#include "player_lifecycle.h"
#include "local_player_lookup.h"
#include "game_engine_team_lookup.h"

struct s_transition_player_iterator
{
	s_event_player *player;
	s_record_pool *data;
	long datum_index;
	long absolute_index;
};

void game_engine_record_final_scores();

// Each machine updates player markers and local views. Clients in mode 4 leave teleporters,
// speed changes, survivor checks and the choice of round leaders to the host.
// @retail 0x15c150
void game_engine_tick_gameplay()
{
	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
	{
		game_engine_update_round_clock();
		game_event_sound_queue_update();
		game_engine_remove_abandoned_objects();
		game_engine_update_map_items((s_netgame_entry_state *)((byte *)g_multiplayer_match_state + 0x7dc));
		voice_update_talking_frames();
		if (g_current_game_options->mode != 4) teleporters_update();
		long count = 0;
		s_transition_player_iterator iterator;
		iterator.data = g_player_records;
		iterator.absolute_index = NONE;
		iterator.datum_index = NONE;
		while (player_iterator_next((long *)&iterator))
		{
			long index = iterator.datum_index;
			++count;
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
		*(long *)((byte *)globals + 0xc0c) = count > 8;
		if (count > 8) *(word *)((byte *)globals + 0xc10) |= 1;
		else *((byte *)globals + 0xc10) &= ~1;
		if (game_engine_is_team_game())
		{
			for (long team = 0; team < 8; ++team)
				if (game_engine_team_has_players(team)) game_engine_count_team_time_alive(team);
		}
		g_game_engine_table[globals->engine_index]->update();
		if (g_current_game_options->mode != 4)
		{
			game_engine_update_player_speeds();
			game_engine_check_round_survivors();
			game_engine_refresh_round_leaders();
		}
		game_engine_update_status_messages();
		game_engine_refresh_connection_statistics();
		game_engine_update_respawn_holds();
		globals = g_multiplayer_match_state;
		// After four seconds outside active play, every local view fades to black.
		if (g_game_engine_table[globals->engine_index] && globals->round_state == 1 &&
			(g_current_game_options->mode == 4 || globals->requested_round_state == 1))
			*(short *)((byte *)globals + 0xfa) = 0;
		else ++*(short *)((byte *)globals + 0xfa);
		for (long local = players_first_active_local_player(); local != NONE; local = local_player_next_inline(local))
		{
			long index = player_get_index(local);
			if (index != NONE)
			{
				s_player_datum *player = PLAYER_DATUM_AT(index);
				// The view fades to black in one second and clears in a third of a second.
				real *fade = (real *)((byte *)globals + 0xe4 + local * 4);
				if (*(short *)((byte *)globals + 0xfa) > g_game_time_globals->ticks_per_second * 4)
				{
					real value = *fade + 1.0f / (real)g_game_time_globals->ticks_per_second;
					*fade = value < 1.0f ? value : 1.0f;
				}
				else if (player->unit_index == NONE && player->respawn_seconds <= 0 && game_engine_player_is_in_play(index))
				{
					real value = *fade + 1.0f / (real)g_game_time_globals->ticks_per_second;
					*fade = value < 1.0f ? value : 1.0f;
				}
				else
				{
					if ((!(*((byte *)globals + 0xf4) & (1 << local)) && player->unit_index != NONE) ||
						(player->unit_index == NONE && !game_engine_player_is_in_play(index) &&
						(g_game_time_globals->game_time - *(long *)((byte *)globals + 0x70) < 0 ? 0 : g_game_time_globals->game_time - *(long *)((byte *)globals + 0x70)) > g_game_time_globals->ticks_per_second))
					{
						if (game_time_clock_tick_count() > real_to_long((real)g_game_time_globals->ticks_per_second * 1.5f))
						{
							real value = *fade - 3.0f / (real)g_game_time_globals->ticks_per_second;
							*fade = value < 0.0f ? 0.0f : value;
						}
					}
				}
			}
		}
	}
}

PRIVATE __forceinline s_multiplayer_match_state *transition_start_time_set(s_multiplayer_match_state *globals, long time)
{
	*(long *)((byte *)globals + 0x70) = time;
	return globals;
}

// State 2 holds the results for five seconds. State 3 advances the round number and waits one
// second before state 1 starts play. The game mode sees the request before the state changes.
// @retail 0x15c550
void game_engine_apply_round_state()
{
	s_multiplayer_match_state *globals = g_multiplayer_match_state;
	long requested = globals->requested_round_state;
	if (requested != globals->round_state)
	{
		switch (requested)
		{
		case 3:
			++globals->current_round_index;
			game_engine_globals_mark_changed(8);
			*(long *)((byte *)globals + 0xc00) = g_game_time_globals->ticks_per_second;
			break;
		case 2:
			if (game_engine_get_statborg())
				game_engine_get_statborg()->valid = false;
			if (g_current_game_options->mode != 4 && g_game_results.enabled)
				g_game_results.locked = true;
			*(long *)((byte *)globals + 0xc00) = g_game_time_globals->ticks_per_second * 5;
			break;
		case 1:
			game_engine_prepare_round();
			if (game_engine_get_statborg())
				game_engine_get_statborg()->valid = true;
			globals = transition_start_time_set(g_multiplayer_match_state, g_game_time_globals->game_time);
			if (g_current_game_options->mode != 4)
			{
				s_game_options_view *options = g_current_game_options;
				s_transition_player_iterator iterator;
				iterator.data = g_player_records;
				iterator.absolute_index = NONE;
				iterator.datum_index = NONE;
				while (player_iterator_next((long *)&iterator))
				{
					long index = iterator.datum_index & 0xffff;
					long lives = options->lives_per_round;
					// Unlimited lives use zero in the variant and NONE for players.
					iterator.player->lives = (short)(lives ? lives : NONE);
					if (g_game_engine_table[globals->engine_index])
					{
						long entity = globals->slots[(short)index];
						if (entity != NONE)
							simulation_entity_mark_changed(entity, 0x20);
					}
					// Flag 8 marks a player waiting for the first spawn of the round.
					iterator.player->flags |= 8;
				}
			}
			break;
		}
		g_game_engine_table[globals->engine_index]->on_round_state_changed(globals->requested_round_state);
		globals = g_multiplayer_match_state;
		globals->round_state = (short)globals->requested_round_state;
		if (g_game_engine_table[globals->engine_index] && globals->globals_entity_index != NONE)
			simulation_entity_mark_changed(globals->globals_entity_index, 2);
	}
}

// The host starts another round only if the current round index is below 31.
// Once the finish countdown starts, the host banks the last scores and sends the end event once.
// @retail 0x15ca10
void game_engine_update_round_transitions()
{
	s_multiplayer_match_state *globals = g_multiplayer_match_state;
	if (g_game_engine_table[globals->engine_index] && g_current_game_options->mode != 4)
	{
		if (!g_current_game_options->finish_countdown_started)
		{
			switch (globals->round_state)
			{
			case 3:
				if (--*(long *)((byte *)globals + 0xc00) <= 0)
				{
					game_engine_request_round_state(1);
					*(dword *)globals |= 0x20;
				}
				break;
			case 2:
				if (--*(long *)((byte *)globals + 0xc00) <= 0)
				{
					if ((short)globals->current_round_index < 31)
						game_engine_request_round_state(3);
					else
						game_engine_finish_game();
				}
				break;
			}
			game_engine_apply_round_state();
		}
		else if (!globals->has_finished)
		{
			globals->has_finished = true;
			game_engine_globals_mark_changed(4);
			if (globals->round_state == 1)
			{
				if (globals->requested_round_state == 1)
				{
					game_engine_win_round(game_engine_get_sole_leader(false), 0);
					globals = g_multiplayer_match_state;
				}
				if (globals->requested_round_state != 1)
					game_engine_apply_round_state();
			}
			game_engine_bank_round_scores();
			s_event event;
			game_engine_event_initialize_inline(&event, 0, 0x13);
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

PRIVATE __forceinline byte *transition_statistics(s_multiplayer_match_state *globals)
{
	byte *result = NULL;
	if (g_game_engine_table[globals->engine_index])
		result = (byte *)globals + 0x304;
	return result;
}

// Halving each rank drops its tie bit and leaves the number of players or teams ahead.
// Players who left keep their scores but get no credit for completion (3) or a win (4).
// A tie for first counts as a win unless everyone ties. A lone free-for-all player counts as a winner.
// @retail 0x15c6f0
void game_engine_record_final_scores()
{
	s_multiplayer_match_state *globals = g_multiplayer_match_state;
	if (game_engine_is_team_variant())
	{
		bool all_tied = game_engine_teams_are_all_tied();
		dword teams = 0;
		for (long i = 0; i < 16; ++i)
		{
			globals = g_multiplayer_match_state;
			if (i != NONE && i >= 0 && i < g_player_records->high_water_index)
			{
				s_player_datum *player = (s_player_datum *)(g_player_records->data + i * g_player_records->size);
				short salt = player->identifier;
				char team = player->team;
				if (salt && team != NONE)
				{
					long index = (salt << 16) | i;
					byte *statistics = transition_statistics(globals);
					short score = *(short *)(statistics + (index & 0xffff) * 0x1c + 6);
					bool flag = g_current_game_options->finish_countdown_started;
					long value = game_engine_get_player_rank(index, NONE, flag != 0) / 2;
					game_results_set_player_score(i, score, (short)value);
					if (!(player->flags & 2))
					{
						long player_team = player->team;
						if (player_team != NONE)
						{
							game_results_set_statistic(i, player_team, 3, 1);
							if (!all_tied && game_engine_rank_team(player_team) == 0)
								game_results_set_statistic(i, player->team, 4, 1);
						}
					}
					// Record each team's score only once, at its first player.
					if (player->team != NONE && !((word)teams & (1 << player->team)))
					{
						char const *team_byte = &player->team;
						globals = g_multiplayer_match_state;
						statistics = transition_statistics(globals);
						score = *(short *)(statistics + 0x1c6 + *team_byte * 0x12);
						flag = g_current_game_options->finish_countdown_started;
						value = game_engine_get_team_rank(*team_byte, flag != 0) / 2;
						game_results_set_team_score(*team_byte, score, (char)value);
						teams |= 1 << *team_byte;
					}
				}
			}
		}
	}
	else
	{
		bool all_tied = game_engine_players_are_all_tied();
		for (long i = 0; i < 16; ++i)
		{
			globals = g_multiplayer_match_state;
			if (i != NONE && i >= 0 && i < g_player_records->high_water_index)
			{
				s_player_datum *player = (s_player_datum *)(g_player_records->data + i * g_player_records->size);
				short salt = player->identifier;
				if (salt && player->team != NONE)
				{
					long index = (salt << 16) | i;
					byte *statistics = transition_statistics(globals);
					short score = *(short *)(statistics + (index & 0xffff) * 0x1c + 6);
					bool flag = g_current_game_options->finish_countdown_started;
					long value = game_engine_get_player_rank(index, NONE, flag != 0) / 2;
					game_results_set_player_score(i, score, (short)value);
					if (!(player->flags & 2))
					{
						game_results_set_statistic(i, NONE, 3, 1);
						if (!all_tied)
						{
							bool flag = g_current_game_options->finish_countdown_started;

							if (game_engine_get_player_rank(index, NONE, flag != 0) / 2 == 0)
								game_results_set_statistic(i, NONE, 4, 1);
						}
					}
				}
			}
		}
	}
}
