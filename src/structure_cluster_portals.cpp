#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "scenario_skies.h"
#include <math.h>

// @flags /O2 /arch:SSE /Gr

/* a bsp3d: nodes of 8 bytes (a plane index and two 24-bit child indices,
   whose bit 23 marks a leaf) and planes of 16 bytes */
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

// Walks down the bsp from a node to the leaf that holds the point; returns -1 when it is outside.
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

/* a structure bsp's portals (0x24 bytes each) and clusters (0xb0 bytes
   each), as the cluster flood fill reads them */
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

/* the structure bsp's collision bsp (structure_location.cpp) */
extern s_bsp3d *g_structure_bsp3d;

/* the flood fill's pass, and the pass that last reached each cluster
   (decal_cluster_spread.cpp) */
#include "cluster_marks_storage.h"

s_cluster_marks_storage g_cluster_marks_storage;

short vector3f_get_dominant_axis(vector3f const *v);
bool polygon2d_is_point_within_margin(point2f const *point, real radius, short count, point2f const *points);

/* whether a sphere reaches through a portal */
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

/* the clusters a sphere reaches from one, through their portals */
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


/* the clusters a cone reaches from one, through their portals: a portal
   counts when its sphere is within the distance along the direction and
   inside the cone (whose cosine is given) */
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

/* the fields of a structure bsp's clusters (0xb0 bytes each) read here */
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

struct s_sky_view
{
	byte unknown00[4];
	long render_model_index;
	byte unknown08[8];
	byte flags;
	byte unknown11[0xa0 - 0x11];
	vector3f vector;
};

/* a disk around a point, in the plane of one of the bsp's planes */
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

/* the distance from a point to a disk */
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

// Matched once the sky lookup went through sky_surface_data (scenario_skies.h,
// shared with object_lighting_sample_sky): written out in the body (flat or nested range test,
// count local, NULL-preset sky pointer, tag test outside the cluster block, an
// accessor for the count) the NONE preset was jump-threaded and the count
// folded into a memory compare, 44 every time.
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
