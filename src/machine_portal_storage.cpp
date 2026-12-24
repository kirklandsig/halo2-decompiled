// @flags /O2 /Gr
/* MACHINE_PORTAL_STORAGE.CPP: a lifecycle callback (entry 63, initialize) */

#include "base_definitions.h"
#include "game_state_memory.h"
#include "globals.h"

s_machine_portal_mask *g_machine_portal_open_bits;

// Allocates game state space for the open flags of up to 512 portals.
// @retail 0x210db0
void machine_portals_initialize(void)
{
	g_machine_portal_open_bits = (s_machine_portal_mask *)game_state_reserve_block("unknown", "unknown", sizeof(s_machine_portal_mask));
}
