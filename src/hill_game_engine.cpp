// @flags /O2 /arch:SSE /Gr
/* King of the Hill tracks who stands inside the active hill and keeps a timer for each player.
   The marker shows control on the HUD and the ring outlines the scoring area.
   The host announces changes of control and tries to move the hill when the variant's timer expires.
   Start at c_hill_game_engine::update, at the end. The polygon and scoring rules are in hill_and_territories.cpp. */

#include <string.h>
#include "base_definitions.h"
#include "globals.h"
#include "game_loop.h"
#include "layout_checks.h"
#include "player_datum.h"
#include "multiplayer_mode_classes.h"
#include "game_engine_events.h"
#include "game_engine_interface.h"
#include "hill_polygon_and_scoring.h"
#include "hud_marker.h"
#include "game_engine_event_responses.h"
#include "player_queries.h"
#include "game_engine_state_queries.h"
#include "simulation_event_senders.h"

enum
{
	k_hill_count = 8,
	k_initial_hill_index = 0,
	k_hill_last_marker_type = 18,
	_hill_event_opening = 0,
	_hill_event_controlled = 1,
	_hill_event_contested = 2,
	_hill_event_moved = 4,
	_hill_event_team_controlled = 5,
	_hill_event_team_contested = 6
};

// The whole King of the Hill state: the outline, the team timers, the hill in use, the time until it moves,
// the players inside and the colors. It is the same record as s_hill_state in hill_and_territories.cpp.
// This view keeps the occupant bits unsigned. Each bit stands for one player slot.
struct s_hill_state_unsigned_view
{
	s_hill_polygon polygon;
	long team_timers[k_variant_team_limit];
	long hill_index;
	long time_to_move;  // Ticks until the hill moves.
	word occupant_mask;
	byte unknown1aa[2];
	color3f colors[k_hill_color_count];
};
CHECK_SIZE(s_hill_state_unsigned_view, 0x1dc);
CHECK_OFFSET(s_hill_state_unsigned_view, hill_index, 0x1a0);
CHECK_OFFSET(s_hill_state_unsigned_view, time_to_move, 0x1a4);
CHECK_OFFSET(s_hill_state_unsigned_view, occupant_mask, 0x1a8);

// The hills that have a marker on this map, each listed once.
short g_hill_available_count;
short g_hill_available_indices[k_hill_count];

c_hill_game_engine g_hill_engine;
c_game_engine *g_game_engine_hill = &g_hill_engine;

// Chooses a hill other than the excluded hill, or returns NONE if there is no other hill.
// The search starts at a random slot and wraps around the list once.
// @retail 0x2bd0b0
long hill_choose_next(long excluded_hill)
{
	dword *seed = &g_random_seeds->deterministic_seed;
	long result = NONE;

	// Unlike a call to random_index, this reads the hill count after advancing the seed.
	*seed = *seed * k_random_multiplier + k_random_increment;
	short first_slot = (short)(((*seed >> (long)k_random_result_shift) * g_hill_available_count)
		>> (long)k_random_result_shift);

	for (short offset = 0; offset < g_hill_available_count; offset++)
	{
		short slot = (short)((first_slot + offset) % g_hill_available_count);

		if (excluded_hill != g_hill_available_indices[slot])
		{
			result = g_hill_available_indices[slot];
			break;
		}
	}
	return result;
}

// Clears the hill state and lists the hills that the map has, each once, in the order of their first markers.
// Always returns true, even if the map has no hill.
// @retail 0x2bd140
bool c_hill_game_engine::initialize_for_map()
{
	s_loaded_scenario *scenario = g_scenario;
	byte *state = (byte *)&g_multiplayer_match_state->game_type_state;

	g_hill_game_state = (s_hill_state *)state;
	memset(state, 0, sizeof(s_hill_state_unsigned_view));
	g_hill_available_count = 0;

	for (short marker = 0; marker < scenario->marker_count; marker++)
	{
		s_marker_entry const *const entry = &scenario->marker_entries[marker];
		/* The extra indirection matches the original's code. */
		s_marker_entry const *const *entry_reference = &entry;
		short type = (*entry_reference)->marker_type;

		if (type >= k_hill_first_marker_type && type <= k_hill_last_marker_type)
		{
			bool found = false;

			for (short slot = 0; slot < g_hill_available_count; slot++)
			{
				if (g_hill_available_indices[slot] == type - k_hill_first_marker_type)
				{
					found = true;
					break;
				}
			}
			if (!found)
				g_hill_available_indices[g_hill_available_count++] = type - k_hill_first_marker_type;
		}
	}
	hill_reset_colors();
	return true;
}

