// @flags /O1 /Gr
/* The memory of the first person weapons, which lies in the game state. */

#include "base_definitions.h"
#include "first_person_storage.h"
#include "game_state_memory.h"
#include "first_person_memory.h"

void *g_first_person_orientation_memory;

// Keep both poses for every slot so a change of animation can blend from the old pose.
// @retail 0x165cc3
void first_person_weapons_allocate(void)
{
	g_first_person_users = game_state_reserve_block("unknown", "unknown",
		MAXIMUM_FIRST_PERSON_USERS * (long)sizeof(s_first_person_user));
	g_first_person_orientation_memory = game_state_malloc_aligned("unknown", "unknown",
		MAXIMUM_FIRST_PERSON_USERS * MAXIMUM_FIRST_PERSON_WEAPONS * k_first_person_orientation_bytes,
		k_first_person_orientation_alignment_bits);
}
