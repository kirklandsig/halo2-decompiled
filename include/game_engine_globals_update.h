/* The state of a multiplayer match that all game types share and that is sent to the other machines
   (src/game_engine_state_sync.cpp). The states of the game types begin with it. */

#ifndef GAME_ENGINE_GLOBALS_UPDATE_H
#define GAME_ENGINE_GLOBALS_UPDATE_H

#include "base_definitions.h"
#include "bitstream.h"

enum
{
	/* The five parts that are sent on their own: the fields about the teams, the state of the round, whether the
	   game has finished, the number of the round, and its clock in seconds. */
	_match_teams_bit = 0,
	_match_round_state_bit,
	_match_finished_bit,
	_match_round_number_bit,
	_match_round_timer_bit,
	k_match_update_field_count,
	k_match_update_mask = (1 << k_match_update_field_count) - 1,
	k_match_update_teams = 1 << _match_teams_bit,
	k_match_update_round_state = 1 << _match_round_state_bit,
	k_match_update_game_finished = 1 << _match_finished_bit,
	k_match_update_round_number = 1 << _match_round_number_bit,
	k_match_update_round_clock = 1 << _match_round_timer_bit
};

/* The fields before team_indices except team_mask have a bit for each team; selectable_teams are among those of
   team_mapping0, teams_ever_present among the selectable ones and playing_teams among those ever present.
   team_mask has a bit for each of the nine entries of team_indices that is in use; the others are NONE. */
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

/* Writes the requested parts and adds the flags of those that fitted to written. reserve_bits stay free. */
bool game_engine_globals_write_update(c_game_engine_entity_definition const *definition, long reserve_bits, dword requested, dword *written,
	s_game_engine_globals_update const *update, s_bitstream *stream);

#endif
