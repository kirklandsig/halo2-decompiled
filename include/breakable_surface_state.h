/* The saved game tracks intact surfaces in each structure and its placed geometry. */

#ifndef BREAKABLE_SURFACE_STATE_H
#define BREAKABLE_SURFACE_STATE_H

#include "base_definitions.h"
#include "structure_geometry.h"

enum
{
	k_breakable_surfaces_state_size = 0x20, /* Bytes of intact bits for one structure, excluding instances. */
	k_breakable_structure_count = 16
};

/* The game state keeps one row per structure. A set bit marks an intact surface. The structure
   itself has 256 bits and each placed instance has one byte. */
struct s_breakable_surface_state
{
	byte breaking_enabled; /* Map startup sets every bit, including this byte. */
	byte structure_bits[k_breakable_structure_count][k_breakable_surfaces_state_size];
	byte instance_bits[k_breakable_structure_count][k_structure_instance_limit];
};
CHECK_OFFSET(s_breakable_surface_state, structure_bits, 1);
CHECK_OFFSET(s_breakable_surface_state, instance_bits, 0x201);
CHECK_SIZE(s_breakable_surface_state, 0x4201);

extern byte *g_breakable_surface_state;

/* Reserves the memory for the breakable surfaces in the game state and forgets the simulation groups (the
   network groups of 32 surfaces whose state the host shares across machines). */
void breakable_surface_initialize();

/* Lets surfaces break and marks every breakable surface as whole, for a new map. */
void breakable_surface_initialize_for_map();

#endif
