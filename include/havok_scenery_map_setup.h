/* Havok reserves a scenery lookup table in game state and rebuilds it for the active BSP. */

#ifndef HAVOK_SCENERY_MAP_SETUP_H
#define HAVOK_SCENERY_MAP_SETUP_H

void __fastcall havok_scenery_map_allocate(void);

/* Only live scenery in a cluster contributes an object index. */
void __fastcall havok_scenery_map_rebuild();

#endif
