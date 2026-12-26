/* The memory that says which breakable surfaces are whole, reserved in the game state and reset for each
   map. */

#ifndef BREAKABLE_SURFACE_STATE_H
#define BREAKABLE_SURFACE_STATE_H

#include "base_definitions.h"
#include "structure_geometry.h"

/* Reserves the memory for the breakable surfaces in the game state and forgets the simulation groups. */
void breakable_surface_initialize();

/* Lets surfaces break and marks every breakable surface as whole, for a new map. */
void breakable_surface_initialize_for_map();

// A set bit marks a whole surface. Each structure has 256 bits of its own
// and one byte for each placed instance of its geometry.
enum
{
	k_breakable_surfaces_state_size = 0x20,
	k_breakable_structure_count = 16
};

struct s_breakable_surface_state
{
	byte breaking_enabled;
	byte structure_bits[k_breakable_structure_count][k_breakable_surfaces_state_size];
	byte instance_bits[k_breakable_structure_count][k_structure_instance_limit];
};
CHECK_OFFSET(s_breakable_surface_state, structure_bits, 1);
CHECK_OFFSET(s_breakable_surface_state, instance_bits, 0x201);
CHECK_SIZE(s_breakable_surface_state, 0x4201);

extern byte *g_breakable_surface_state;

#endif
