/* Finds where a point lies in the loaded structure bsp, the level's geometry: its leaf and its cluster. */

#ifndef STRUCTURE_LOCATION_H
#define STRUCTURE_LOCATION_H

struct s_location;
union point3f;
struct s_bsp3d;

/* Disposes of the loaded map and clears what pointed into it: the scenario, the globals and the structure. */
void __fastcall scenario_release_and_structure(void);

/* Fills in a location from a leaf of the structure: the leaf, its cluster and the current structure. */
void __fastcall location_from_leaf(s_location *location, long leaf_index);

/* Fills in a location with the leaf and cluster that a point lies in, both NONE outside the structure or
   while none is loaded. */
void __fastcall location_find_for_position(s_location *location, point3f const *point);

extern s_bsp3d *g_structure_bsp3d;

#endif
