// @flags /O2 /arch:SSE /Gr
/* The clusters into which the level is divided and the portals between them: the leaf that holds a point, the
   clusters that a sphere or a cone reaches through the portals, the distance to a portal, and a cluster's
   sky. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "scenario_skies.h"
#include <math.h>

/* A bsp of space. A node holds the index of its plane and two children of 24 bits, first the one behind the
   plane, then the one in front of it. Bit 23 marks a child that is a leaf. */
struct s_bsp3d_node
{
	short plane;
	byte children[6];
};

struct s_bsp3d_plane
{
	vector3f normal;
	real distance;
};

struct s_bsp3d
{
	byte unknown00[4];
	s_bsp3d_node *nodes;
	byte unknown08[4];
	s_bsp3d_plane *planes;
};

// Walks down the bsp from a node to the leaf that holds the point. Returns NONE when the point is outside.
// The long read for a child starts one byte before it, and the shift drops that byte and extends the child's
// sign.
// @retail 0x14a280
long bsp3d_find_leaf(s_bsp3d *bsp, long index, point3f *point)
{
	do
	{
		s_bsp3d_node *node = &bsp->nodes[index & 0x7fffff];
		s_bsp3d_plane *plane = &bsp->planes[node->plane];
		real distance = plane->normal.k * point->z + plane->normal.j * point->y + plane->normal.i * point->x - plane->distance;
		bool side = distance >= 0.0f;

		index = *(long *)&node->children[side * 3 - 1] >> 8;
	}
	while (!(index & 0x800000));

	if (index != NONE)
		return index & 0x7fffff;
	return NONE;
}

// Copies a plane of the bsp. Bit 15 of the index asks for the plane turned the other way.
// @retail 0x14a300
plane3f *bsp3d_get_plane(s_bsp3d const *bsp, long plane_index, plane3f *plane)
{
	s_bsp3d_plane *source = &bsp->planes[plane_index & 0x7fff];

	if (plane_index & 0x8000)
	{
		plane->i = 0.0f - source->normal.i;
		plane->j = 0.0f - source->normal.j;
		plane->k = 0.0f - source->normal.k;
		plane->d = 0.0f - source->distance;
	}
	else
	{
		*plane = *(plane3f *)source;
	}
	return plane;
}

/* The portals and clusters of a structure bsp, as read here. A portal is a flat polygon between two clusters,
   and center and radius are its bounding sphere. A cluster lists the indices of its portals. */
struct s_structure_portal
{
	short front_cluster;
	short back_cluster;
	long plane_index;
	point3f center;
	real radius;
	byte unknown18[4];
	long vertex_count;
	point3f *vertices;
};

struct s_structure_cluster_portals
{
	byte unknown00[0x8c];
	long portal_count;
	short *portal_indices;
	byte unknown94[0xb0 - 0x94];
};

struct s_structure_bsp_portals_view
{
	byte unknown00[0x18];
	s_bsp3d *bsp_tree;
	byte unknown1c[0x60 - 0x1c];
	s_structure_portal *portals;
	byte unknown64[0xa0 - 0x64];
	s_structure_cluster_portals *clusters;
};

/* the collision bsp of the loaded structure (structure_location.cpp) */
extern s_bsp3d *g_structure_bsp3d;

/* the stamps that keep a walk from visiting a cluster twice */
#include "cluster_marks_storage.h"

s_cluster_marks_storage g_cluster_marks_storage;

short vector3f_get_dominant_axis(vector3f const *v);
bool polygon2d_is_point_within_margin(point2f const *point, real radius, short count, point2f const *points);

/* Tells whether a sphere reaches through a portal: the circle that the portal's plane cuts out of the sphere
   has to touch the polygon. Polygon and circle are compared in two dimensions, without the axis that the
   plane faces most. There is room for 128 corners, which is not checked. */
