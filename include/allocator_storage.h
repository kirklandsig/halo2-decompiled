/* The game_state_globals macro gives access to the game state allocator in g_allocator_storage.
   Its state has the layout defined by s_game_state_globals in game_state_memory.h. */
#ifndef ALLOCATOR_STORAGE_H
#define ALLOCATOR_STORAGE_H
#include "base_definitions.h"
#include <stddef.h>
#include "game_state_memory.h"
struct s_allocator_storage { s_game_state_globals state; };
extern s_allocator_storage g_allocator_storage;
#define game_state_globals (g_allocator_storage.state)
typedef char assert_allocator_size[(sizeof(s_allocator_storage) == 0x2540) ? 1 : -1];
typedef char assert_allocator_arena_flag[(offsetof(s_allocator_storage, state.was_loaded_from_profile) == 0x2538) ? 1 : -1];
#endif
