/* Havok uses this table to look up live scenery objects by their scenario mapping indices. */

#ifndef HAVOK_SCENERY_MAP_H
#define HAVOK_SCENERY_MAP_H

/* Lifecycle entry 59 resets all 2000 slots to NONE when a new map starts. */
void havok_scenery_map_clear(void);

extern long *g_havok_scenery_map;

#endif
