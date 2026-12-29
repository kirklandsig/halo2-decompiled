// @flags /O2 /Gr
/* The game state keeps one bit for each of up to 512 structure portals.
   The camera and the resource loader use these bits to tell which portals are open. */

#include "game_state_memory.h"
#include "globals.h"
#include "machine_portal_storage.h"

s_machine_portal_mask *g_machine_portal_open_bits;

// Reserves the portal open mask in the game state.
// On each BSP load, machine_portals_initialize_for_bsp opens all portals before applying the BSP's initial closed flags.
// @retail 0x210db0
void machine_portals_initialize(void)
{
	g_machine_portal_open_bits = (s_machine_portal_mask *)game_state_reserve_block(
		"unknown", "unknown", sizeof(s_machine_portal_mask));
}
