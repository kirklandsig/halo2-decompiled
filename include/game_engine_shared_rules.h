/* GAME_ENGINE_SHARED_RULES.H: a view of the game engine globals (g_multiplayer_match_state,
   0xc9c bytes) and the small inline helpers the game engine files share.
   globals.h's s_mp_globals is the same data; this view adds the fields the
   game engine code reads. */

#ifndef GAME_ENGINE_SHARED_RULES_H
#define GAME_ENGINE_SHARED_RULES_H

#include "base_definitions.h"
#include "globals.h"
#include "engine_peer.h"

/* the statistics of the engine (+0x304, 0x254 bytes): a valid flag, a
   record per player and one per team */
struct s_statborg_player
{
	short score;
	byte unknown02[0x1c - 2];
};

struct s_statborg_team
{
	short score;
	byte unknown02[0x12 - 2];
};

struct s_statborg
{
	bool valid;
	byte unknown01[3];
	s_statborg_player players[16];
	s_statborg_team teams[8];
};

/* per player (+0x558, 0x18 bytes each) */
struct s_game_engine_player_state
{
	byte has_death_marker;
	byte unknown01[0x18 - 1];
};

/* the scenario's netgame entries the engine tracks (+0x7dc) */
struct s_netgame_entry_state
{
	long index;
	short respawn_time;
	short abandoned_time;
};

/* the objects the engine tracks (+0xc1c, 16 bytes each) */
struct s_game_engine_object_entry
{
	long object_index;
	short objective_slot;
	byte unknown06[2];
	long other_index;
	long carrier_player_index;
};

struct s_game_engine_globals
{
	dword flags;
	word present_teams;
	word teams_in_play;
	word assigned_teams;
	word team_flags;
	word playing_teams;
	word team_mask;
	short team_designators[9];
	byte unknown22[2];
	long globals_entity_index;
	long statborg_entity_index;
	long slots[16];
	short round_state;
	word current_round_index;
	byte round_start_time[0xe0 - 0x70];
	short round_time;
	byte unknowne2[2];
	real timers[4];
	byte timer_flags;
	byte unknownf5[0x304 - 0xf5];
	s_statborg statborg;
	s_game_engine_player_state players[16];
	long update_time;
	byte unknown6dc[0x7dc - 0x6dc];
	s_netgame_entry_state netgame_entries[100];
	byte unknownafc[0xc04 - 0xafc];
	long requested_round_state;
	byte unknownc08[0xc14 - 0xc08];
	long engine_index;
	long object_count;
	s_game_engine_object_entry objects[8];
};

static inline s_game_engine_globals *game_engine_multiplayer_state()
{
	return (s_game_engine_globals *)g_multiplayer_match_state;
}

static inline c_engine_peer *game_engine_get()
{
	return g_game_engine_table[game_engine_multiplayer_state()->engine_index];
}

static inline bool game_engine_is_team_variant()
{
	bool result = false;

	if (game_engine_get())
	{
		result = TEST_FIELD_BIT(g_current_game_options->variant_flags.bit0);
	}
	return result;
}

static inline s_statborg *game_engine_statborg_inline()
{
	s_statborg *result = 0;

	if (game_engine_get())
	{
		result = &game_engine_multiplayer_state()->statborg;
	}
	return result;
}

s_statborg *game_engine_get_statborg();
bool game_engine_team_is_active(long team);

#endif
