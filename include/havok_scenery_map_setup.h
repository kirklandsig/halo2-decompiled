/* Havok reserves a scenery lookup table in game state and rebuilds it for the active BSP,
   the loaded part of the level. */

#ifndef HAVOK_SCENERY_MAP_SETUP_H
#define HAVOK_SCENERY_MAP_SETUP_H

/* Reserve the table in game state on the first call. */
void __fastcall havok_scenery_map_allocate(void);

/* Clear the table, then enter scenery with a cluster, a scenario placement and a nonzero mapping index.
   Skip objects pending deletion. Bypass the initial automatic placement check but still apply the
   placement's BSP rules, including any explicit mask. */
void __fastcall havok_scenery_map_rebuild();

#endif
