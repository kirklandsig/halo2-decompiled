/* Every multiplayer game type starts its network update with these five groups of match settings.
   The host can send each group independently. */

#ifndef GAME_ENGINE_GLOBALS_UPDATE_H
#define GAME_ENGINE_GLOBALS_UPDATE_H

#include "base_definitions.h"
#include "bitstream.h"
#include "game_engine_shared_rules.h"

enum
{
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

class c_game_engine_entity_definition;

/* The host assigns map bases to teams. Only teams in play can be selectable, only selectable teams
   can have participated and only participating teams can still have players. */
struct s_game_engine_globals_update
{
	word teams_in_play;
	word assigned_teams;  /* One bit per assigned base. The other masks have one bit per team. */
	word selectable_teams;
	word playing_teams;
	word participating_teams;
	short team_indices[s_game_engine_globals::k_team_designator_count];  /* team at each base, or NONE */
	byte round_state;  /* e_match_round_state */
	bool game_finished;  /* Receiving this field starts the finish countdown even when its value is false. */
	short current_round;  /* zero-based */
	short round_timer;    /* seconds remaining, or elapsed in an untimed round. NONE is sent as zero. */
};

/* Leaves reserve_bits free and adds the flags of the groups that fit to written.
   Returns false if there is no room even for the presence bits. */
bool game_engine_globals_write_update(
	c_game_engine_entity_definition const *definition, long reserve_bits, dword requested, dword *written,
	s_game_engine_globals_update const *update, s_bitstream *stream);

#endif
