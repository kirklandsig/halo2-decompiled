// @flags /O2 /Gr
/* PARTICLE_DIRECTION_CELLS_LIFECYCLE.CPP: a lifecycle callback (entry 24, field_10_2) */

#include "particle_direction_cells.h"
#include <string.h>

s_particle_direction_cell_state g_particle_direction_cells;

void particle_direction_initialize_noise(void);

// Clears the particle direction cells for a new map and fills their noise table.
// @retail 0x11be20
void particle_direction_cells_initialize_for_new_map(void)
{
	memset(&g_particle_direction_cells, 0, sizeof(g_particle_direction_cells));
	g_particle_direction_cells.initialized = true;
	particle_direction_initialize_noise();
}

// Marks the particle direction cells as not in use when a map is left.
// @retail 0x11be40
void particle_direction_cells_dispose_from_old_map(void)
{
	g_particle_direction_cells.initialized = false;
}
