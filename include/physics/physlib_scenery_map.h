/* The physics library uses this table to look up live scenery objects by their scenario mapping indices. */

#ifndef PHYSLIB_SCENERY_MAP_H
#define PHYSLIB_SCENERY_MAP_H

enum { k_physlib_scenery_map_capacity = 2000 };

/* The low 16 bits of a scenery shape key select a slot. Each slot holds an object index or NONE.
   Scenario mapping indices 1 through 2000 select slots 0 through 1999. Zero means no mapping. */
extern long *g_physlib_scenery_map;

/* Reset all 2000 object indices to NONE at map start. */
void physlib_scenery_map_clear(void);

#endif
