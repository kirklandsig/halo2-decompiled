/* Locate a point in the current structure BSP, interpret cluster fog and clear map references at shutdown. */

#ifndef STRUCTURE_LOCATION_H
#define STRUCTURE_LOCATION_H

/* A fog reference names a scenario fog filling the cluster or, with the high bit set,
   a BSP plane with fog below it. Test for no fog before masking the index. */
#define k_fog_reference_plane_flag 0x80
#define k_fog_reference_index_mask 0x7f
enum { k_cluster_without_fog = 0xff };

struct s_location;
union point3f;
struct s_bsp3d;

/* The same collision tree as g_structure_collision_bsp, or NULL after the map is released. */
extern s_bsp3d *g_structure_bsp3d;

/* Release the map and clear the scenario, globals, structure and baked lighting pointers. */
void __fastcall scenario_release_and_structure(void);

/* Record the leaf and its cluster. A leaf of NONE gives cluster NONE and keeps the current BSP index. */
void __fastcall location_from_leaf(s_location *location, long leaf_index);

/* Fills in a location with the leaf and cluster that a point lies in, both NONE outside the structure or
   while none is loaded. */
void __fastcall location_find_for_position(s_location *location, point3f const *point);

#endif
