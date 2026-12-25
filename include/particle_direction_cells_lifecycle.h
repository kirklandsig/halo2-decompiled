/* Setting up and releasing particle direction cells for a map. */

#ifndef PARTICLE_DIRECTION_CELLS_LIFECYCLE_H
#define PARTICLE_DIRECTION_CELLS_LIFECYCLE_H

/* Clears the wind state for a new map and fills its noise table. */
void particle_direction_cells_initialize_for_new_map(void);

/* Marks the wind state as not in use when a map is left. Its contents stay until the next map. */
void particle_direction_cells_dispose_from_old_map(void);

#endif
