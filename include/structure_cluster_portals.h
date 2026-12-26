/* The level's BSP divides space into leaves and clusters. Portals connect clusters for sphere and cone
   searches, sound and visibility. A cluster also selects the sky behind the level. */

#ifndef STRUCTURE_CLUSTER_PORTALS_H
#define STRUCTURE_CLUSTER_PORTALS_H

#include "base_definitions.h"

struct s_bsp3d;
union point3f;
struct plane3f;
union vector3f;
struct s_structure_bsp_planes_view;
struct s_bsp3d_disk;

/* Start at node_index (zero for the root). Return the leaf containing point, or NONE outside the level.
   Points on a splitting plane take the front child. */
long __fastcall bsp3d_find_leaf(s_bsp3d *bsp, long node_index, point3f *point);

/* Copy and return plane. k_bsp3d_plane_is_reversed_flag reverses both normal and distance. */
plane3f *__fastcall bsp3d_get_plane(s_bsp3d const *bsp, long plane_index, plane3f *plane);

/* Lists the clusters whose bits are set and returns how many were written. count gets the number of all
   set bits, including those that did not fit. */
short __fastcall structure_clusters_from_bit_vector(
	dword const *bits, short *count, short maximum_count, short *clusters);

/* Advance current_cluster_stamp before the first call. Follow portals touched by the sphere at point.
   Return the total reached, including cluster_index, even if only maximum_count entries fit in clusters. */
short __stdcall structure_flood_from_sphere(
	short cluster_index, point3f const *point, real radius, short maximum_count, short *clusters);

/* Test portal bounding spheres from point along the unit direction up to maximum_distance.
   Supply the cosine and sine of the angle from axis to wall. Return the number written, at most
   maximum_count. Optional count receives the total reached, including cluster_index. */
short __fastcall structure_flood_from_cone(
	short cluster_index, real cosine, point3f const *point, vector3f const *direction,
	real maximum_distance, real sine, short maximum_count, short *clusters, short *count);

/* Return the shortest distance to the portal treated as a disk on its BSP plane. */
real __fastcall structure_portal_distance_to_point(
	s_structure_bsp_planes_view const *owner, s_bsp3d_disk const *disk, point3f const *point);

/* Set sky_index to the cluster's sky or NONE. A valid cluster may use the scenario's first sky as a fallback.
   Return whether the sky has a model. Set found only for a model with a clear color, otherwise
   set it to false and leave clear_color untouched. */
bool __fastcall cluster_get_sky(long cluster_index, long *sky_index, vector3f *clear_color, bool *found);

#endif
