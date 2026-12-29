// @flags /O2 /arch:SSE /Gr
/* The level is divided into clusters, about a room each, which open to each other through flat portals. This file finds
   the clusters that a sphere or a cone reaches through the portals. Start at structure_flood_from_sphere, which calls
   itself for each cluster it enters, or structure_flood_from_cone, which keeps a stack. Both leave a stamp on every
   cluster they visit so that none counts twice. For the sphere the caller starts a new stamp, the cone search does so
   itself.
   The BSP tree divides space with planes. Its leaves identify the cluster at a point.
   The rest are single questions about the level: the leaf of its BSP tree that holds a point, a plane of that tree,
   the clusters marked in a bit vector, the distance to a portal and the sky of a cluster. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "scenario_skies.h"
#include "structure_geometry.h"
#include "layout_checks.h"
#include <math.h>
#include "structure_cluster_portals.h"
#include "vector_dominant_axis.h"
#include "polygon2d_geometry.h"
#include "structure_location.h"
#include "cluster_marks_storage.h"
#include "ai_clumps.h"

enum
{
	k_bsp3d_child_bytes = 3, /* a node stores each child in three bytes */
	k_portal_vertex_limit = 128
};

// Walks the BSP tree from the given node to the leaf that contains the point. Returns NONE outside the level.
// The long read for a child starts one byte before it, and the shift drops that byte and extends the child's
// sign.
// @retail 0x14a280
long bsp3d_find_leaf(s_bsp3d *bsp, long node_index, point3f *point)
{
	do
	{
		s_bsp3d_node *node = &bsp->nodes[node_index & k_bsp3d_leaf_index_mask];
		s_bsp3d_plane *plane = &bsp->planes[node->plane];
		real distance = plane->normal.k * point->z + plane->normal.j * point->y + plane->normal.i * point->x - plane->distance;
		bool side = distance >= 0.0f;

		node_index = *(long *)&node->children[side * (long)k_bsp3d_child_bytes - 1] >> 8;
	}
	while (!(node_index & k_bsp3d_child_is_leaf_flag));

	if (node_index != NONE)
		return node_index & k_bsp3d_leaf_index_mask;
	return NONE;
}

// Copies a plane of the BSP tree to plane and returns that. With k_bsp3d_plane_is_reversed_flag in the index the
// copy faces the other way.
// @retail 0x14a300
plane3f *bsp3d_get_plane(s_bsp3d const *bsp, long plane_index, plane3f *plane)
{
	s_bsp3d_plane *source = &bsp->planes[plane_index & k_bsp3d_plane_index_mask];

	if (plane_index & k_bsp3d_plane_is_reversed_flag)
	{
		plane->i = 0.0f - source->normal.i;
		plane->j = 0.0f - source->normal.j;
		plane->k = 0.0f - source->normal.k;
		plane->d = 0.0f - source->distance;
	}
	else
	{
		// The BSP stores the normal and distance in the same order as plane3f.
		*plane = *(plane3f *)source;
	}
	return plane;
}

s_cluster_marks_storage g_cluster_marks_storage;

/* Returns true if the sphere crosses the portal plane and passes the tests against the portal's
   bounding sphere and projected edges. Supply the loaded BSP. The distance test reads the plane
   from bsp, and the projection reads it from g_structure_bsp3d.
   Mere contact with the plane or bounding sphere fails.
   The projected edge test uses the radius of the sphere's cross section at the portal plane as
   a margin and can accept near misses at corners.
   The number of vertices is not checked against the limit. */
// @retail 0x14a370
bool cluster_portal_touches_sphere(s_structure_bsp_tag const *bsp, point3f const *point, short portal_index, real radius)
{
	s_structure_portal const *portal = &bsp->portals[portal_index];
	// The distance routine takes the same normal and distance together as a plane3f.
	real distance = plane_distance_to_point((plane3f const *)&bsp->bsp->planes[portal->plane_index], point);

	if (radius > (real)fabs(distance))
	{
		vector3f offset;
		real portal_radius;

		vector3d_from_points3d(point, &portal->center, &offset);
		portal_radius = portal->radius + radius;
		if (offset.j * offset.j + offset.i * offset.i + offset.k * offset.k < portal_radius * portal_radius)
		{
			s_bsp3d_plane const *structure_plane = &g_structure_bsp3d->planes[portal->plane_index];
			short axis = vector3f_get_dominant_axis(&structure_plane->normal);
			bool positive = structure_plane->normal.n[axis] > 0.0f;
			point3f projected;
			point2f point2d;
			point2f vertices[k_portal_vertex_limit];
			short i;

			// Dropping the dominant axis gives the portal and the sphere section a common 2D plane.
			projected.x = structure_plane->normal.i * (0.0f - distance) + point->x;
			projected.y = structure_plane->normal.j * (0.0f - distance) + point->y;
			projected.z = structure_plane->normal.k * (0.0f - distance) + point->z;
			point2d.x = projected.n[g_projection_axis_order_table[axis * 2 + positive][0]];
			point2d.y = projected.n[g_projection_axis_order_table[axis * 2 + positive][1]];
			for (i = 0; i < portal->vertex_count; i++)
			{
				point2f *vertex2d = &vertices[i];
				point3f const *vertex = &portal->vertices[i];

				vertex2d->x = vertex->n[g_projection_axis_order_table[axis * 2 + positive][0]];
				vertex2d->y = vertex->n[g_projection_axis_order_table[axis * 2 + positive][1]];
			}
			if (polygon2d_is_point_within_margin(&point2d, (real)sqrt(radius * radius - distance * distance),
				(short)portal->vertex_count, vertices))
				return true;
		}
	}
	return false;
}

