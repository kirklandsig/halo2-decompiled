// @flags /O2 /arch:SSE /Gr
// Multiplayer rules run before physics each tick. After physics, the host applies round
// changes and records the final standings when the match ends.

#include "base_definitions.h"
#include "globals.h"
#include "input_record.h"
#include "engine_peer.h"
#include "game_engine_shared_rules.h"
#include "game_engine_events.h"
#include "slot_handler.h"

struct s_transition_player_iterator
{
	s_event_player *player;
	s_record_pool *data;
	long datum_index;
	long absolute_index;
};

void __stdcall game_engine_globals_mark_changed(dword mask);
void simulation_entity_mark_changed(long index, dword mask);
bool player_iterator_next(long *iterator);
void game_engine_prepare_round();
long game_engine_get_sole_leader(bool teams);
void game_engine_win_round(long player_or_team, bool value);
void game_engine_request_round_state(long value);
void game_engine_finish_game();
void game_engine_bank_round_scores();
void game_engine_record_final_scores();
void game_results_set_end_time();
void game_results_finish();
void game_engine_event_send(s_event *event);
long game_engine_rank_team(long team);
bool game_engine_teams_are_all_tied();
bool game_engine_players_are_all_tied();
long game_engine_get_player_rank(long player_index, long value, long mode);
long game_engine_get_team_rank(long team, long mode);
void game_results_set_player_score(long index, long axis, short button);
void game_results_set_team_score(long index, long value, char button);
void game_results_set_statistic(long index, long team, long counter, long value);
void game_engine_update_round_clock();
void game_event_sound_queue_update();
void game_engine_remove_abandoned_objects();
void __stdcall game_engine_update_map_items(s_netgame_entry_state *entries);
void voice_update_talking_frames();
void teleporters_update();
bool game_engine_player_has_shields(long player_index);
bool game_engine_is_team_game();
long game_time_clock_tick_count(void);
long players_first_active_local_player(void);
long player_get_index(long local_player_index);
void game_engine_update_player_camouflage(long player_index);
void __stdcall game_engine_update_player_timers(long player_index);
void player_name_update_target_fade(long player_index);
void player_marker_update(long player_index);
bool game_engine_team_has_players(long team);
void game_engine_count_team_time_alive(long team);
void game_engine_update_player_speeds();
void game_engine_check_round_survivors();
void game_engine_refresh_round_leaders();
void game_engine_update_status_messages();
void game_engine_refresh_connection_statistics();
void game_engine_update_respawn_holds();
bool game_engine_player_is_in_play(long player_index);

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
				byte *player = g_player_records->data + (index & 0xffff) * 0x21c;
				if (*(long *)(player + 0x2c) != NONE)
				{
					byte *unit = *(byte **)(g_object_headers->data + (*(long *)(player + 0x2c) & 0xffff) * 12 + 8);
					*(real *)(unit + 0xf0) = 0.0f;
				}
			}
			game_engine_update_player_camouflage(index);
			game_engine_update_player_timers(index);
			player_name_update_target_fade(index);
			g_game_engine_table[g_multiplayer_match_state->engine_index]->p15(index);
			player_marker_update(index);
		}
		s_mp_globals *globals = g_multiplayer_match_state;
		// With more than eight players, the next cleanup removes bodies and debris sooner.
		*(long *)((byte *)globals + 0xc0c) = count > 8;
		if (count > 8) *(word *)((byte *)globals + 0xc10) |= 1;
		else *((byte *)globals + 0xc10) &= ~1;
		if (game_engine_is_team_game())
		{
			for (long team = 0; team < 8; ++team)
				if (game_engine_team_has_players(team)) game_engine_count_team_time_alive(team);
		}
		g_game_engine_table[globals->engine_index]->p18();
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
				byte *player = g_player_records->data + (index & 0xffff) * 0x21c;
				// The view fades to black in one second and clears in a third of a second.
				real *fade = (real *)((byte *)globals + 0xe4 + local * 4);
				if (*(short *)((byte *)globals + 0xfa) > g_game_time_globals->ticks_per_second * 4)
				{
					real value = *fade + 1.0f / (real)g_game_time_globals->ticks_per_second;
					*fade = value < 1.0f ? value : 1.0f;
				}
				else if (*(long *)(player + 0x2c) == NONE && *(long *)(player + 0x170) <= 0 && game_engine_player_is_in_play(index))
				{
					real value = *fade + 1.0f / (real)g_game_time_globals->ticks_per_second;
					*fade = value < 1.0f ? value : 1.0f;
				}
				else
				{
					if ((!(*((byte *)globals + 0xf4) & (1 << local)) && *(long *)(player + 0x2c) != NONE) ||
						(*(long *)(player + 0x2c) == NONE && !game_engine_player_is_in_play(index) &&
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

PRIVATE __forceinline s_mp_globals *transition_start_time_set(s_mp_globals *globals, long time)
{
	*(long *)((byte *)globals + 0x70) = time;
	return globals;
}

// State 2 holds the results for five seconds. State 3 advances the round number and waits one
// second before state 1 starts play. The game mode sees the request before the state changes.
// @retail 0x15c550
void game_engine_apply_round_state()
{
	s_mp_globals *globals = g_multiplayer_match_state;
	long requested = globals->requested_round_state;
	if (requested != globals->round_state)
	{
		switch (requested)
		{
		case 3:
			++globals->current_round;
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
		g_game_engine_table[globals->engine_index]->p36(globals->requested_round_state);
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
	s_mp_globals *globals = g_multiplayer_match_state;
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
					if ((short)globals->current_round < 31)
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

PRIVATE __forceinline byte *transition_statistics(s_mp_globals *globals)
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
	s_mp_globals *globals = g_multiplayer_match_state;
	if (game_engine_is_team_variant())
	{
		bool preserve = game_engine_teams_are_all_tied();
		dword teams = 0;
		for (long i = 0; i < 16; ++i)
		{
			globals = g_multiplayer_match_state;
			if (i != NONE && i >= 0 && i < g_player_records->high_water_index)
			{
				byte *player = g_player_records->data + i * g_player_records->size;
				short salt = *(short *)player;
				char team = *(char *)(player + 0xc0);
				if (salt && team != NONE)
				{
					long index = (salt << 16) | i;
					byte *statistics = transition_statistics(globals);
					short score = *(short *)(statistics + (index & 0xffff) * 0x1c + 6);
					bool flag = g_current_game_options->finish_countdown_started;
					long value = game_engine_get_player_rank(index, NONE, flag != 0) / 2;
					game_results_set_player_score(i, score, (short)value);
					if (!(player[2] & 2))
					{
						long player_team = *(char *)(player + 0xc0);
						if (player_team != NONE)
						{
							game_results_set_statistic(i, player_team, 3, 1);
							if (!preserve && game_engine_rank_team(player_team) == 0)
								game_results_set_statistic(i, *(char *)(player + 0xc0), 4, 1);
						}
					}
					// Record each team's score only once, at its first player.
					if (*(char *)(player + 0xc0) != NONE && !((word)teams & (1 << *(char *)(player + 0xc0))))
					{
						char const *team_byte = (char const *)(player + 0xc0);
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
		bool preserve = game_engine_players_are_all_tied();
		for (long i = 0; i < 16; ++i)
		{
			globals = g_multiplayer_match_state;
			if (i != NONE && i >= 0 && i < g_player_records->high_water_index)
			{
				byte *player = g_player_records->data + i * g_player_records->size;
				short salt = *(short *)player;
				if (salt && *(char *)(player + 0xc0) != NONE)
				{
					long index = (salt << 16) | i;
					byte *statistics = transition_statistics(globals);
					short score = *(short *)(statistics + (index & 0xffff) * 0x1c + 6);
					bool flag = g_current_game_options->finish_countdown_started;
					long value = game_engine_get_player_rank(index, NONE, flag != 0) / 2;
					game_results_set_player_score(i, score, (short)value);
					if (!(player[2] & 2))
					{
						game_results_set_statistic(i, NONE, 3, 1);
						if (!preserve)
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
