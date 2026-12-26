// @flags /O2 /arch:SSE /Gr
/* The game state records which breakable surfaces are whole and resets them for each map. */

#include "base_definitions.h"
#include "crc.h"
#include "game_state_memory.h"
#include "globals.h"
#include <string.h>
#include "breakable_surface_state.h"

enum
{
	k_breakable_surface_state_size = 0x4201,
	k_breakable_word_count = 8
};

#define k_breakable_surface_state_allocation_size 0x4204

byte *g_breakable_surface_state;

// Reserves the memory for the breakable surfaces in the game state and forgets the simulation groups.
// @retail 0x183e40
void breakable_surface_initialize()
{
	long size = k_breakable_surface_state_allocation_size;
	byte *base = game_state_globals.base_address + game_state_globals.cpu_allocation_size;

	game_state_globals.cpu_allocation_size += k_breakable_surface_state_allocation_size;
	crc32_add_bytes(&game_state_globals.allocation_size_checksum, &size, sizeof(size));
	g_breakable_surface_state = base;
	g_breakable_surface_slot_tables.active_slot_count = 0;
	for (long i = 0; i < k_breakable_word_count; i++)
	{
		g_breakable_surface_slot_tables.slot_identifiers[i] = NONE;
	}
}

// Lets surfaces break and marks every breakable surface as whole, for a new map.
// @retail 0x183ec0
void breakable_surface_initialize_for_map()
{
	memset(g_breakable_surface_state, 0xff, k_breakable_surface_state_size);
}
