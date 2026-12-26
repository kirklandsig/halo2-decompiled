/* The game state allocator keeps a checksum of the aligned allocation sizes.
   A saved game can load only if its checksum and base address match the current game state. */

#ifndef GAME_STATE_GLOBALS_BLOCK_H
#define GAME_STATE_GLOBALS_BLOCK_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "game_state_memory.h"

/* Storage for the allocator shared by the game subsystems. */
struct s_game_state_globals_block
{
	s_game_state_globals state;
};
CHECK_SIZE(s_game_state_globals_block, 0x2540);
CHECK_OFFSET(s_game_state_globals_block, state.was_loaded_from_profile, 0x2538);

extern s_game_state_globals_block g_game_state_globals;
#define game_state_globals (g_game_state_globals.state)

#endif
