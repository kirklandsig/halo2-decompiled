// @flags /O1 /Gr
/* FIRST_PERSON_MEMORY.CPP: a caller optimized for size (/O1), which calls
game_state_reserve_block rather than inlining it. */

#include "base_definitions.h"
#include "first_person_storage.h"
#include "game_state_memory.h"

void *g_first_person_orientation_memory;

// Allocates the first person state of the four local users and the buffers for their node orientations.
// @retail 0x165cc3
void first_person_weapons_allocate(void)
{
	g_first_person_users = game_state_reserve_block("unknown", "unknown", 0x8330);
	g_first_person_orientation_memory = game_state_malloc_aligned("unknown", "unknown", 0x8000, 4);
}