// @retail 0x14a370
bool cluster_portal_touches_sphere(s_structure_bsp_portals_view const *bsp, point3f const *point, short portal_index, real radius)
{
	s_structure_portal const *portal = &bsp->portals[portal_index];
	real distance = plane_distance_to_point((plane3f const *)&bsp->bsp_tree->planes[portal->plane_index], point);

	if (radius > (real)fabs(distance))
	{
		vector3f offset;
		real portal_radius;

		vector3d_from_points3d(point, &portal->center, &offset);
		portal_radius = portal->radius + radius;
		if (offset.j * offset.j + offset.i * offset.i + offset.k * offset.k < portal_radius * portal_radius)
		{
			plane3f const *structure_plane = (plane3f const *)&g_structure_bsp3d->planes[portal->plane_index];
			short axis = vector3f_get_dominant_axis(&structure_plane->n);
			bool positive = structure_plane->n.n[axis] > 0.0f;
			point3f projected;
			point2f point2d;
			point2f vertices[0x80];
			short i;

			projected.x = structure_plane->i * (0.0f - distance) + point->x;
			projected.y = structure_plane->j * (0.0f - distance) + point->y;
			projected.z = structure_plane->k * (0.0f - distance) + point->z;
			point2d.x = projected.n[g_projection_axis_order_table[axis * 2 + positive][0]];
			point2d.y = projected.n[g_projection_axis_order_table[axis * 2 + positive][1]];
			for (i = 0; i < portal->vertex_count; i++)
			{
				point2f *vertex2d = &vertices[i];
				point3f const *vertex = &portal->vertices[i];

				vertex2d->x = vertex->n[g_projection_axis_order_table[axis * 2 + positive][0]];
				vertex2d->y = vertex->n[g_projection_axis_order_table[axis * 2 + positive][1]];
			}
			if (polygon2d_is_point_within_margin(&point2d, (real)sqrt(radius * radius - distance * distance), (short)portal->vertex_count, vertices))
				return true;
		}
	}
	return false;
}

