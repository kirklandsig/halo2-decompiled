// @flags /O2 /Gr
/* PLAYER_CONTROL_ALLOCATION.CPP: a lifecycle callback (entry 20, initialize) */

#include "base_definitions.h"
#include "game_state_memory.h"
#include "globals.h"

s_player_control_globals_view *g_player_control_globals;

// Allocates local player control state and marks it uninitialized until a map loads.
// @retail 0x185ab0
void player_control_allocate_globals(void)
{
	g_player_control_globals = (s_player_control_globals_view *)game_state_reserve_block("unknown", "unknown", sizeof(s_player_control_globals_view));
	g_player_control_globals->flag = 0;
}
