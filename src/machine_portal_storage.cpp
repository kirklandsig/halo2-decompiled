// @flags /O2 /Gr
/* The game state keeps one bit for each of up to 512 portals controlled by machines.
   The camera and the resource loader use these bits to tell which portals are open. */

#include "base_definitions.h"
#include "game_state_memory.h"
#include "globals.h"
#include "machine_portal_storage.h"

s_machine_portal_mask *g_machine_portal_open_bits;

// Subsystem 63 reserves the mask at startup. On each BSP load,
// machine_portals_initialize_for_bsp opens all portals before applying the initial closed flags.
// @retail 0x210db0
void machine_portals_initialize(void)
{
	g_machine_portal_open_bits = (s_machine_portal_mask *)game_state_reserve_block("unknown", "unknown", sizeof(s_machine_portal_mask));
}
