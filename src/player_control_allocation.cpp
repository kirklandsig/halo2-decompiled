// @flags /O2 /Gr
/* The state of the local players' controls and the callback that reserves its memory when the game starts. */

#include "base_definitions.h"
#include "game_state_memory.h"
#include "globals.h"
#include "player_control_allocation.h"

s_player_control_globals_view *g_player_control_globals;

// Reserves the control state in the game state's memory and marks it unused until player_control_reset_users
// sets it up for a map.
// @retail 0x185ab0
void player_control_allocate_globals(void)
{
	g_player_control_globals = (s_player_control_globals_view *)game_state_reserve_block("unknown", "unknown", sizeof(s_player_control_globals_view));
	g_player_control_globals->flag = 0;
}