// Lists the clusters whose bits are set and returns how many were written. count gets the number of marked
// clusters, including those that did not fit. Bits beyond the last cluster are ignored.
// @retail 0x14a550
short structure_clusters_from_bit_vector(dword const *bits, short *count, short maximum_count, short *clusters)
{
	s_structure_bsp_tag *bsp = g_loaded_level_section;
	short cluster_count = 0;
	long i;

	*count = cluster_count;
	for (i = 0; i < bsp->cluster_count; i++)
	{
		if (bits[i >> (long)k_cluster_word_shift] & (1 << (i & (long)k_cluster_bit_mask)))
		{
			if (cluster_count < maximum_count)
			{
				clusters[cluster_count] = (short)i;
				cluster_count++;
			}
			(*count)++;
		}
	}
	return cluster_count;
}

/* Lists the clusters that a sphere reaches from the given one through the portals, that one included. Returns the
   number of all clusters reached, which can be more than the maximum_count that are written.
   Before the first call the caller raises current_cluster_stamp in g_cluster_marks_storage and sets
   is_cluster_walk_active, which it clears when the call returns. */
// @retail 0x14a5b0
short __stdcall structure_flood_from_sphere(short cluster_index, point3f const *point, real radius,
	short maximum_count, short *clusters)
{
	s_structure_bsp_tag *bsp = g_loaded_level_section;
	s_level_cluster *cluster = &bsp->clusters[cluster_index];
	short count;
	short i;

	if (maximum_count-- > 0)
	{
		*clusters++ = cluster_index;
	}
	if (g_cluster_marks_storage.cluster_visit_stamps[cluster_index] != g_cluster_marks_storage.current_cluster_stamp)
	{
		g_cluster_marks_storage.cluster_visit_stamps[cluster_index] = g_cluster_marks_storage.current_cluster_stamp;
	}
	count = 1;
	for (i = 0; i < cluster->portal_count; i++)
	{
		short portal_index = cluster->portal_indices[i];
		s_structure_portal *portal = &bsp->portals[portal_index];
		short other_cluster = portal->back_cluster_index == cluster_index ? portal->front_cluster_index : portal->back_cluster_index;

		if (g_cluster_marks_storage.cluster_visit_stamps[other_cluster] != g_cluster_marks_storage.current_cluster_stamp &&
			cluster_portal_touches_sphere(bsp, point, portal_index, radius))
		{
			short added = structure_flood_from_sphere(other_cluster, point, radius, maximum_count, clusters);

			clusters += added;
			count += added;
			maximum_count -= added;
		}
	}
	return count;
}

/* Lists the clusters that a cone reaches through portals, including the starting cluster.
   Returns the number written. If supplied, count gets the total reached.
   The portal's bounding sphere must overlap the range from 0 to maximum_distance along the cone's
   axis and pass the test against the sloping wall. Its center can lie up to one radius beyond
   either end. cosine and sine are those of the angle from the axis to the wall. */
