/* Havok uses this table to look up live scenery objects by their scenario mapping indices. */

#ifndef HAVOK_SCENERY_MAP_H
#define HAVOK_SCENERY_MAP_H

/* A scenery shape key selects a slot. The scenario mapping index is one greater than the slot. */
extern long *g_havok_scenery_map;

/* Reset all 2000 object indices to NONE at map start. */
void havok_scenery_map_clear(void);

#endif
