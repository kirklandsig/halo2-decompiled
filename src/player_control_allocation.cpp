// @flags /O2 /Gr
/* Holds the pointer to the local players' control state and reserves its game state memory when the game starts. */

#include "game_state_memory.h"
#include "globals.h"
#include "player_control_allocation.h"

s_player_control_globals_view *g_player_control_globals;

// Reserves game state memory for the local players' control state and marks it uninitialized.
// player_control_reset_users initializes these entries when a map starts.
// @retail 0x185ab0
void player_control_allocate_globals(void)
{
	g_player_control_globals = (s_player_control_globals_view *)game_state_reserve_block("unknown", "unknown",
		sizeof(s_player_control_globals_view));
	g_player_control_globals->initialized = 0;
}
