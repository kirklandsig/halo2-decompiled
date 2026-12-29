/* The state of a match that the host sends to clients in every multiplayer game type, called the shared state.
   It has five groups: the teams and their bases, the round state, the finish flag, the round number and the
   round timer. The host can send each group independently. The network update of each game type starts with
   the shared state and goes on with the state of its own, if it has any. The update of Juggernaut is declared
   here too. It adds a mask of the players who are juggernauts. */

#ifndef GAME_ENGINE_GLOBALS_UPDATE_H
#define GAME_ENGINE_GLOBALS_UPDATE_H

#include "base_definitions.h"
#include "bitstream.h"
#include "game_engine_shared_rules.h"

/* The groups of the shared state, as bit numbers and as flags for the updates. */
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
	k_match_update_round_timer = 1 << _match_round_timer_bit
};

class c_game_engine_entity_definition;

/* The shared state as the packet writer and reader use it.
   The packet carries unsigned round values. The reader stores them in signed fields.
   It subtracts one from the round timer, so zero in the packet means NONE.
   The enclosing update of the game type supplies the two bytes after this record.
   The host assigns map bases to teams. chosen_teams has the teams chosen for the match, selectable_teams
   those that received a base, participating_teams those that have had players and playing_teams those that
   still have players. In this order, each mask can only have teams of the one before it. */
struct s_game_engine_globals_update
{
	word chosen_teams;
	word assigned_bases;  /* One bit per assigned base. The other masks have one bit per team. */
	word selectable_teams;
	word playing_teams;
	word participating_teams;
	short team_designators[s_game_engine_globals::k_team_designator_count];  /* team at each base, or NONE */
	byte round_state;  /* e_match_round_state */
	bool game_finished;  /* Receiving this field starts the finish countdown even when its value is false. */
	short current_round;  /* zero-based */
	short round_timer;    /* seconds remaining, or elapsed in an untimed round. NONE is sent as zero. */
};

CHECK_SIZE(s_game_engine_globals_update, 0x22);

/* The shared state as the game engines fill it in and apply it, in build_shared_update and apply_shared_update.
   A game engine is the rules of one game type. The fields are the same as in s_game_engine_globals_update
   with unsigned round values. Initialization clears the two trailing bytes. Later updates leave them alone. */
struct s_match_state_update
{
	word chosen_teams;
	word assigned_bases;
	word selectable_teams;
	word playing_teams;
	word participating_teams;
	s_team_designator_map team_designators;
	byte round_state;
	byte game_finished;
	word current_round;
	word round_timer;
	word shared_state_tail;
};

CHECK_SIZE(s_match_state_update, 0x24);
CHECK_OFFSET(s_match_state_update, shared_state_tail, sizeof(s_game_engine_globals_update));

enum
{
	_juggernaut_players_bit = k_match_update_field_count,
	k_juggernaut_field_count,
	k_juggernaut_extra_fields = k_juggernaut_field_count - k_match_update_field_count,
	k_juggernaut_players_flag = 1 << _juggernaut_players_bit
};

/* The update of Juggernaut: the shared state and one bit per player slot. A set bit marks a juggernaut.
   The host does not send which teams have a juggernaut. Clients work that out from these bits and the
   players' teams. */
struct s_juggernaut_globals_update
{
	s_game_engine_globals_update globals;
	word shared_state_tail;
	word juggernaut_bitvector;
};
CHECK_SIZE(s_juggernaut_globals_update, 0x26);

/* Writes the requested groups of the shared state that fit and returns true if the five presence bits fit with
   reserve_bits left free. Each bit tells the reader whether the corresponding group follows. The write buffer
   must start cleared because the writer skips the bit for an omitted group.
   Each group must leave one extra bit free beyond reserve_bits and the remaining presence bits.
   Adds the flags of the groups written to *written. The function can succeed without sending any group. */
bool game_engine_globals_write_update(
	c_game_engine_entity_definition const *definition, long reserve_bits, dword requested, dword *written,
	s_game_engine_globals_update const *update, s_bitstream *stream);

#endif
