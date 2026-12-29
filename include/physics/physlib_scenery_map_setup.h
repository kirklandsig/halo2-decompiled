/* Reserves the scenery lookup table in game state and rebuilds it for the active BSP, the loaded part of the level.
   The level's physics shape names a scenery object by its slot in this table, g_physlib_scenery_map. */

#ifndef PHYSLIB_SCENERY_MAP_SETUP_H
#define PHYSLIB_SCENERY_MAP_SETUP_H

/* Reserves the table in game state on the first call. Later calls do nothing. */
void __fastcall physlib_scenery_map_allocate(void);

/* Clears the table, then enters the scenery objects that lie in a cluster and come from a scenario placement with a
   nonzero mapping index. A cluster is an area within the BSP. The mapping index minus one is the slot that gets the
   object. Objects pending deletion are skipped. The rebuild skips the first automatic creation check.
   An explicit BSP mask decides which BSPs allow the placement.
   Without a mask, an unnamed placement from another BSP must qualify for automatic creation at map load.
   The flag k_scenario_placement_skip_automatic_flag rules it out in that case. */
void __fastcall physlib_scenery_map_rebuild();

#endif