// Puts the first hill in use, sets the timer for its first move and always returns true.
// The outline can still be invalid. The variant gives the move interval in seconds.
// Zero keeps the hill in place.
// @retail 0x2bd200
bool c_hill_game_engine::prepare_round()
{
	s_hill_state_unsigned_view *state = (s_hill_state_unsigned_view *)g_hill_game_state;

	state->hill_index = k_initial_hill_index;
	state->time_to_move = g_current_game->hill_move_seconds * g_game_time_globals->ticks_per_second;
	state->polygon.hill_set(k_initial_hill_index);
	return true;
}

// Sends the opening announcement only to the player whose machine just became ready.
// @retail 0x2bd260
void c_hill_game_engine::on_player_ready(long player_index)
{
	s_event event;

	game_engine_event_initialize_inline(&event, _game_event_group_king_of_the_hill, _hill_event_opening);
	event.recipient_player_index = player_index;
	game_engine_event_send_inline(&event);
}

// Returns whether the engine considers the teams enemies, or false without an active engine.
static inline bool hill_teams_are_hostile(short team, short other_team)
{
	bool result = false;
	c_game_engine_interface *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];

	if (engine)
	{
		result = engine->teams_are_hostile(team, other_team);
	}
	return result;
}

/* Draws the hill marker for this view. A local player with a unit also sees markers for nonhostile players. */
// @retail 0x2bd820
void c_hill_game_engine::draw_player_hud(long local_user_index)
{
	long player_index = NONE;

	if (local_user_index != NONE)
	{
		player_index = g_local_player_assignments->players_by_user[local_user_index];
	}
	hill_marker(local_user_index, &((s_hill_state_unsigned_view *)g_hill_game_state)->polygon);
	if (player_index != NONE)
	{
		s_player_datum *player = PLAYER_DATUM_AT(player_index);

		if (player->unit_index != NONE)
		{
			s_player_iterator iterator;

			iterator.data = g_player_records;
			iterator.index = NONE;
			iterator.datum_index = NONE;
			while (player_iterator_next((long *)&iterator))
			{
				long other_player_index = iterator.datum_index;

				if (other_player_index != player_index &&
					!hill_teams_are_hostile(iterator.player->team, player->team))
				{
					s_hud_marker hud_marker;

					if (player_marker_build(other_player_index, &hud_marker))
					{
						hud_marker_draw(&hud_marker);
					}
				}
			}
		}
	}
}

// Increments the player's timer inside the hill and resets it outside the hill or during the finish countdown.
// Distributed clients keep the timer at zero and use the host's occupant mask.
// @retail 0x2bd2c0
void c_hill_game_engine::update_player(long player_index)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);

	if (player->unit_index != NONE &&
		!g_current_game->finish_countdown_started &&
		g_current_game->simulation_mode != _simulation_distributed_client &&
		hill_has_player_in_bounds(player_index, &((s_hill_state_unsigned_view *)g_hill_game_state)->polygon))
	{
		player->ticks_in_hill++;
	}
	else
	{
		player->ticks_in_hill = 0;
	}
}

// Return a mask of the teams represented by the selected players.
// Each input bit selects a player slot. Occupants on the same team share one output bit.
// @retail 0x2bd330
long hill_get_team_mask(word player_mask)
{
	s_record_pool *players = g_player_records;
	long team_mask = 0;

	for (long slot = 0; slot < k_variant_player_limit; slot++)
	{
		if (player_mask & (1 << slot))
		{
			// Keep the pool checks inline so the team test follows the identifier check directly.
			if (slot != NONE && slot >= 0 && slot < players->high_water_index)
			{
				s_player_datum *player = (s_player_datum *)(players->data + players->size * slot);

				if (player->identifier != 0 && player->team != NONE)
					team_mask |= 1 << player->team;
			}
		}
	}
	return team_mask;
}

