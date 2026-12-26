/* The game state allocator keeps a checksum of the aligned allocation sizes.
   A saved game can load only if its checksum and base address match the current game state. */

#ifndef ALLOCATOR_STORAGE_H
#define ALLOCATOR_STORAGE_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "game_state_memory.h"

/* Storage for the allocator shared by the game subsystems. */
struct s_allocator_storage
{
	s_game_state_globals state;
};
CHECK_SIZE(s_allocator_storage, 0x2540);
CHECK_OFFSET(s_allocator_storage, state.was_loaded_from_profile, 0x2538);

extern s_allocator_storage g_allocator_storage;
#define game_state_globals (g_allocator_storage.state)

#endif
