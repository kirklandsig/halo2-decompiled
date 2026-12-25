/* The clusters into which the level is divided and the portals between them: the leaf that holds a point,
   the clusters that a sphere or a cone reaches through the portals, the distance to a portal, and a
   cluster's sky. */

#ifndef STRUCTURE_CLUSTER_PORTALS_H
#define STRUCTURE_CLUSTER_PORTALS_H

#include "base_definitions.h"

struct s_bsp3d;
union point3f;
struct plane3f;
union vector3f;
struct s_structure_bsp_planes_view;
struct s_bsp3d_disk;

/* Walks down the bsp from a node to the leaf that holds the point. Returns NONE when the point is outside.
   The long read for a child starts one byte before it, and the shift drops that byte and extends the
   child's sign. */
long __fastcall bsp3d_find_leaf(s_bsp3d *bsp, long index, point3f *point);

/* Copies a plane of the bsp. Bit 15 of the index asks for the plane turned the other way. */
plane3f *__fastcall bsp3d_get_plane(s_bsp3d const *bsp, long plane_index, plane3f *plane);

/* Lists the clusters whose bits are set and returns how many were written. count gets the number of all
   set bits, including those that did not fit. */
short __fastcall structure_clusters_from_bit_vector(
	dword const *bits, short *count, short maximum_count, short *clusters);

/* Lists the clusters that a sphere reaches from the given one through their portals. */
short __stdcall structure_flood_from_sphere(
	short cluster_index, point3f const *point, real radius, short maximum_count, short *clusters);

/* Follows portals whose bounding spheres pass the cone test and overlap the axial range from 0 to
   maximum_distance. cosine and scale give the cosine and sine of the angle from the axis to the cone
   wall. */
short __fastcall structure_flood_from_cone(
	short cluster_index, real cosine, point3f const *point, vector3f const *direction,
	real maximum_distance, real scale, short maximum_count, short *clusters, short *count);

real __fastcall structure_portal_distance_to_point(
	s_structure_bsp_planes_view const *owner, s_bsp3d_disk const *disk, point3f const *point);

/* Finds the sky of a cluster: its own or, if it has none and flag 2 of the scenario is set, the first one. */
bool __fastcall cluster_get_sky(long cluster_index, long *sky_index, vector3f *vector, bool *found);

#endif
