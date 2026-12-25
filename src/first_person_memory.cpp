// @flags /O1 /Gr
/* The memory of the first person weapons, which lies in the game state. */

#include "base_definitions.h"
#include "first_person_storage.h"
#include "game_state_memory.h"
#include "first_person_memory.h"

void *g_first_person_orientation_memory;

// Reserves the first person state of the four local users (0x20cc bytes each) and the buffers for the node
// orientations of their two weapons (0x1000 bytes each).
// @retail 0x165cc3
void first_person_weapons_allocate(void)
{
	g_first_person_users = game_state_reserve_block("unknown", "unknown", 0x8330);
	g_first_person_orientation_memory = game_state_malloc_aligned("unknown", "unknown", 0x8000, 4);
}
