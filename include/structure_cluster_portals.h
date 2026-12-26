/* The level's BSP divides space into leaves and clusters. Portals connect clusters for sphere and cone
   searches, sound and visibility. A cluster also selects the sky behind the level. */

#ifndef STRUCTURE_CLUSTER_PORTALS_H
#define STRUCTURE_CLUSTER_PORTALS_H

#include "base_definitions.h"

struct s_bsp3d;
union point3f;
struct plane3f;
union vector3f;
struct s_structure_bsp_tag;
struct s_structure_portal;

struct s_object_mapping_entry;

/* Each machine controls a run of references. Each reference selects one BSP portal. */
struct s_machine_portal_references
{
	long machine_count;
	s_object_mapping_entry *machines;  /* the range of portal_indices that each placed machine controls */
	byte unknown08[4];
	short *portal_indices;
};

/* Start at node_index (zero for the root). Return the leaf containing point, or NONE outside the level.
   Points on a splitting plane take the front child. */
long __fastcall bsp3d_find_leaf(s_bsp3d *bsp, long node_index, point3f *point);

/* Copy and return plane. k_bsp3d_plane_is_reversed_flag reverses both normal and distance. */
plane3f *__fastcall bsp3d_get_plane(s_bsp3d const *bsp, long plane_index, plane3f *plane);

/* List the loaded BSP's marked clusters in increasing index order. Return the number written, up to
   maximum_count. count receives the total marked, ignoring bits beyond the last cluster. */
short __fastcall structure_clusters_from_bit_vector(
	dword const *bits, short *count, short maximum_count, short *clusters);

/* Before each new search, increment g_cluster_marks_storage.current_cluster_stamp and set
   is_cluster_walk_active until the call returns. Follow portals whose planes the sphere crosses
   and whose projected outlines it overlaps within the margin used by cluster_portal_touches_sphere.
   Return the total reached, including cluster_index, even if only maximum_count entries fit in clusters. */
short __stdcall structure_flood_from_sphere(
	short cluster_index, point3f const *point, real radius, short maximum_count, short *clusters);

/* This search advances the cluster stamp itself. Test portal bounding spheres against the cone
   from point along the unit direction, from zero to maximum_distance along that axis.
   Supply the cosine and sine of the angle from axis to wall. Return the number written, at most
   maximum_count. Optional count receives the total reached, including cluster_index. */
short __fastcall structure_flood_from_cone(
	short cluster_index, real cosine, point3f const *point, vector3f const *direction,
	real maximum_distance, real sine, short maximum_count, short *clusters, short *count);

/* owner supplies the structure's BSP planes. The test treats the portal as a disk around its center.
   Return the distance to its plane inside the disk's projection, or to the rim outside it. */
real __fastcall structure_portal_distance_to_point(
	s_structure_bsp_tag const *owner, s_structure_portal const *disk, point3f const *point);

/* Set sky_index to the cluster's sky or NONE. A cluster without a sky uses the first scenario sky
   if one exists and k_scenario_first_sky_is_default_flag is set. A cluster_index of NONE skips this fallback.
   Return whether the sky has a model. Set found only for a model with a clear color, otherwise
   set it to false and leave clear_color untouched. */
bool __fastcall cluster_get_sky(long cluster_index, long *sky_index, vector3f *clear_color, bool *found);

#endif
