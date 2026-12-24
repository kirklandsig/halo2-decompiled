/* GAME_ENGINE_GLOBALS_UPDATE.H: the fields every game engine's globals
   entity updates (src/game_engine_state_sync.cpp) */

#ifndef GAME_ENGINE_GLOBALS_UPDATE_H
#define GAME_ENGINE_GLOBALS_UPDATE_H

#include "base_definitions.h"
#include "bitstream.h"

struct s_game_engine_globals_update
{
	word team_mapping0;
	word team_mask;
	word selectable_teams;
	word playing_teams;
	word teams_ever_present;
	short team_indices[9];
	byte round_state;
	bool game_finished;
	short current_round;
	short round_timer;
};

class c_game_engine_entity_definition;

bool game_engine_globals_write_update(c_game_engine_entity_definition const *definition, long reserve_bits, dword requested, dword *written,
	s_game_engine_globals_update const *update, s_bitstream *stream);

#endif
