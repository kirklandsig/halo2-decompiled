// @flags /O1 /Gr
/* Game state storage for the local users' first person weapons and poses. */

#include "first_person_storage.h"
#include "game_state_memory.h"
#include "first_person_memory.h"

void *g_first_person_orientation_memory;

// Reserves the first person state of the local users and the node orientations of their weapons.
// Each slot keeps its current pose followed by the pose saved for blending.
// @retail 0x165cc3
void first_person_weapons_allocate(void)
{
	g_first_person_users = game_state_reserve_block("unknown", "unknown",
		MAXIMUM_FIRST_PERSON_USERS * (long)sizeof(s_first_person_user));
	g_first_person_orientation_memory = game_state_malloc_aligned("unknown", "unknown",
		MAXIMUM_FIRST_PERSON_USERS * MAXIMUM_FIRST_PERSON_WEAPONS * k_first_person_orientation_bytes,
		k_first_person_orientation_alignment_bits);
}
