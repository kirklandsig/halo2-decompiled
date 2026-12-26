/* The memory that says which breakable surfaces are whole, reserved in the game state and reset for each
   map. */

#ifndef BREAKABLE_SURFACE_STATE_H
#define BREAKABLE_SURFACE_STATE_H

#include "base_definitions.h"

/* Reserves the memory for the breakable surfaces in the game state and forgets the simulation groups. */
void breakable_surface_initialize();

/* Lets surfaces break and marks every breakable surface as whole, for a new map. */
void breakable_surface_initialize_for_map();

/* After a first byte, the state has these bytes for each structure bsp, with a bit for each breakable
   surface. */
enum
{
	k_breakable_surfaces_state_size = 0x20
};

extern byte *g_breakable_surface_state;

#endif
