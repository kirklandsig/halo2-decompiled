// @flags /O2 /Gr
/* Sets up and saves the state behind the hints that teach a player the controls: which hint each of the four
   local players sees and which actions the player has used. player_hints.cpp and player_hint_conditions.cpp
   use it. */

#include "base_definitions.h"
#include "game_state_memory.h"
#include <string.h>
#include "player_hint_state.h"
#include "player_hints.h"
#include "layout_checks.h"

s_player_hint_globals *g_player_hint_globals;

/* Allocates the state in the game state, so that it is saved with the game. */
// @retail 0x1e6a40
void player_hint_state_initialize(void)
{
	g_player_hint_globals = (s_player_hint_globals *)game_state_reserve_block("unknown", "unknown", sizeof(s_player_hint_globals));
}

/* Clears the state for a new map, with the hints on. No player has a hint or a profile yet. */
// @retail 0x1e6a80
void player_hint_state_initialize_for_new_map(void)
{
	s_player_hint_globals *state = g_player_hint_globals;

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

/* Saves the changed hint progress of the players to their profile files. */
// @retail 0x1e6ae0
void player_hint_state_dispose_from_old_map(void)
{
	player_hint_state_save_profiles(1);
}
