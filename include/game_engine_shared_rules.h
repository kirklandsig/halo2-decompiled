/* The state of a multiplayer match (g_multiplayer_match_state) and the small functions that most files of the
   multiplayer rules use. s_mp_globals of globals.h is the same data with other fields named. */

#ifndef GAME_ENGINE_SHARED_RULES_H
#define GAME_ENGINE_SHARED_RULES_H

#include "base_definitions.h"
#include "globals.h"
#include "engine_peer.h"

/* The statistics of the match: nine shorts of a team, and the same nine at the start of a player's record.
   The first is the score. */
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

/* The first byte tells whether to show the death marker. For the position, timers and activity,
   see s_game_engine_player_info in game_engine_scoreboard.cpp. */
struct s_game_engine_player_state
{
	byte has_death_marker;
	byte unknown01[0x18 - 1];
};

/* a multiplayer item that the scenario places on the map */
struct s_netgame_entry_state
{
	long index;
	short respawn_time;
	short abandoned_time;
};

/* an objective item of the match, such as a flag, a bomb or a ball */
struct s_game_engine_object_entry
{
	long object_index;
	short objective_slot;
	byte unknown06[2];
	long other_index;
	long carrier_player_index;
};

/* A map has up to nine team designators, which mark the bases. present_teams has a bit for each designator of
   the map and assigned_teams for each that was given to a team; team_designators has these teams, or NONE.
   The other masks have a bit for each team, and team_flags are the teams that got a designator. round_time is
   in seconds. slots has the simulation entity of each player, and timers how far the view of each local user
   has faded to black, 0 to 1. */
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

/* the rules of the current game type, or null outside a multiplayer match */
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

/* the statistics of the match, or null outside a multiplayer match */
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
