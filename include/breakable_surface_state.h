/* The memory that says which breakable surfaces are whole, reserved in the game state and reset for each
   map. */

#ifndef BREAKABLE_SURFACE_STATE_H
#define BREAKABLE_SURFACE_STATE_H

#include "base_definitions.h"

/* Reserves the memory for the breakable surfaces in the game state and forgets the simulation groups. */
void breakable_surface_initialize();

/* Lets surfaces break and marks every breakable surface as whole, for a new map. */
void breakable_surface_initialize_for_map();

/* Starts with the body of the first valid node. */
long __fastcall havok_component_find_node_body(long object_index, long maximum_node_index);

extern byte *g_breakable_surface_state;

#endif