// Announces sole control of the hill or a change from sole control to a contested hill.
// An empty hill or a change of players on the same teams needs no announcement.
// @retail 0x2bd460
void hill_announce_control_change(long before_players, long after_players)
{
	word before_teams = (word)hill_get_team_mask((word)before_players);
	word after_teams = (word)hill_get_team_mask((word)after_players);

	if (before_teams != after_teams && after_teams)
	{
		// A single set bit means sole control. Credit the first occupant on that team.
		if (!((after_teams - 1) & after_teams))
		{
			s_player_iterator iterator;
			long player_index = NONE;
			s_event event;

			iterator.data = g_player_records;
			iterator.index = NONE;
			iterator.datum_index = NONE;
			while (player_iterator_next_with_unit((long *)&iterator))
			{
				if (iterator.player->ticks_in_hill && iterator.player->team != NONE &&
					(after_teams & (1 << iterator.player->team)))
				{
					player_index = iterator.datum_index;
					break;
				}
			}

			game_engine_event_initialize_inline(
				&event, _game_event_group_king_of_the_hill,
				game_engine_is_team_game() ? _hill_event_team_controlled : _hill_event_controlled);
			if (player_index != NONE)
			{
				event.cause_player_index = player_index;
				event.cause_team = PLAYER_DATUM_AT(player_index)->team;
			}
			game_engine_event_send_inline(&event);
		}

		// Announce a contest only when a single team previously held the hill.
		if (((after_teams - 1) & after_teams) && before_teams && !((before_teams - 1) & before_teams))
		{
			word changed_teams = before_teams ^ after_teams;

			// Looking among current occupants rules out teams that just left.
			if (changed_teams)
			{
				s_player_iterator iterator;
				long player_index = NONE;
				s_event event;

				iterator.data = g_player_records;
				iterator.index = NONE;
				iterator.datum_index = NONE;
				while (player_iterator_next_with_unit((long *)&iterator))
				{
					if (iterator.player->ticks_in_hill && iterator.player->team != NONE &&
						(changed_teams & (1 << iterator.player->team)))
					{
						player_index = iterator.datum_index;
						break;
					}
				}

				game_engine_event_initialize_inline(
					&event, _game_event_group_king_of_the_hill,
					game_engine_is_team_game() ? _hill_event_team_contested : _hill_event_contested);
				if (player_index != NONE)
				{
					game_engine_event_set_cause_player(player_index, &event);
				}
				game_engine_event_send(&event);
			}
		}
	}
}

// Queues the hill ring for drawing if the stored outline has at least two pairs
// of markers and no unpaired marker.
// @retail 0x2bd240
void c_hill_game_engine::draw_objective_markers(long player_index)
{
	long count = ((s_hill_state_unsigned_view *)g_hill_game_state)->polygon.count;

	if (count >= k_hill_minimum_markers && !(count & 1))
		hill_queue_ring(&((s_hill_state_unsigned_view *)g_hill_game_state)->polygon);
}

// Update hill control and scoring on the host. Try to move the hill when the variant's timer expires.
// If no other hill is available, restart the timer and request an update without moving the hill.
// @retail 0x2bd680
void c_hill_game_engine::update()
{
	if (!g_current_game->finish_countdown_started &&
		g_current_game->simulation_mode != _simulation_distributed_client)
	{
		// A player counts as inside from the first tick on the hill.
		s_player_iterator iterator;
		word occupants = 0;

		iterator.data = g_player_records;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		while (player_iterator_next_with_unit((long *)&iterator))
		{
			// The low byte of a player index is the player's slot.
			if (iterator.player->ticks_in_hill)
				occupants |= 1 << (byte)iterator.datum_index;
		}

		// For both the HUD marker and the ring, hill_color considers only players
		// in this mask who have a unit.
		word previous = ((s_hill_state_unsigned_view *)g_hill_game_state)->occupant_mask;
		if (occupants != previous)
		{
			hill_announce_control_change(previous, occupants);
			((s_hill_state_unsigned_view *)g_hill_game_state)->occupant_mask = occupants;
			game_engine_globals_mark_changed(k_hill_occupants_update_flag);
		}

		// The last tick before a move still counts toward the old hill.
		hill_update_scores();
		// Zero keeps the hill in place.
		if (g_current_game->hill_move_seconds)
		{
			s_hill_state_unsigned_view *state = (s_hill_state_unsigned_view *)g_hill_game_state;

			if (--state->time_to_move <= 0)
			{
				/* The timer write precedes the hill index read to match the original's code. */
				*(volatile long *)&state->time_to_move =
					g_current_game->hill_move_seconds * g_game_time_globals->ticks_per_second;
				long next_hill = hill_choose_next(*(volatile long *)&state->hill_index);

				if (next_hill == NONE)
					goto mark_hill_changed;

				// Choose hills until the stored outline is valid. hill_set leaves the old count in place for a hill
				// with fewer than four outline markers, so such a hill can still pass this test.
				for (;;)
				{
					state->polygon.hill_set(next_hill);
					long count = state->polygon.count;

					if (count >= k_hill_minimum_markers && !(count & 1))
						break;
					next_hill = hill_choose_next(state->hill_index);
					if (next_hill == NONE)
						goto mark_hill_changed;
				}

				if (state->hill_index != next_hill)
				{
					s_event event;

					game_engine_event_initialize_inline(
						&event, _game_event_group_king_of_the_hill, _hill_event_moved);
					game_engine_event_send(&event);
					((s_hill_state_unsigned_view *)g_hill_game_state)->hill_index = next_hill;
				}

			mark_hill_changed:
				// Request an update even when there was no move to announce.
				game_engine_globals_mark_changed(k_hill_index_update_flag);
			}
		}
	}
}
