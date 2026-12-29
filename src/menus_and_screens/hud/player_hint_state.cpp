// @flags /O2 /Gr
/* Sets up and saves the state behind the hints that teach a player the controls: which hint each of the four
   local players sees and which actions the player has used. player_hints.cpp and player_hint_conditions.cpp
   use it. */

#include "base_definitions.h"
#include "game_state_memory.h"
#include <string.h>
#include "player_hint_state.h"
#include "player_hints.h"
#include "string_handles.h"

enum
{
	k_hints_enabled = 1,
	k_no_hint_override = 0,
	k_flush_hint_progress = 1
};

s_player_hint_globals *g_player_hint_globals;

/* Allocates the state in the game state, so that it is saved with the game. */
// @retail 0x1e6a40
void player_hint_state_initialize(void)
{
	g_player_hint_globals = (s_player_hint_globals *)game_state_reserve_block(
		"unknown", "unknown", sizeof(s_player_hint_globals));
}

/* Clears the hint state for the new map and enables hints. player_hint_state_load_profiles restores
   progress after player creation. */
// @retail 0x1e6a80
void player_hint_state_initialize_for_new_map(void)
{
	s_player_hint_globals *state = g_player_hint_globals;

	memset(state, 0, sizeof(*state));
	state->hints_enabled = k_hints_enabled;
	for (long player = 0; player < k_local_player_limit; player++)
	{
		state->players[player].current_hint_index = NONE;
		state->players[player].profile_index = NONE;
	}
	state->scripted_hint_string_id = _string_id_none;
	state->is_hint_overridden = k_no_hint_override;
}

/* Flushes pending hint progress to disk if the same profile is still signed in. */
// @retail 0x1e6ae0
void player_hint_state_dispose_from_old_map(void)
{
	player_hint_state_save_profiles(k_flush_hint_progress);
}
