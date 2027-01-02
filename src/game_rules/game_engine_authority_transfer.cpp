// @flags /O2 /arch:SSE /Gr
/* Restores a multiplayer match when this machine takes charge. It rebuilds the simulation entities
   and timers needed to continue the round and checks for a winner. An entity here is a record the host
   shares with clients for the match, a player slot or the scores.
   When a saved network game becomes local, game_engine_clear_simulation_entities clears the match's
   references to the old simulation entities. */

#include "base_definitions.h"
#include "globals.h"
#include "game_engine_shared_rules.h"
#include "simulation_view_records.h"
#include "simulation_entity_identifier.h"
#include "simulation_types.h"
#include "game_loop.h"
#include "game_engine_authority_transfer.h"
#include "simulation_objects.h"
#include "player_queries.h"

enum { k_minimum_elapsed_seconds = 1 };

CHECK_OFFSET(c_simulation_world_state, role, 8);

// Returns the simulation world that holds this machine's role and the entity database.
static inline c_simulation_world_state *simulation_world_view_get(void)
{
	return (c_simulation_world_state *)g_simulation_shared_game;
}

// Returns true if this machine is the host or a client in a distributed simulation, in which the host sends
// changes of single entities. The role comes from the simulation world. World roles and game simulation modes
// number the client and authority in opposite orders.
static inline bool simulation_world_is_distributed(void)
{
	long role = simulation_world_view_get()->role;

	return role == _world_distributed_authority || role == _world_distributed_client;
}

// Returns true if this machine controls the simulation.
static inline bool simulation_world_has_local_authority(void)
{
	long role = simulation_world_view_get()->role;

	return role != _world_synchronous_client && role != _world_distributed_client;
}

/* Stores the identifier of a new entity and fills in its state from the game. */
static inline void simulation_entity_activate(c_simulation_entity_database *table, long *identifier_reference, long identifier)
{
	*identifier_reference = identifier;
	table->capture_from_game(identifier);
}

/* Creates an entity without an associated object. Returns NONE unless this machine is the distributed
   authority and the allocation succeeds. */
static inline long simulation_entity_create(c_simulation_world_state *world, long entity_type)
{
	long identifier = NONE;

	if (simulation_world_is_distributed() && simulation_world_has_local_authority())
	{
		c_simulation_entity_database *table = &world->distribution->entity_store;

		identifier = entity_table_new_entity(table, entity_type);
		if (identifier != NONE)
		{
			table->entries[identifier & k_entity_index_mask].object_index = NONE;
		}
	}
	return identifier;
}

// Returns true if a game engine is active and both the current and requested round states are active.
// A distributed client checks only the current round state.
static inline bool game_engine_round_in_progress(void)
{
	return game_engine_get() && game_engine_multiplayer_state()->round_state == _match_round_active &&
		(g_current_game->simulation_mode == _simulation_distributed_client ||
			game_engine_multiplayer_state()->requested_round_state == _match_round_active);
}

// Returns true if a game engine is active and the match is played with teams.
static inline bool engine_has_teams(void)
{
	bool result = false;

	if (game_engine_get())
	{
		// Keep the separate copy of the team rule for the original compiler.
		bool teams;

		result = TEST_FIELD_BIT(g_current_game->variant_flags.teams_enabled);
		teams = result;
	}
	return result;
}

// Returns true if the match is played with teams and this one still has players in it.
static inline bool engine_team_is_playing(long team)
{
	bool result = false;

	if (engine_has_teams() && team >= 0 && team < k_variant_team_limit)
	{
		result = (game_engine_multiplayer_state()->playing_teams & (1 << team)) != 0;
	}
	return result;
}