// Lists the clusters whose bits are set and returns how many were written. count gets the number of all set
// bits, including those that did not fit.
// @retail 0x14a550
short structure_clusters_from_bit_vector(dword const *bits, short *count, short maximum_count, short *clusters)
{
	s_match_globals *bsp = g_loaded_level_section;
	short cluster_count = 0;
	long i;

	*count = cluster_count;
	for (i = 0; i < bsp->list_count; i++)
	{
		if (bits[i >> 5] & (1 << (i & 0x1f)))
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

/* Lists the clusters that a sphere reaches from the given one through their portals. The caller starts the
   walk by raising current_cluster_stamp in g_cluster_marks_storage. Returns the number of all clusters
   reached, which can be more than the maximum_count that are written. */
// @retail 0x14a5b0
short __stdcall structure_flood_from_sphere(short cluster_index, point3f const *point, real radius, short maximum_count, short *clusters)
{
	s_structure_bsp_portals_view *bsp = (s_structure_bsp_portals_view *)g_loaded_level_section;
	s_structure_cluster_portals *cluster = &bsp->clusters[cluster_index];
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
		short other_cluster = portal->front_cluster == cluster_index ? portal->back_cluster : portal->front_cluster;

		if (g_cluster_marks_storage.cluster_visit_stamps[other_cluster] != g_cluster_marks_storage.current_cluster_stamp && cluster_portal_touches_sphere(bsp, point, portal_index, radius))
		{
			short added = structure_flood_from_sphere(other_cluster, point, radius, maximum_count, clusters);

			clusters += added;
			count += added;
			maximum_count -= added;
		}
	}
	return count;
}

/* Lists the clusters that a cone reaches from the given one through their portals. A portal counts when its
   bounding sphere touches the cone and begins no farther along the direction than maximum_distance. cosine
   and scale are the cosine and the sine of the cone's angle. Returns how many were written; count, if given,
   gets the number of all clusters reached. */
// @retail 0x14a6d0
short structure_flood_from_cone(short cluster_index, real cosine, point3f const *point, vector3f const *direction,
	real maximum_distance, real scale, short maximum_count, short *clusters, short *count)
{
	short stack[0x200];
	short stack_count = 0;
	short cluster_count = 0;

	g_cluster_marks_storage.current_cluster_stamp++;
	g_cluster_marks_storage.is_cluster_walk_active = true;
	if (g_cluster_marks_storage.cluster_visit_stamps[cluster_index] != g_cluster_marks_storage.current_cluster_stamp)
	{
		g_cluster_marks_storage.cluster_visit_stamps[cluster_index] = g_cluster_marks_storage.current_cluster_stamp;
	}
	stack[stack_count++] = cluster_index;
	do
	{
		s_structure_bsp_portals_view *bsp = (s_structure_bsp_portals_view *)g_loaded_level_section;
		short current = stack[--stack_count];
		s_structure_cluster_portals *cluster = &bsp->clusters[current];

		if (cluster_count < maximum_count)
		{
			clusters[cluster_count] = current;
		}
		cluster_count++;
		for (short i = 0; i < cluster->portal_count; i++)
		{
			short *portal_indices = cluster->portal_indices;
			s_structure_portal *portals = bsp->portals;
			s_structure_portal *portal = &portals[portal_indices[i]];
			short other_cluster = portal->front_cluster;

			if (other_cluster == current)
			{
				other_cluster = portal->back_cluster;
			}
			if (g_cluster_marks_storage.cluster_visit_stamps[other_cluster] != g_cluster_marks_storage.current_cluster_stamp)
			{
				vector3f offset;
				real distance;
				real radius = portal->radius;

				vector3d_from_points3d(point, &portal->center, &offset);
				distance = direction->k * offset.k + direction->j * offset.j + direction->i * offset.i;
				if (distance >= 0.0f - radius && radius + maximum_distance >= distance &&
					(radius * scale * 2.0f + distance) * distance + radius * radius >= length_sq3f(&offset) * cosine * cosine)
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

/* a cluster's sky, an index into the skies of the scenario */
struct s_cluster_view
{
	byte unknown00[0x6e];
	char sky_index;
	byte unknown6f[0xb0 - 0x6f];
};

struct s_structure_bsp_clusters_view
{
	byte unknown00[0xa0];
	s_cluster_view *clusters;
};

/* A sky tag. Bit 0x20 of flags says that it has the color in vector. */
struct s_sky_view
{
	byte unknown00[4];
	long render_model_index;
	byte unknown08[8];
	byte flags;
	byte unknown11[0xa0 - 0x11];
	vector3f vector;
};

/* a portal, read as a disk around its center */
struct s_bsp3d_disk
{
	byte unknown00[4];
	long plane_index;
	point3f center;
	real radius;
};

struct s_structure_bsp_planes_view
{
	byte unknown00[0x18];
	s_bsp3d *bsp;
};

/* Returns the distance from a point to a portal, taking the portal as a disk. The parts of the dot product
   are added one by one to match the original's code. */
// @retail 0x14b240
real structure_portal_distance_to_point(s_structure_bsp_planes_view const *owner, s_bsp3d_disk const *disk, point3f const *point)
{
	s_bsp3d_plane const *plane = &owner->bsp->planes[disk->plane_index];
	vector3f offset;
	vector3f projection;
	real distance;
	real height;
	real result;

	vector3d_from_points3d(&disk->center, point, &offset);
	distance = dot3f(&plane->normal, &offset);
	projection.i = plane->normal.i * distance;
	projection.j = plane->normal.j * distance;
	projection.k = plane->normal.k * distance;
	vector3f &planar = offset;
	planar.i -= projection.i;
	planar.j -= projection.j;
	planar.k -= projection.k;
	height = projection.j * plane->normal.j;
	height += projection.k * plane->normal.k;
	height += projection.i * plane->normal.i;
	distance = length_sq3f(&offset);
	if (disk->radius * disk->radius >= distance)
	{
		result = (real)fabs(height);
	}
	else
	{
		result = (real)sqrt((sqrt(distance) - disk->radius) * (sqrt(distance) - disk->radius) + height * height);
	}
	return result;
}

// Finds the sky of a cluster: its own or, if it has none and flag 2 of the scenario is set, the first one.
// Returns whether that sky has a model to draw. Only if it does and has a color of its own, vector gets the
// color and found is set.
// @retail 0x14b360
bool cluster_get_sky(long cluster_index, long *sky_index, vector3f *vector, bool *found)
{
	bool result = false;
	s_scenario_skies_view *scenario = (s_scenario_skies_view *)g_scenario;

	*found = result;
	*sky_index = NONE;

	if (cluster_index != NONE)
	{
		*sky_index = ((s_structure_bsp_clusters_view *)g_loaded_level_section)->clusters[cluster_index].sky_index;
		if (*sky_index == NONE && (scenario->flags & 2) && scenario->sky_count > 0)
		{
			*sky_index = 0;
		}

		s_sky_view *sky = (s_sky_view *)sky_surface_data((short)*sky_index);

		if (sky && sky->render_model_index != NONE)
		{
			result = true;
			if (sky->flags & 0x20)
			{
				*vector = sky->vector;
				*found = result;
			}
		}
	}
	return result;
}
