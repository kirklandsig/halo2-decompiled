#ifndef ALLOCATOR_STORAGE_H
#define ALLOCATOR_STORAGE_H
#include "base_definitions.h"
#include <stddef.h>
#include "game_state_memory.h"
struct s_allocator_storage { s_game_state_globals state; };
extern s_allocator_storage g_allocator_storage;
#define game_state_globals (g_allocator_storage.state)
#define g_game_state_globals (g_allocator_storage.state)
#define g_game_state_base_address (g_allocator_storage.state.base_address)
#define g_game_state_allocation_size (g_allocator_storage.state.cpu_allocation_size)
#define g_game_state_allocation_checksum (g_allocator_storage.state.allocation_size_checksum)
typedef char assert_allocator_size[(sizeof(s_allocator_storage) == 0x2540) ? 1 : -1];
#define g_game_state_loaded_from_profile (g_allocator_storage.state.arena_flag)
typedef char assert_allocator_arena_flag[(offsetof(s_allocator_storage, state.arena_flag) == 0x2538) ? 1 : -1];
#endif
