/* Havok reserves a scenery lookup table in game state and rebuilds it for the active BSP. */

#ifndef HAVOK_SCENERY_MAP_SETUP_H
#define HAVOK_SCENERY_MAP_SETUP_H

/* Reserve the table in game state on the first call. */
void __fastcall havok_scenery_map_allocate(void);

/* Clear the table, then enter live scenery in a cluster with a nonzero mapping index.
   Ignore automatic placement but honor the explicit BSP mask. */
void __fastcall havok_scenery_map_rebuild();

#endif