// Restores the match when a distributed client takes over, either as host or on loading the game locally.
// Uses the current game engine regardless of the argument.
// @retail 0x162060
void __stdcall game_engine_on_authority_change(void *engine)
{
	long slot_index;

	// Reconnect map items, refresh teams, adjust player speeds and let the game type repair its own state.
	// Then try to create the match's entity if it is missing.
	game_engine_rebind_map_items(game_engine_multiplayer_state()->netgame_entries);
	game_engine_refresh_teams();
	game_engine_update_player_speeds();
	game_engine_get()->on_authority_transfer();
	if (!game_engine_get() || game_engine_multiplayer_state()->globals_entity_index == NONE)
	{
		game_engine_globals_create_entity();
	}

	// Rebuild missing player entities even for slots without a current player.
	for (slot_index = 0; slot_index < k_variant_player_limit; slot_index++)
	{
		if (!game_engine_get() || game_engine_multiplayer_state()->player_entity_indices[(short)slot_index] == NONE)
		{
			c_simulation_world_state *world = simulation_world_view_get();
			long identifier = simulation_entity_create(world, _simulation_entity_game_engine_player);

			if (identifier != NONE)
			{
				simulation_entity_activate(&world->distribution->entity_store,
					&game_engine_multiplayer_state()->player_entity_indices[(short)slot_index], identifier);
			}
		}
	}

	// All players and teams share one score entity, the statborg.
	if (!game_engine_get() || game_engine_multiplayer_state()->statborg_entity_index == NONE)
	{
		long identifier = simulation_entity_create(simulation_world_view_get(), _simulation_entity_statborg);

		if (identifier != NONE)
		{
			simulation_entity_activate(&simulation_world_view_get()->distribution->entity_store,
				&game_engine_multiplayer_state()->statborg_entity_index, identifier);
		}
	}

	if (game_engine_round_in_progress() && g_current_game->round_time_limit)
	{
		// Recover the starting tick from the remaining seconds on the countdown.
		long elapsed_seconds = g_current_game->round_time_limit - game_engine_multiplayer_state()->round_time;

		if (elapsed_seconds < k_minimum_elapsed_seconds)
		{
			elapsed_seconds = k_minimum_elapsed_seconds;
		}
		game_engine_multiplayer_state()->round_start_time = g_game_time_globals->game_time -
			g_game_time_globals->ticks_per_second * elapsed_seconds;
	}

	// For players still in the match without a unit, turn the displayed seconds back into respawn ticks.
	// Give them at least one second even if the countdown shows zero.
	if (game_engine_round_in_progress())
	{
		// player_iterator_next takes the iterator as an array of longs.
		s_player_iterator iterator;

		iterator.data = g_player_records;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		while (player_iterator_next((long *)&iterator))
		{
			s_player_datum *player = iterator.player;

			if (player->unit_index == NONE)
			{
				player->respawn_ticks = g_game_time_globals->ticks_per_second >
					g_game_time_globals->ticks_per_second * player->respawn_seconds ?
					g_game_time_globals->ticks_per_second : g_game_time_globals->ticks_per_second * player->respawn_seconds;
			}
		}
	}

	// A team or player may have reached the winning score during the handover.
	if (game_engine_round_in_progress())
	{
		if (engine_has_teams())
		{
			long team;

			for (team = 0; team < k_variant_team_limit; team++)
			{
				if (engine_team_is_playing(team) && g_current_game->score_to_win &&
					statborg_get_team_score(team) >= g_current_game->score_to_win)
				{
					game_engine_win_round(team, false);
				}
			}
		}
		else
		{
			s_player_iterator iterator;

			iterator.data = g_player_records;
			iterator.index = NONE;
			iterator.datum_index = NONE;
			while (player_iterator_next((long *)&iterator))
			{
				long score_to_win = g_current_game->score_to_win;

				if (score_to_win)
				{
					long score = 0;
					// Read the player row here to preserve the original inlining. A missing score table gives zero.
					s_statborg *statborg = game_engine_statborg_inline();
					if (statborg)
						score = statborg->players[iterator.datum_index & k_player_slot_mask].round_score;

					if (score >= score_to_win)
					{
						game_engine_win_round(iterator.datum_index, false);
					}
				}
			}
		}
	}
}

// Forgets the simulation entities of the match, its statistics and its sixteen players. This happens when
// loading a saved copy turns a network game into a local one.
// @retail 0x162420
void game_engine_clear_simulation_entities(void)
{
	long i;

	g_multiplayer_match_state->globals_entity_index = NONE;
	g_multiplayer_match_state->statborg_entity_index = NONE;
	for (i = 0; i < k_variant_player_limit; i++)
	{
		g_multiplayer_match_state->player_entity_indices[i] = NONE;
	}
}
