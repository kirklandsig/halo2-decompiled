// @flags /O2 /Gr
/* Sets up and saves the state behind the hints that teach a player the controls: which hint each of the four
   local players sees and which actions the player has used. player_hints.cpp and player_hint_conditions.cpp
   use it. */

#include "base_definitions.h"
#include "game_state_memory.h"
#include <string.h>

/* The state of a local player (0x1b0 bytes). player_hints.cpp uses the fields that are unknown here. */
struct s_player_request_state
{
	byte unknown000[0x80];
	long current_hint_index;
	byte unknown084[0x190 - 0x84];
	long profile_index;              /* the profile that the player's request flags are saved to */
	byte unknown194[0x1b0 - 0x194];
};
typedef char assert_player_request_state_size[(sizeof(s_player_request_state) == 0x1b0) ? 1 : -1];

/* The states of the four local players, and what the scripts set for all of them. */
struct s_player_request_globals
{
	s_player_request_state signed_in_players[4];
	long scripted_hint_string_id;
	byte is_hint_overridden;
	byte hints_enabled;
	byte unknown6c6[2];
};
typedef char assert_unknown_1e6a40_size[(sizeof(s_player_request_globals) == 0x6c8) ? 1 : -1];

s_player_request_globals *g_player_request_globals;

/* Allocates the state in the game state, so that it is saved with the game. */
// @retail 0x1e6a40
void player_request_state_initialize(void)
{
	g_player_request_globals = (s_player_request_globals *)game_state_reserve_block("unknown", "unknown", sizeof(s_player_request_globals));
}

/* Clears the state for a new map, with the hints on. No player has a hint or a profile yet. */
// @retail 0x1e6a80
void player_request_state_initialize_for_new_map(void)
{
	s_player_request_globals *state = g_player_request_globals;

	memset(state, 0, sizeof(*state));
	state->hints_enabled = 1;
	for (long i = 0; i < 4; i++)
	{
		state->signed_in_players[i].current_hint_index = NONE;
		state->signed_in_players[i].profile_index = NONE;
	}
	state->scripted_hint_string_id = 0;
	state->is_hint_overridden = 0;
}

void __stdcall player_request_state_save_profiles(dword flush);

/* Saves the changed request flags of the players to their profile files. */
// @retail 0x1e6ae0
void player_request_state_dispose_from_old_map(void)
{
	player_request_state_save_profiles(1);
}
