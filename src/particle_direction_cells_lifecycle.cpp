// @flags /O2 /Gr
/* The wind state of a level (particle_direction_cells.h) and the two callbacks that set it up when a map is
   entered and put it out of use when the map is left. */

#include "particle_direction_cells.h"
#include <string.h>
#include "particle_direction_cells_lifecycle.h"
#include "vocalization_selection.h"

s_particle_direction_cell_state g_particle_direction_cells;

// Clears the wind state for a new map and fills its noise table.
// @retail 0x11be20
void particle_direction_cells_initialize_for_new_map(void)
{
	memset(&g_particle_direction_cells, 0, sizeof(g_particle_direction_cells));
	g_particle_direction_cells.initialized = true;
	particle_direction_initialize_noise();
}

// Marks the wind state as not in use when a map is left. Its contents stay until the next map.
// @retail 0x11be40
void particle_direction_cells_dispose_from_old_map(void)
{
	g_particle_direction_cells.initialized = false;
}