// @retail 0x14a6d0
short structure_flood_from_cone(short cluster_index, real cosine, point3f const *point, vector3f const *direction,
	real maximum_distance, real sine, short maximum_count, short *clusters, short *count)
{
	short stack[k_maximum_clusters];
	short stack_count = 0;
	short cluster_count = 0;

	// Mark clusters as they go on the stack so two portals cannot queue the same cluster.
	g_cluster_marks_storage.current_cluster_stamp++;
	g_cluster_marks_storage.is_cluster_walk_active = true;
	if (g_cluster_marks_storage.cluster_visit_stamps[cluster_index] != g_cluster_marks_storage.current_cluster_stamp)
	{
		g_cluster_marks_storage.cluster_visit_stamps[cluster_index] = g_cluster_marks_storage.current_cluster_stamp;
	}
	stack[stack_count++] = cluster_index;
	do
	{
		s_structure_bsp_tag *bsp = g_loaded_level_section;
		short current = stack[--stack_count];
		s_level_cluster *cluster = &bsp->clusters[current];

		// Keep walking after the output fills so the caller can learn the full count.
		if (cluster_count < maximum_count)
		{
			clusters[cluster_count] = current;
		}
		cluster_count++;

		// Follow each portal to the cluster on its opposite side.
		for (short i = 0; i < cluster->portal_count; i++)
		{
			short *portal_indices = cluster->portal_indices;
			s_structure_portal *portals = bsp->portals;
			s_structure_portal *portal = &portals[portal_indices[i]];
			short other_cluster = portal->back_cluster_index;

			if (other_cluster == current)
			{
				other_cluster = portal->front_cluster_index;
			}
			if (g_cluster_marks_storage.cluster_visit_stamps[other_cluster] != g_cluster_marks_storage.current_cluster_stamp)
			{
				vector3f offset;
				real axial_distance;
				real radius = portal->radius;

				// Test the sphere against the ends of the cone, then its sloping wall. The wall test is this one
				// squared: distance from the axis * cosine <= axial_distance * sine + radius.
				vector3d_from_points3d(point, &portal->center, &offset);
				axial_distance = direction->k * offset.k + direction->j * offset.j + direction->i * offset.i;
				if (axial_distance >= 0.0f - radius && radius + maximum_distance >= axial_distance &&
					(radius * sine * 2.0f + axial_distance) * axial_distance + radius * radius >= length_sq3f(&offset) * cosine * cosine)
				{
					g_cluster_marks_storage.cluster_visit_stamps[other_cluster] = g_cluster_marks_storage.current_cluster_stamp;
					stack[stack_count++] = other_cluster;
				}
			}
		}
	}
	while (stack_count > 0);

	g_cluster_marks_storage.is_cluster_walk_active = false;
	if (count)
	{
		*count = cluster_count;
	}
	if (cluster_count > maximum_count)
	{
		cluster_count = maximum_count;
	}
	return cluster_count;
}

/* Returns the distance from a point to a portal, treated as a disk around its center.
   If the point projects inside the disk or onto its rim, the distance is the distance to the plane.
   Otherwise it is the distance to the rim. The parts of the dot product are added one by one
   to match the original's code. */
// @retail 0x14b240
real structure_portal_distance_to_point(s_structure_bsp_tag const *owner, s_structure_portal const *disk, point3f const *point)
{
	s_bsp3d_plane const *plane = &owner->bsp->planes[disk->plane_index];
	vector3f offset;
	vector3f projection;
	real signed_plane_distance;
	real height;
	real result;

	vector3d_from_points3d(&disk->center, point, &offset);
	signed_plane_distance = dot3f(&plane->normal, &offset);
	projection.i = plane->normal.i * signed_plane_distance;
	projection.j = plane->normal.j * signed_plane_distance;
	projection.k = plane->normal.k * signed_plane_distance;

	// Removing the normal component leaves the offset from the center in the plane of the disk.
	// height recovers the signed distance to the plane.
	vector3f &planar = offset;
	planar.i -= projection.i;
	planar.j -= projection.j;
	planar.k -= projection.k;
	height = projection.j * plane->normal.j;
	height += projection.k * plane->normal.k;
	height += projection.i * plane->normal.i;
	real disk_offset_squared = length_sq3f(&offset);
	if (disk->radius * disk->radius >= disk_offset_squared)
	{
		result = (real)fabs(height);
	}
	else
	{
		result = (real)sqrt((sqrt(disk_offset_squared) - disk->radius) * (sqrt(disk_offset_squared) - disk->radius) + height * height);
	}
	return result;
}

// Finds the sky of a cluster and returns whether it has a model to draw. If the cluster has no sky,
// it uses the first sky only when the scenario allows it. has_clear_color says whether the sky also supplies a clear color,
// which a view takes as its background color.
// @retail 0x14b360
bool cluster_get_sky(long cluster_index, long *sky_index, vector3f *clear_color, bool *has_clear_color)
{
	bool result = false;
	s_loaded_scenario *scenario = g_scenario;

	*has_clear_color = result;
	*sky_index = NONE;

	if (cluster_index != NONE)
	{
		*sky_index = g_loaded_level_section->clusters[cluster_index].sky_index;
		if (*sky_index == NONE && (scenario->flags & k_scenario_first_sky_is_default_flag) && scenario->sky_count > 0)
		{
			*sky_index = 0;
		}

		s_sky_tag *sky = scenario_sky_at_index((short)*sky_index);

		if (sky && sky->render_model_index != NONE)
		{
			result = true;
			if (sky->flags & k_sky_has_clear_color_flag)
			{
				*clear_color = sky->clear_color;
				*has_clear_color = result;
			}
		}
	}
	return result;
}
