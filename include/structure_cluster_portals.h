/* Answers questions about the clusters of the level: which of them a sphere or a cone reaches, how far away a
   portal is, which sky a cluster has and which leaf of the BSP tree holds a point. It also has the record of
   the portals that machines control.
   The level's BSP tree divides space into leaves, which are grouped into clusters, about a room each. Clusters
   open to each other through portals. Sphere and cone searches, sound and visibility go from cluster to
   cluster through them. A cluster also selects the sky behind the level. */

#ifndef STRUCTURE_CLUSTER_PORTALS_H
#define STRUCTURE_CLUSTER_PORTALS_H

#include "base_definitions.h"

struct s_bsp3d;
union point3f;
struct plane3f;
union vector3f;
struct s_structure_bsp_tag;
struct s_structure_portal;

struct s_machine_portal_range;

/* The portals that machines such as doors open and close. Each machine has a run of portal_indices. */
struct s_machine_portal_references
{
	long machine_count;
	s_machine_portal_range *machines;  /* the range of portal_indices that each placed machine controls */
	byte unknown08[4];
	short *portal_indices;
};

/* Return the leaf containing point, or NONE outside the level. The walk starts at node_index, zero for
   the root. Points on a splitting plane take the front child. */
long __fastcall bsp3d_find_leaf(s_bsp3d *bsp, long node_index, point3f *point);

/* Copy the BSP plane selected by plane_index into plane and return its address.
   k_bsp3d_plane_is_reversed_flag in the index reverses both the normal and the distance. */
plane3f *__fastcall bsp3d_get_plane(s_bsp3d const *bsp, long plane_index, plane3f *plane);

/* List the clusters whose bits are set in bits, in increasing index order. Return the number written,
   up to maximum_count. count receives the total set, ignoring bits beyond the last cluster of the loaded BSP. */
short __fastcall structure_clusters_from_bit_vector(
	dword const *bits, short *count, short maximum_count, short *clusters);

/* List the clusters that a sphere reaches from cluster_index through the portals. Return the total
   reached, including cluster_index, even if only maximum_count entries fit in clusters.
   Before each new search, increment g_cluster_marks_storage.current_cluster_stamp and set
   is_cluster_walk_active until the call returns. The sphere must cross the portal plane and overlap
   the portal's bounding sphere. cluster_portal_touches_sphere tests each projected edge with a margin
   equal to the radius of the sphere's cross section at the plane. A near miss at a corner can count. */
short __stdcall structure_flood_from_sphere(
	short cluster_index, point3f const *point, real radius, short maximum_count, short *clusters);

/* List the clusters that a cone reaches from cluster_index through the portals. Return the number
   written, at most maximum_count. Optional count receives the total reached, including cluster_index.
   The cone starts at point and opens along the unit direction, up to maximum_distance along that
   axis. Supply the cosine and sine of the angle from axis to wall. The search tests the portal's
   bounding sphere separately against the ends of the cone and its sloping wall. It can accept a
   sphere that misses the rim. This search advances the cluster stamp itself. */
short __fastcall structure_flood_from_cone(
	short cluster_index, real cosine, point3f const *point, vector3f const *direction,
	real maximum_distance, real sine, short maximum_count, short *clusters, short *count);

/* Return the distance from point to the portal, taken as a disk around its center: to its plane if
   the point projects into the disk, otherwise to the rim. owner supplies the structure's BSP planes. */
real __fastcall structure_portal_distance_to_point(
	s_structure_bsp_tag const *owner, s_structure_portal const *disk, point3f const *point);

/* Set sky_index to the cluster's sky or NONE, and return whether that sky has a model.
   A cluster without a sky uses the first scenario sky if one exists and
   k_scenario_first_sky_is_default_flag is set. A cluster_index of NONE skips this fallback.
   has_clear_color is true only for a model with a clear color, which a view takes as its background color.
   When has_clear_color is false, clear_color stays untouched. */
bool __fastcall cluster_get_sky(long cluster_index, long *sky_index, vector3f *clear_color, bool *has_clear_color);

#endif
