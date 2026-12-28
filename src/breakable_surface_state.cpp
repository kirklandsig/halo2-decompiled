// @flags /O2 /arch:SSE /Gr
/* The game state records which breakable surfaces are whole and resets them for each map. */

#include "base_definitions.h"
#include "crc.h"
#include "game_state_memory.h"
#include "globals.h"
#include <string.h>
#include "breakable_surface_state.h"

// Round the allocation up to a dword. A map reset fills only the state itself.
#define k_breakable_surface_state_allocation_size \
	(((long)sizeof(s_breakable_surface_state) + k_state_alignment_mask) & ~k_state_alignment_mask)

s_breakable_surface_state *g_breakable_surface_state;

// Reserves the memory for the breakable surfaces in the game state and forgets the simulation groups (the
// network groups of 32 surfaces whose state the host shares across machines).
// @retail 0x183e40
void breakable_surface_initialize()
{
	long size = k_breakable_surface_state_allocation_size;
	byte *base = g_game_state_globals.base_address + g_game_state_globals.cpu_allocation_size;

	g_game_state_globals.cpu_allocation_size += k_breakable_surface_state_allocation_size;
	crc32_add_bytes(&g_game_state_globals.allocation_size_checksum, &size, sizeof(size));
	g_breakable_surface_state = (s_breakable_surface_state *)base;
	g_breakable_surface_slot_tables.active_group_count = 0;
	for (long i = 0; i < (long)NUMBEROF(g_breakable_surface_slot_tables.group_identifiers); i++)
	{
		g_breakable_surface_slot_tables.group_identifiers[i] = NONE;
	}
}

// Lets surfaces break and marks every breakable surface as whole, for a new map.
// @retail 0x183ec0
void breakable_surface_initialize_for_map()
{
	memset(g_breakable_surface_state, k_all_surfaces_intact, sizeof(s_breakable_surface_state));
}
