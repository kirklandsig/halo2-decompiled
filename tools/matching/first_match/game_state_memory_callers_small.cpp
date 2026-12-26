/* Two callers compiled for size (0x24c819 and 0x165cc3), which call game_state_reserve_block. */

#include "game_state_memory.h"

void *g_hud_state;
void *g_first_person_users;
void *g_first_person_orientation_memory;

void hud_state_allocate(void)
{
	g_hud_state = game_state_reserve_block("unknown", "unknown", 0x13a8);
}

void first_person_weapons_allocate(void)
{
	g_first_person_users = game_state_reserve_block("unknown", "unknown", 0x8330);
	g_first_person_orientation_memory = game_state_malloc_aligned("unknown", "unknown", 0x8000, 4);
}
