// @flags /O2 /arch:SSE /Gr
/* When this machine takes charge of a multiplayer match, it rebuilds the simulation entities and
   timers needed to continue the round and checks for a winner. */

#include "base_definitions.h"
#include "globals.h"
#include "engine_peer.h"
#include "game_engine_shared_rules.h"
#include "simulation_world_entities.h"

/* The new host uses the displayed respawn time in seconds to rebuild the countdown in ticks. */
struct s_player_respawn_clock_view
{
	byte unknown000[0x2c];
	long unit_index;
	byte unknown030[0x164 - 0x30];
	long respawn_ticks;
	byte unknown168[0x170 - 0x168];
	long respawn_seconds;
};

struct s_round_recovery_player_iterator
{
	s_player_respawn_clock_view *player;
	s_record_pool *data;
	long datum_index;
	long index;
};

/* The game options and the state of the match, with the fields that are used here. time_limit is the longest
   time a round may take, in seconds; 0 is no limit. round_start_time is a game time in ticks. */
struct s_round_time_limit_view
{
	byte unknown000[0x190];
	long time_limit;
};

struct s_round_start_time_view
{
	byte unknown00[0x70];
	long round_start_time;
};

/* The table of the simulation world's entities, the things that are sent to the other machines
   (simulation_entity_table.cpp). */
struct c_entry_table
{
	void capture_from_game(dword identifier);
};

long entity_table_new_entity(c_entry_table *table, long handler_index);
void game_engine_rebind_map_items(s_netgame_entry_state *entries);
void game_engine_refresh_teams(void);
void game_engine_update_player_speeds(void);
void game_engine_globals_create_entity(void);
long statborg_get_team_score(long team);
void game_engine_win_round(long team, bool a);
bool player_iterator_next(long *iterator);

static inline s_simulation_world_view *simulation_world_view_get(void)
{
	return (s_simulation_world_view *)g_simulation_shared_game;
}

static inline bool simulation_world_is_authority(void)
{
	long state = *(long *)((byte *)simulation_world_view_get() + 8);

	return state == 4 || state == 5;
}

static inline bool simulation_world_is_playing(void)
{
	long state = *(long *)((byte *)simulation_world_view_get() + 8);

	return state != 3 && state != 5;
}

/* Stores the identifier of a new entity and fills in its state from the game. */
static inline void simulation_entity_activate(c_entry_table *table, long *identifier_reference, long identifier)
{
	*identifier_reference = identifier;
	table->capture_from_game(identifier);
}

/* Creates an entity without an associated object. Returns NONE unless this machine is the playing
   authority and the allocation succeeds. */
static inline long simulation_entity_create(s_simulation_world_view *world, long type)
{
	long identifier = NONE;

	if (simulation_world_is_authority() && simulation_world_is_playing())
	{
		s_simulation_entity_table *table = &world->database->table;

		identifier = entity_table_new_entity((c_entry_table *)table, type);
		if (identifier != NONE)
		{
			table->entities[identifier & 0x3ff].object_index = NONE;
		}
	}
	return identifier;
}

static inline bool game_engine_round_in_progress(void)
{
	return game_engine_get() && game_engine_multiplayer_state()->round_state == 1 &&
		(g_current_game_options->mode == 4 || game_engine_multiplayer_state()->requested_round_state == 1);
}

static inline bool engine_has_teams(void)
{
	bool result = false;

	if (game_engine_get())
	{
		bool teams;

		result = (g_current_game_options->variant_flags.bit0 & 1) != 0;
		teams = result;
	}
	return result;
}

static inline bool engine_team_is_playing(long team)
{
	bool result = false;

	if (engine_has_teams() && team >= 0 && team < 8)
	{
		result = (game_engine_multiplayer_state()->playing_teams & (1 << team)) != 0;
	}
	return result;
}

// Recreates missing entities for the 16 slots (type 6) and scores (type 7). In a running round, players
// without units get at least one second on their respawn timers. Each active team or individual player
// at or above the nonzero winning score gets a round win.
// @retail 0x162060
void __stdcall game_engine_on_authority_change(void *engine)
{
	long slot_index;

	game_engine_rebind_map_items(game_engine_multiplayer_state()->netgame_entries);
	game_engine_refresh_teams();
	game_engine_update_player_speeds();
	game_engine_get()->p40();
	if (!game_engine_get() || game_engine_multiplayer_state()->globals_entity_index == NONE)
	{
		game_engine_globals_create_entity();
	}

	for (slot_index = 0; slot_index < 16; slot_index++)
	{
		if (!game_engine_get() || game_engine_multiplayer_state()->slots[(short)slot_index] == NONE)
		{
			s_simulation_world_view *world = simulation_world_view_get();
			long identifier = simulation_entity_create(world, 6);

			if (identifier != NONE)
			{
				simulation_entity_activate((c_entry_table *)&world->database->table,
					&game_engine_multiplayer_state()->slots[(short)slot_index], identifier);
			}
		}
	}
	if (!game_engine_get() || game_engine_multiplayer_state()->statborg_entity_index == NONE)
	{
		long identifier = simulation_entity_create(simulation_world_view_get(), 7);

		if (identifier != NONE)
		{
			simulation_entity_activate((c_entry_table *)&simulation_world_view_get()->database->table,
				&game_engine_multiplayer_state()->statborg_entity_index, identifier);
		}
	}

	if (game_engine_round_in_progress() && ((s_round_time_limit_view *)g_current_game_options)->time_limit)
	{
		// For a timed round, round_time holds the seconds left. Despite its name, minutes counts
		// elapsed seconds, with a minimum of one, to reconstruct the start tick.
		long minutes = ((s_round_time_limit_view *)g_current_game_options)->time_limit - game_engine_multiplayer_state()->round_time;

		if (minutes < 1)
		{
			minutes = 1;
		}
		((s_round_start_time_view *)game_engine_multiplayer_state())->round_start_time = g_game_time_globals->game_time - g_game_time_globals->ticks_per_second * minutes;
	}
	if (game_engine_round_in_progress())
	{
		s_round_recovery_player_iterator iterator;

		iterator.data = g_player_records;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		while (player_iterator_next((long *)&iterator))
		{
			s_player_respawn_clock_view *player = iterator.player;

			if (player->unit_index == NONE)
			{
				player->respawn_ticks = g_game_time_globals->ticks_per_second > g_game_time_globals->ticks_per_second * player->respawn_seconds ?
					g_game_time_globals->ticks_per_second : g_game_time_globals->ticks_per_second * player->respawn_seconds;
			}
		}
	}
	if (game_engine_round_in_progress())
	{
		if (engine_has_teams())
		{
			long team;

			for (team = 0; team < 8; team++)
			{
				if (engine_team_is_playing(team) && g_current_game_options->score_to_win &&
					statborg_get_team_score(team) >= g_current_game_options->score_to_win)
				{
					game_engine_win_round(team, 0);
				}
			}
		}
		else
		{
			s_round_recovery_player_iterator iterator;

			iterator.data = g_player_records;
			iterator.index = NONE;
			iterator.datum_index = NONE;
			while (player_iterator_next((long *)&iterator))
			{
				long score_to_win = g_current_game_options->score_to_win;

				if (score_to_win)
				{
					long score = 0;
					s_statborg *statborg = game_engine_statborg_inline();
					if (statborg)
						score = statborg->players[iterator.datum_index & 0xffff].score;

					if (score >= score_to_win)
					{
						game_engine_win_round(iterator.datum_index, 0);
					}
				}
			}
		}
	}
}
