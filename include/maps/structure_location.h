/* Finds the leaf and cluster containing a point in the loaded structure BSP. Also defines the bits of a
   cluster's fog reference and releases the map and clears its pointers. A structure BSP is the level's
   geometry tree, whose leaves belong to clusters, regions of the level. */

#ifndef STRUCTURE_LOCATION_H
#define STRUCTURE_LOCATION_H

/* Flags for s_level_cluster::fog_reference (structure_geometry.h). A fog reference names a scenario planar
   fog filling the cluster or, with the high bit set, a BSP plane with fog on its negative side.
   Cast fog_reference to byte before comparing it with k_cluster_without_fog. Test for that value
   before masking off the high bit. */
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

/* Record the leaf and its cluster. Always set bsp_index to g_scenario_loaded_structure.
   A leaf of NONE gives cluster NONE. */
void __fastcall location_from_leaf(s_location *location, long leaf_index);

/* Record the loaded BSP index and the leaf and cluster containing point. Outside the structure,
   the leaf and cluster are NONE. With no structure loaded, all three indices are NONE. */
void __fastcall location_find_for_position(s_location *location, point3f const *point);

#endif
