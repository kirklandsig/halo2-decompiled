// @flags /O2 /arch:SSE /Gr
/* Placing decals, the pictures that lie over the surfaces of a level. It finds the surface at a point, picks
   the size, the turn and the sprite, and cuts the rectangle of the decal against the faces it covers. The tag
   decides whether it is folded over edges and whether another decal is chained to it. */

#include "base_definitions.h"
#include "vector_products.h"
#include "vector2f_products.h"
#include "segment_sphere.h"
#include "real_math_types.h"
#include "normalize3d.h"
#include <float.h>
#include "globals.h"
#include "bitmap_texture_fetch.h"
#include "matrix_products.h"
#include <string.h>
#include <math.h>

#include "cluster_marks_storage.h"
short __stdcall structure_flood_from_sphere(short cluster_index, point3f const *point, real radius, short maximum_count, short *clusters);

/* a cluster of the structure as this file reads it: the indices of the instances in it */
struct s_decal_cluster_instances
{
	byte unknown00[0x98];
	long count;
	short *indices;
	byte unknowna0[0x10];
};

/* An instance of the level's geometry (0x58 bytes). It starts with its transform, and center and radius are
   its bounding sphere. */
struct s_decal_target_instance
{
	byte unknown00[0x34];
	short mesh_index;
	byte unknown36[6];
	point3f center;
	real radius;
	byte unknown4c[0xc];
};

struct s_decal_instance_tables
{
	byte unknown00[0xa0];
	s_decal_cluster_instances *clusters;
	byte unknowna4[0x98];
	byte *meshes;
	byte unknown140[4];
	s_decal_target_instance *bounds;
};

// Lists the instances of the level's geometry whose bounding spheres touch a sphere, leaving out one given
// instance (or none, for NONE). It only looks in the clusters that the sphere reaches from the given one.
// @retail 0x17e490
long decal_find_nearby_instances(long excluded, short cluster_index, point3f const *point, real radius, long maximum_count, s_decal_target_instance **output)
{
	short clusters[512];
	short count = 0;
	if (cluster_index != NONE)
	{
		if (radius > 0.0f)
		{
			g_cluster_marks_storage.current_cluster_stamp++;
			g_cluster_marks_storage.is_cluster_walk_active = true;
			count = structure_flood_from_sphere(cluster_index, point, radius, 512, clusters);
			g_cluster_marks_storage.is_cluster_walk_active = false;
		}
		else
		{
			count = 1;
			clusters[0] = cluster_index;
		}
	}
	if (count > 512)
		count = 512;
	long cluster_count = count;
	long result = 0;
	dword visited[32];
	memset(visited, 0, sizeof(visited));
	if (excluded != NONE)
		visited[excluded >> 5] |= 1 << (excluded & 31);
	for (long i = 0; i < cluster_count; ++i)
	{
		s_decal_cluster_instances *cluster = &((s_decal_instance_tables *)g_loaded_level_section)->clusters[clusters[i]];
		for (long j = 0; j < cluster->count; ++j)
		{
			long index = cluster->indices[j];
			dword bit = 1 << (index & 31);
			if (!(visited[index >> 5] & bit) && result < maximum_count)
			{
				s_decal_target_instance *bound = &((s_decal_instance_tables *)g_loaded_level_section)->bounds[index];
				real total_radius = bound->radius + radius;
				real x = point->x - bound->center.x;
				real y = point->y - bound->center.y;
				real z = point->z - bound->center.z;
				real distance = x * x;
				distance += z * z;
				distance += y * y;
				if (distance <= total_radius * total_radius)
				{
					output[result++] = bound;
					visited[index >> 5] |= bit;
				}
			}
		}
	}
	return result;
}

/* a face of a collision mesh; the first of its attribute bytes holds the surface flags */
struct s_decal_mesh_face
{
	short plane_index;
	word first_edge;
	byte surface_attributes[4];
};

/* The rectangle of a decal in space. The corners and the two edges from the first corner are flattened along
   axis, the main axis of the plane; positive tells whether the plane faces the positive way along it. */
struct s_decal_projection_quad
{
	transform4x3f matrix;
	box2f bounds;
	plane3f plane;
	short axis;
	bool positive;
	byte unknown57;
	point2f corners[4];
	vector2f edges[2];
	real inverse_determinant;
};

short vector3f_get_dominant_axis(vector3f const *v);

inline void point2f_set(point2f *point, real x, real y);

/* the corner at (bounds[x], bounds[y]) on the plane of the matrix's forward and left axes */
PRIVATE inline real *decal_quad_get_corner(transform4x3f const *matrix, real const *bounds, long x, long y, real *point)
{
	point[0] = matrix->forward.i * bounds[x] + matrix->left.i * bounds[y] + matrix->position.x;
	point[1] = matrix->left.j * bounds[y] + matrix->forward.j * bounds[x] + matrix->position.y;
	point[2] = matrix->forward.k * bounds[x] + matrix->left.k * bounds[y] + matrix->position.z;
	return point;
}

/* leaves out the axis the plane faces: the other two coordinates, in the order of
   g_projection_axis_order_table */
inline void decal_flatten_point(real const *point, short axis, bool side, point2f *out)
{
	point2f_set(out, point[g_projection_axis_order_table[axis * 2 + side][0]], point[g_projection_axis_order_table[axis * 2 + side][1]]);
}

// Builds the decal rectangle from bounds (x0, x1, y0, y1). The inverse determinant converts flattened
// points to texture coordinates. It is zero if either flattened edge has squared length at most 0.0001.
// @retail 0x17d9a0
void decal_quad_build(transform4x3f const *matrix, real const *bounds, s_decal_projection_quad *quad)
{
	real point[3];
	quad->matrix = *matrix;
	quad->bounds = *(box2f const *)bounds;
	plane3f_from_normal_and_point(&quad->plane, &matrix->up, &matrix->position);
	quad->axis = vector3f_get_dominant_axis(&quad->plane.n);
	quad->positive = ((real const *)&quad->plane.n)[quad->axis] > 0.0f;
	decal_flatten_point(decal_quad_get_corner(matrix, bounds, 0, 2, point), quad->axis, quad->positive, &quad->corners[0]);
	decal_flatten_point(decal_quad_get_corner(matrix, bounds, 1, 2, point), quad->axis, quad->positive, &quad->corners[1]);
	decal_flatten_point(decal_quad_get_corner(matrix, bounds, 1, 3, point), quad->axis, quad->positive, &quad->corners[2]);
	decal_flatten_point(decal_quad_get_corner(matrix, bounds, 0, 3, point), quad->axis, quad->positive, &quad->corners[3]);
	vector2d_from_points2d(&quad->corners[0], &quad->corners[1], (point2f *)&quad->edges[0]);
	vector2d_from_points2d(&quad->corners[0], &quad->corners[3], (point2f *)&quad->edges[1]);
	if (quad->edges[0].i * quad->edges[0].i + quad->edges[0].j * quad->edges[0].j > 0.0001f &&
		quad->edges[1].i * quad->edges[1].i + quad->edges[1].j * quad->edges[1].j > 0.0001f)
		quad->inverse_determinant = 1.0f / cross_product2d(&quad->edges[0], &quad->edges[1]);
	else
		quad->inverse_determinant = 0.0f;
}

/* An edge between two faces. A face goes round its edges by next_edges, with index 1 where it is faces[1]. */
struct s_decal_mesh_edge
{
	word vertices[2];
	word next_edges[2];
	short faces[2];
};

struct s_decal_mesh_vertex
{
	point3f position;
	byte unknown0c[4];
};

struct s_decal_mesh_view
{
	byte unknown00[0xc];
	plane3f const *planes;
	byte unknown10[0x18];
	long face_count;
	s_decal_mesh_face const *faces;
	long edge_count;
	s_decal_mesh_edge const *edges;
	long vertex_count;
	s_decal_mesh_vertex const *vertices;
};

// Returns the smallest distance from the vertices of a mesh face to a plane.
// @retail 0x17d900
real mesh_face_distance_to_plane(s_decal_mesh_view const *mesh, long face_index, plane3f const *plane)
{
	s_decal_mesh_face const *face = &mesh->faces[face_index];
	real minimum = FLT_MAX;
	long edge_index = face->first_edge;
	s_decal_mesh_face const *first_face = face;

	do
	{
		s_decal_mesh_edge const *edge = &mesh->edges[edge_index];
		bool reverse = edge->faces[1] == face_index;
		real distance = (real)fabs(plane_distance_to_point(plane, &mesh->vertices[edge->vertices[!reverse]].position));

		if (!(distance > minimum))
			minimum = distance;
		edge_index = edge->next_edges[reverse];
	} while (edge_index != first_face->first_edge);
	return minimum;
}

struct s_decal_clipped_vertex
{
	point3f position;
	point2f texture;
};

/* the polygons a decal was cut into: their vertices one after the other, and the size of each */
struct s_decal_clipped_polygons
{
	s_decal_clipped_vertex vertices[1024];
	short vertex_count;
	short polygon_sizes[1024];
	short polygon_count;
};

/* Angles are in degrees. Direct projection needs an angle at most maximum_angle and a vertex less than
   5 percent of the radius from the decal plane. Other faces within adjacent_angle are candidates for
   folding when flag 1 is set. The edge search uses the decal radius multiplied by radius_scale. */
struct s_decal_wrap_settings
{
	real maximum_angle;
	real adjacent_angle;
	real radius_scale;
	long flags;
};

/* by the mode in the decal's tag, the short at +2 */
PRIVATE s_decal_wrap_settings const g_decal_wrap_settings_table[4] =
{
	{ 40.0f, 110.0f, 1.5f, 1 },
	{ 40.0f, 110.0f, 1.5f, 1 },
	{ 40.0f, 110.0f, 1.5f, 1 },
	{ 10.0f, 10.0f, 1.5f, 0 }
};

/* the polygon that is being cut and the result, which change places with each edge */
point2f g_decal_clip_polygons[2][12];

struct s_bsp3d;
struct plane2f { vector2f n; real d; };
plane3f *bsp3d_get_plane(s_bsp3d const *bsp, long plane_index, plane3f *plane);
real unit_vector3f_angle_between(vector3f const *a, vector3f const *b);
real *plane_unproject_point(real const *plane, real const *point, short axis, byte side, real *out);
short polygon2d_clip_with_vertex_mask(point2f *output, short count, point2f const *points,
	plane2f const *plane, short capacity, dword *point_mask, bool *clipped, real epsilon);

// Adds the face across an edge to the list of faces to visit, unless it is there already or the edge is out
// of the reach of the decal.
PRIVATE __forceinline void decal_queue_face_across_edge(s_decal_mesh_view const *mesh, s_decal_mesh_edge const *edge,
	bool reverse, point3f const *start, s_decal_projection_quad const *quad, real radius, short mode, long *adjacent, short *count)
{
	if (*count < 1024)
	{
		point3f const *end = &mesh->vertices[edge->vertices[reverse]].position;
		vector3f direction;
		vector3d_from_points3d(start, end, &direction);
		if (segment_intersects_sphere(start, &direction, &quad->matrix.position, g_decal_wrap_settings_table[mode].radius_scale * radius))
		{
			long face = edge->faces[!reverse];
			short i = 0;
			while (face != NONE && i < *count)
			{
				if (adjacent[i] == face)
					face = NONE;
				++i;
			}
			if (face != NONE)
				adjacent[(*count)++] = face;
		}
	}
}

// Clips the decal to a face. Any bit in 0x2b suppresses polygon output, including 8 for breakable surfaces.
// With gather set, clipped edges lead to nearby faces. Faces that fail the angle or distance test instead
// lead to a search across all nearby edges and may themselves qualify for folding.
// @retail 0x17dd80
void __stdcall decal_clip_to_face(s_decal_mesh_view const *mesh, s_decal_projection_quad const *quad,
	s_decal_clipped_polygons *output, long face_index, bool gather, real radius, short mode,
	long *adjacent, short *adjacent_count, long *secondary, short *secondary_count)
{
	if (face_index == NONE)
		return;
	s_decal_mesh_face const *face = &mesh->faces[face_index];
	short count, other_count;
	if (gather)
	{
		count = *adjacent_count;
		other_count = *secondary_count;
	}
	plane3f plane;
	bsp3d_get_plane((s_bsp3d const *)mesh, face->plane_index, &plane);
	real angle = unit_vector3f_angle_between(&plane.n, &quad->plane.n);
	if (g_decal_wrap_settings_table[mode].maximum_angle * 0.017453292f >= angle &&
		mesh_face_distance_to_plane(mesh, face_index, &quad->plane) < radius * 0.05f)
	{
		long edge_index = face->first_edge;
		short iteration = 0;
		point2f const *points = quad->corners;
		short point_count = 4;
		dword point_mask = 0;
		point2f previous;
		point2f *polygon_points;
		do
		{
			s_decal_mesh_edge const *edge = &mesh->edges[edge_index];
			bool reverse = edge->faces[1] == face_index;
			point3f const *vertex = &mesh->vertices[edge->vertices[!reverse]].position;
			polygon_points = g_decal_clip_polygons[iteration & 1];
			if (iteration == 0)
			{
				point3f const *first_vertex = &mesh->vertices[edge->vertices[reverse]].position;
				decal_flatten_point((real const *)first_vertex, quad->axis, quad->positive, &previous);
			}
			point2f current;
			decal_flatten_point((real const *)vertex, quad->axis, quad->positive, &current);
			plane2f clip;
			vector2f *normal = &clip.n;
			bool valid = false;
			normal->i = previous.y - current.y;
			normal->j = current.x - previous.x;
			if (normalize2d_fast(normal) != 0.0f)
			{
				clip.d = clip.n.i * current.x + normal->j * current.y;
				valid = true;
			}
			else
			{
				clip.d = 0.0f;
			}
			if (valid)
			{
				bool clipped;
				point_count = polygon2d_clip_with_vertex_mask(polygon_points, point_count, points, &clip, 12, &point_mask, &clipped, 0.0f);
				if (gather && clipped)
					decal_queue_face_across_edge(mesh, edge, reverse, vertex, quad, radius, mode, adjacent, &count);
			}
			else
			{
				point_count = 0;
			}
			++iteration;
			edge_index = edge->next_edges[reverse];
			previous = current;
			points = polygon_points;
		} while (edge_index != face->first_edge && point_count > 0);
		if (point_count >= 3 && point_count <= 1024 - output->vertex_count && !(face->surface_attributes[0] & 0x2b))
		{
			output->polygon_sizes[output->polygon_count++] = point_count;
			for (short i = 0; i < point_count; ++i)
			{
				real x = polygon_points[i].x - quad->corners[0].x;
				real y = polygon_points[i].y - quad->corners[0].y;
				vector2f const *edge0 = &quad->edges[0];
				vector2f const *edge1 = &quad->edges[1];
				real v = 0.0f - (edge0->j * x - edge0->i * y) * quad->inverse_determinant;
				real u = (x * edge1->j - edge1->i * y) * quad->inverse_determinant;
				output->vertices[output->vertex_count].texture.x = u;
				output->vertices[output->vertex_count].texture.y = v;
				plane_unproject_point((real const *)&plane, (real const *)&polygon_points[i], quad->axis, quad->positive,
					(real *)&output->vertices[output->vertex_count].position);
				// The bit is clear for a corner of the rectangle itself; those are moved off the face.
				if (!(point_mask & (1 << i)))
				{
					point3f *position = &output->vertices[output->vertex_count].position;
					position->x += plane.n.i * 0.00390625f;
					position->y += plane.n.j * 0.00390625f;
					position->z += plane.n.k * 0.00390625f;
				}
				++output->vertex_count;
			}
		}
	}
	else
	{
		if (!gather)
			return;
		long edge_index = face->first_edge;
		do
		{
			s_decal_mesh_edge const *edge = &mesh->edges[edge_index];
			bool reverse = edge->faces[1] == face_index;
			decal_queue_face_across_edge(mesh, edge, reverse, &mesh->vertices[edge->vertices[!reverse]].position, quad, radius,
				mode, adjacent, &count);
			edge_index = edge->next_edges[reverse];
		} while (edge_index != face->first_edge);
		if (g_decal_wrap_settings_table[mode].adjacent_angle * 0.017453292f >= angle && other_count < 1024)
			secondary[other_count++] = face_index;
	}
	if (gather)
	{
		*adjacent_count = count;
		*secondary_count = other_count;
	}
}

/* What a decal is placed on: the result of a collision test (0x5c bytes). collision_type is 1 for the level
   itself, 3 for an instance of its geometry and 4 for an object. surface_index is the face that was hit. */
struct s_decal_placement
{
	long collision_type;
	long hit_fraction;
	point3f position;
	long unknown14;
	long unknown18;
	long end_leaf_index;
	long cluster_index;
	short material_type;
	byte unknown26[2];
	plane3f plane;
	long unknown38;
	long instance_index;
	long object_index;
	short unknown44;
	short node_index;
	long bsp_key;
	long surface_range_index;
	long surface_index;
	long plane_index;
	byte surface_flags;
	byte breakable_mask_bit;
	short material_index;
};

// @retail 0x17ed70
s_decal_placement *decal_placement_copy(s_decal_placement *out, s_decal_placement const *in)
{
	out->collision_type = in->collision_type;
	out->hit_fraction = in->hit_fraction;
	out->position = in->position;
	out->unknown14 = in->unknown14;
	out->unknown18 = in->unknown18;
	out->end_leaf_index = in->end_leaf_index;
	out->cluster_index = in->cluster_index;
	out->material_type = in->material_type;
	out->plane = in->plane;
	out->unknown38 = in->unknown38;
	out->instance_index = in->instance_index;
	out->object_index = in->object_index;
	out->unknown44 = in->unknown44;
	out->node_index = in->node_index;
	out->bsp_key = in->bsp_key;
	out->surface_range_index = in->surface_range_index;
	out->surface_index = in->surface_index;
	out->plane_index = in->plane_index;
	out->surface_flags = in->surface_flags;
	out->breakable_mask_bit = in->breakable_mask_bit;
	out->material_index = in->material_index;
	return out;
}

/* The rectangle a decal starts from. orientation_bounds has the lowest and highest i, then j, then k of the
   normals of all rectangles that were used, the folded ones too. */
struct s_decal_projection_frame
{
	s_decal_projection_quad quad;
	real orientation_bounds[6];
	real radius;
	transform4x3f matrix;
	box2f bounds;
};

// Gets the plane of a face. Bit 0x8000 of the plane index means that the face looks the other way.
PRIVATE __forceinline void decal_mesh_face_get_plane(s_decal_mesh_view const *mesh, long face_index, plane3f *plane)
{
	long index = mesh->faces[face_index].plane_index;
	plane3f const *source = &mesh->planes[index & 0x7fff];
	if (index & 0x8000)
	{
		plane->n.i = 0.0f - source->n.i;
		plane->n.j = 0.0f - source->n.j;
		plane->n.k = 0.0f - source->n.k;
		plane->d = 0.0f - source->d;
	}
	else
		*plane = *source;
}

real arccosine_clamped(real cosine);

PRIVATE __forceinline real decal_angle_between_normals(vector3f const *a, vector3f const *b)
{
	if (*(dword const *)&a->i == *(dword const *)&b->i &&
		*(dword const *)&a->j == *(dword const *)&b->j &&
		*(dword const *)&a->k == *(dword const *)&b->k)
		return 0.0f;
	real cosine = dot3f(a, b);
	cosine = cosine < -1.0f ? -1.0f : cosine > 1.0f ? 1.0f : cosine;
	return arccosine_clamped(cosine);
}

PRIVATE __forceinline void decal_vector_rotate(transform4x3f const *m,
	vector3f const *v, vector3f *out)
{
	real x = v->i, y = v->j, z = v->k;
	real i = m->up.i * z;
	i += m->left.i * y;
	i += m->forward.i * x;
	out->i = i;
	real j = m->up.j * z;
	j += m->left.j * y;
	j += m->forward.j * x;
	out->j = j;
	real k = m->up.k * z;
	k += m->left.k * y;
	k += m->forward.k * x;
	out->k = k;
}

PRIVATE __forceinline void decal_rotation_from_axis(matrix3x3 *m, vector3f const *axis, real sine, real cosine)
{
	vector3f squares;
	squares.i = axis->i * axis->i;
	squares.j = axis->j * axis->j;
	squares.k = axis->k * axis->k;
	vector3f sine_axis;
	sine_axis.i = axis->i * sine;
	sine_axis.j = axis->j * sine;
	sine_axis.k = axis->k * sine;
	m->forward.i = (1.0f - squares.i) * cosine + squares.i;
	m->left.i = (1.0f - cosine) * axis->j * axis->i - sine_axis.k;
	m->forward.j = (1.0f - cosine) * axis->j * axis->i + sine_axis.k;
	m->left.j = (1.0f - squares.j) * cosine + squares.j;
	m->up.i = (1.0f - cosine) * axis->k * axis->i + sine_axis.j;
	m->forward.k = (1.0f - cosine) * axis->k * axis->i - sine_axis.j;
	m->up.k = (1.0f - squares.k) * cosine + squares.k;
	m->up.j = (1.0f - cosine) * axis->k * axis->j - sine_axis.i;
	m->left.k = (1.0f - cosine) * axis->k * axis->j + sine_axis.i;
}

PRIVATE __forceinline void decal_transform_from_axis_rotation(transform4x3f *matrix, vector3f const *axis, real sine, real cosine)
{
	matrix->scale = 1.0f;
	decal_rotation_from_axis(&matrix->rotation, axis, sine, cosine);
	matrix->position.z = 0.0f;
	matrix->position.y = 0.0f;
	matrix->position.x = 0.0f;
}

// Spreads the decal from the hit face to nearby faces. If folding is enabled, groups the remaining
// candidates by angle and distance to the first face in each group. Rotates the rectangle about one
// edge per group and clips it against each face in that group.
// @retail 0x17fd20
void decal_project_onto_mesh(s_decal_mesh_view const *mesh, long tag_index,
	s_decal_clipped_polygons *output, s_decal_projection_frame *projection, s_decal_placement const *placement)
{
	long faces[1024];
	long secondary[1024];
	byte const *definition = g_tag_instances[tag_index & 0xffff].bytes;
	output->polygon_count = 0;
	output->vertex_count = 0;
	faces[0] = placement->surface_index;
	short face_count = 1;
	short secondary_count = 0;
	for (short i = 0; i < face_count;)
	{
		long face = faces[i++];
		decal_clip_to_face(mesh, &projection->quad, output, face, true, projection->radius,
			*(short const *)(definition + 2), faces, &face_count, secondary, &secondary_count);
	}
	if ((byte)g_decal_wrap_settings_table[*(short const *)(definition + 2)].flags)
	{
		short remaining = secondary_count;
		while (remaining > 0)
		{
			short group_count = 0;
			for (short i = 0; !group_count && i < secondary_count; ++i)
			{
				long first_face = secondary[i];
				if (first_face == NONE)
					continue;
				short j;
				long face;
				plane3f first_plane;
				decal_mesh_face_get_plane(mesh, first_face, &first_plane);
				faces[group_count++] = first_face;
				secondary[i] = NONE;
				for (j = i + 1; j < secondary_count; ++j)
				{
					face = secondary[j];
					if (face != NONE)
					{
						plane3f plane;
						decal_mesh_face_get_plane(mesh, face, &plane);
						if (g_decal_wrap_settings_table[*(short const *)(definition + 2)].maximum_angle * 0.017453292f >= decal_angle_between_normals(&first_plane.n, &plane.n) &&
							projection->radius * 0.05f > mesh_face_distance_to_plane(mesh, face, &first_plane) &&
							projection->radius * 0.05f > mesh_face_distance_to_plane(mesh, first_face, &plane))
						{
							faces[group_count++] = face;
							secondary[j] = NONE;
						}
					}
				}
				long selected_face = NONE;
				real selected_minimum, selected_maximum;
				point3f start, end;
				plane3f selected_plane;
				for (j = 0; j < group_count; ++j)
				{
					face = faces[j];
					long edge_index = mesh->faces[face].first_edge;
					long first_edge = edge_index;
					do
					{
						s_decal_mesh_edge const *edge = &mesh->edges[edge_index];
						bool reverse = edge->faces[1] == face;
						point3f const *a = &mesh->vertices[edge->vertices[!reverse]].position;
						point3f const *b = &mesh->vertices[edge->vertices[reverse]].position;
						real da = (real)fabs(plane_distance_to_point(&projection->quad.plane, a));
						real db = (real)fabs(plane_distance_to_point(&projection->quad.plane, b));
						real minimum, maximum;
						if (da > db)
						{
							maximum = da;
							minimum = db;
						}
						else
						{
							minimum = da;
							maximum = db;
						}
						// Replace the edge only if neither the nearer nor the farther endpoint is
						// farther from the decal plane than its counterpart on the selected edge.
						if (selected_face == NONE || (selected_minimum >= minimum && selected_maximum >= maximum))
						{
							decal_mesh_face_get_plane(mesh, face, &selected_plane);
							start = *a;
							selected_minimum = minimum;
							selected_maximum = maximum;
							end = *b;
							selected_face = face;
						}
						edge_index = edge->next_edges[reverse];
					} while (edge_index != first_edge);
				}
				vector3f axis;
				vector3d_from_points3d(&start, &end, &axis);
				s_decal_projection_quad quad;
				if (normalize3d(&axis) > 0.0f)
				{
					vector3f cross;
					cross3f(&selected_plane.n, &projection->quad.plane.n, &cross);
					real sign = dot3f(&cross, &axis) < 0.0f ? 1.0f : -1.0f;
					real angle = decal_angle_between_normals(&selected_plane.n, &projection->quad.plane.n) * sign;
					real sine = (real)sin(angle);
					real cosine = (real)cos(angle);
					transform4x3f rotation;
					decal_transform_from_axis_rotation(&rotation, &axis, sine, cosine);
					transform4x3f matrix;
					vector3d_from_points3d(&start, &projection->matrix.position, (vector3f *)&matrix.position);
					decal_vector_rotate(&rotation, (vector3f *)&matrix.position, (vector3f *)&matrix.position);
					decal_vector_rotate(&rotation, &projection->matrix.forward, &matrix.forward);
					decal_vector_rotate(&rotation, &projection->matrix.left, &matrix.left);
					decal_vector_rotate(&rotation, &projection->matrix.up, &matrix.up);
					matrix.position.x += start.x;
					matrix.position.y += start.y;
					matrix.position.z += start.z;
					matrix.scale = 1.0f;
					decal_quad_build(&matrix, (real const *)&projection->bounds, &quad);
					for (long k = 0; k < 3; ++k)
					{
						real value = ((real const *)&matrix.up)[k];
						projection->orientation_bounds[k * 2] = value > projection->orientation_bounds[k * 2] ? projection->orientation_bounds[k * 2] : value;
						projection->orientation_bounds[k * 2 + 1] = value > projection->orientation_bounds[k * 2 + 1] ? value : projection->orientation_bounds[k * 2 + 1];
					}
				}
				else
					quad = projection->quad;
				for (j = 0; j < group_count; ++j)
				{
					decal_clip_to_face(mesh, &quad, output, faces[j], false, projection->radius,
						*(short const *)(definition + 2), 0, 0, 0, 0);
				}
				remaining -= group_count;
			}
		}
	}
}

struct s_decal_bitmap_view;
struct s_decal_sprite_sequence;
struct s_decal_sprite_frame;

/* what is worked out for a decal before it is made: its rectangle, its sprite and the part of the bitmap
   shown */
struct s_decal_preparation
{
    s_decal_projection_frame projection;
    box2f texture_bounds;
    short sequence_index;
    short frame_index;
    short bitmap_index;
    short unknown102;
    s_decal_bitmap_view *texture_definition;
    s_decal_sprite_sequence *sequence;
    s_decal_sprite_frame *frame;
};

/* The random choices for a decal. With reuse set, the next decal of a chain takes the same ones. */
struct s_decal_chain_state
{
    bool reuse;
    byte unknown01[3];
    real radius_fraction;
    real color_fraction;
    real unknown0c;
    real unknown10;
    real angle;
    long sequence_choice;
};

struct s_decal_projection_settings;
struct s_cluster_query;
struct s_decal_projected_polygons;
struct s_decal_chain_fractions;
long __stdcall decal_create_from_polygons(s_decal_projection_settings const *preparation,
    transform4x3f const *transform, long tag_index,
    s_cluster_query const *placement, bool unknown0,
    s_decal_projected_polygons const *output, s_decal_chain_fractions *state);
bool decal_prepare_projection(transform4x3f const *transform, long tag_index,
    s_decal_placement const *placement, vector3f const *direction, real radius,
    bool unknown0, short unknown1, long unknown2,
    s_decal_preparation *preparation, s_decal_chain_state *state);

// Projects the chain onto an instance or, with a null transform, the level. Returns true if clipping
// produces any polygons, even if creation fails. unknown0 makes decals permanent. unknown1 selects
// the sprite sequence (NONE for a random choice). A nonzero unknown2 skips the nearby decal limit.
// @retail 0x17ee20
bool decal_place_chain(s_decal_mesh_view const *mesh,
    transform4x3f const *transform, long tag_index,
    s_decal_placement const *placement, vector3f const *direction, real radius,
    bool unknown0, long unknown1, long unknown2)
{
    bool result = false;
    s_decal_chain_state state;
    memset(&state, 0, sizeof(state));
    // Written this way to match the original's code.
    state.reuse = false;
    while (tag_index != -1 && (short)placement->cluster_index != -1)
    {
        s_decal_preparation preparation;
        memset(&preparation, 0, sizeof(preparation));
        s_decal_clipped_polygons output;
        if (!decal_prepare_projection(transform, tag_index, placement, direction, radius,
            unknown0, unknown1, unknown2, &preparation, &state))
            break;
        output.polygon_count = 0;
        decal_project_onto_mesh(mesh, tag_index, &output, &preparation.projection, placement);
        tag_index = decal_create_from_polygons((s_decal_projection_settings const *)&preparation,
            transform, tag_index, (s_cluster_query const *)placement, unknown0,
            (s_decal_projected_polygons const *)&output, (s_decal_chain_fractions *)&state);
        if (output.polygon_count > 0)
            result = true;
    }
    return result;
}

/* Up to 24 recent placement attempts count toward the limit on similar decals nearby. An attempt can
   count even if texture loading or clipping later fails. expires is in game seconds, with 0 for never. */
struct s_decal_recent_placement
{
    long tag_index;
    point3f position;
    real radius;
    point3f requested_position;
    long placement_pass_kind;
    real expires;
    dword frame;
};
struct s_decal_globals;
extern s_decal_globals *g_decal_globals;
extern __int64 g_render_frame_count;
/* what decal_place_at_point places on: 0 the level that was hit, 1 the instance that was hit, 2 an instance
   close by, 3 a wall of the level close by */
long g_decal_placement_pass_kind = NONE;
point3f g_decal_requested_position;
/* the eight directions in a plane that a decal can be snapped to */
short g_decal_snap_axis_x_table[8] = {1, 1, -1, -1, 0, 1, 0, -1};
short g_decal_snap_axis_y_table[8] = {1, -1, -1, 1, 1, 0, -1, 0};

/* The tag of a decal. Its flags: 1 the next decal of the chain takes the same random choices, 8 it is turned
   along the direction of the hit, 0x20 that turn is snapped to eight directions, 0x100 it keeps the
   proportions of its bitmap. nearby_limit is how many alike may be close together, 0 for any number. */
struct s_decal_tag_settings
{
    word flags;
    byte unknown02[4];
    word nearby_limit;
    byte unknown08[8];
    real minimum_radius;
    real maximum_radius;
    real nearby_scale;
    byte unknown1c[0x38 - 0x1c];
    real lifetime;
    byte unknown3c[0x8c - 0x3c];
    long bitmap_index;
};
struct s_decal_bitmap_view
{
    short type;
    byte unknown02[0x3c - 2];
    long sequence_count;
    byte *sequences;
    long bitmap_count;
    byte *bitmaps;
};
struct s_decal_sprite_definition;
bool decal_compute_frame_rectangles(s_decal_sprite_definition const *definition,
    short sequence_index, short frame_index, real scale,
    box2f *texture_bounds, box2f *position_bounds);
void matrix4x3_on_plane(plane3f const *plane, transform4x3f *out);
vector3f *vector3f_get_any_perpendicular(vector3f const *v, vector3f *out);

PRIVATE __forceinline real decal_get_game_seconds()
{
    return g_game_time_globals && g_game_time_globals->active
        ? (real)g_game_time_globals->game_time * g_game_time_globals->rate : 0.0f;
}

/* The next three are copies of transform4x3f_apply_point, matrix4x3_turn_and_scale_vector and
   matrix4x3_unapply_vector, which the original has inline in decal_prepare_projection. */
PRIVATE __forceinline void decal_point_to_world(transform4x3f const *matrix,
    point3f const *point, point3f *out)
{
    real x = point->x;
    real y = point->y;
    real z = point->z;
    if (matrix->scale != 1.0f)
    {
        x = matrix->scale * x;
        y = matrix->scale * y;
        z = matrix->scale * z;
    }
    out->x = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x + matrix->position.x;
    out->y = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x + matrix->position.y;
    out->z = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x + matrix->position.z;
}

PRIVATE __forceinline void decal_vector_to_world(transform4x3f const *matrix,
    vector3f const *vector, vector3f *out)
{
    real x = vector->i;
    real y = vector->j;
    real z = vector->k;
    if (matrix->scale != 1.0f)
    {
        x = matrix->scale * x;
        y = matrix->scale * y;
        z = matrix->scale * z;
    }
    out->i = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x;
    out->j = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x;
    out->k = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x;
}

PRIVATE __forceinline void decal_vector_to_local(transform4x3f const *matrix,
    vector3f const *vector, vector3f *out)
{
    real x = vector->i;
    real y = vector->j;
    real z = vector->k;
    if (matrix->scale != 1.0f)
    {
        real inverse = 1.0f / matrix->scale;
        x = inverse * x;
        y = inverse * y;
        z = inverse * z;
    }
    out->i = matrix->forward.k * z + matrix->forward.j * y + matrix->forward.i * x;
    out->j = matrix->left.k * z + matrix->left.j * y + matrix->left.i * x;
    out->k = matrix->up.k * z + matrix->up.j * y + matrix->up.i * x;
}

/* Fills an entry of the list of recent decals. The frame is the low half of the 64-bit
   g_render_frame_count. */
PRIVATE __forceinline void decal_remember_placement(s_decal_recent_placement *entry,
    s_decal_tag_settings const *definition, long tag_index,
    point3f const *position, real scale)
{
    entry->tag_index = tag_index;
    entry->position = *position;
    entry->radius = definition->maximum_radius * scale;
    entry->requested_position = g_decal_requested_position;
    entry->placement_pass_kind = g_decal_placement_pass_kind;
    entry->expires = 0.0f;
    entry->frame = *(dword const *)&g_render_frame_count;
    real const *lifetime = &definition->lifetime;
    if (*lifetime != 0.0f)
    {
        real time = decal_get_game_seconds();
        entry->expires = *lifetime + time;
    }
}

// Selects the orientation, size and sprite. A zero radius multiplier counts as 1. Permanent decals
// (unknown0) skip the texture availability check. unknown1 selects a sequence or NONE for a random one.
// A nonzero unknown2 skips both checking and recording nearby placements.
// @retail 0x17ef10
bool decal_prepare_projection(transform4x3f const *transform, long tag_index,
    s_decal_placement const *placement, vector3f const *direction, real radius,
    bool unknown0, short unknown1, long unknown2,
    s_decal_preparation *preparation, s_decal_chain_state *state)
{
    s_decal_tag_settings const *definition =
        (s_decal_tag_settings const *)g_tag_instances[tag_index & 0xffff].bytes;
    point3f position = placement->position;
    bool result = true;
    if (transform)
        decal_point_to_world(transform, &placement->position, &position);
    if (definition->nearby_limit > 0 && !unknown2)
    {
        real scale = definition->nearby_scale;
        real now = decal_get_game_seconds();
        long count = 0;
        if (scale == 0.0f)
            scale = 1.0f;
        for (long i = 0; i < 24; ++i)
        {
            s_decal_recent_placement const *entry = &((s_decal_recent_placement *)((byte *)g_decal_globals + 0x380c))[i];
            if (entry->tag_index && (entry->expires == 0.0f || entry->expires > now)
                && entry->tag_index == tag_index && entry->radius > 0.0f)
            {
                real distance = definition->maximum_radius * scale + entry->radius;
                vector3f offset;
                vector3d_from_points3d(&position, &entry->position, &offset);
                if (dot3f(&offset, &offset) <= distance * distance)
                {
                    if (++count >= definition->nearby_limit)
                        return false;
                }
            }
        }
        long chosen = NONE;
        dword oldest = 0;
        for (dword j = 0; j < 24; ++j)
        {
            s_decal_recent_placement *entry = &((s_decal_recent_placement *)((byte *)g_decal_globals + 0x380c))[j];
            if (!entry->tag_index || (entry->expires > 0.0f && now > entry->expires))
            {
                decal_remember_placement(entry, definition, tag_index, &position, scale);
                chosen = NONE;
                break;
            }
            if (entry->frame <= oldest || !oldest)
            {
                chosen = j;
                oldest = entry->frame;
            }
        }
        if (chosen != NONE)
        {
            s_decal_recent_placement *entry = &((s_decal_recent_placement *)((byte *)g_decal_globals + 0x380c))[chosen];
            decal_remember_placement(entry, definition, tag_index, &position, scale);
        }
    }

    vector3f normal = placement->plane.n;
    vector3f tangent, perpendicular;
    real cosine, sine;
    if ((definition->flags & 8) &&
        -0.0001f > dot3f(&normal, direction))
    {
        cosine = -1.0f;
        sine = 0.0f;
        if (definition->flags & 0x20)
        {
            transform4x3f basis;
            matrix4x3_on_plane(&placement->plane, &basis);
            vector3f local;
            decal_vector_to_local(&basis, direction, &local);
            long selected = 4;
            real minimum = FLT_MAX;
            for (long k = 0; k < 8; ++k)
            {
                vector2f axis;
                axis.i = (real)g_decal_snap_axis_x_table[k];
                axis.j = (real)g_decal_snap_axis_y_table[k];
                normalize2d_fast(&axis);
                real dot = local.j * axis.j + local.i * axis.i;
                if (minimum > dot)
                {
                    minimum = dot;
                    selected = k;
                }
            }
            if (selected != 8)
            {
                tangent.i = (real)g_decal_snap_axis_x_table[selected];
                tangent.j = (real)g_decal_snap_axis_y_table[selected];
                tangent.k = 0.0f;
                perpendicular.i = (real)g_decal_snap_axis_y_table[selected];
                perpendicular.j = (real)-g_decal_snap_axis_x_table[selected];
                perpendicular.k = 0.0f;
                decal_vector_to_world(&basis, &tangent, &tangent);
                decal_vector_to_world(&basis, &perpendicular, &perpendicular);
            }
            else
            {
                tangent = basis.left;
                perpendicular = basis.up;
            }
        }
        else
        {
            cross3f_staged(&normal, direction, &tangent);
            cross3f_staged(&normal, &tangent, &perpendicular);
        }
    }
    else
    {
        if (!state->reuse)
            state->angle = random_real_between(&g_random_seeds->seed, NULL, 0, 0.0f, 6.2831854820251465f);
        real angle = state->angle;
        cosine = (real)cos(angle);
        sine = (real)sin(angle);
        vector3f_get_any_perpendicular(&normal, &tangent);
        cross3f_staged(&normal, &tangent, &perpendicular);
    }
    normalize3d(&tangent);
    normalize3d(&perpendicular);
    preparation->projection.matrix.position = placement->position;
    preparation->projection.matrix.up = normal;
    preparation->projection.matrix.forward.i = perpendicular.i * cosine - tangent.i * sine;
    preparation->projection.matrix.forward.j = perpendicular.j * cosine - tangent.j * sine;
    preparation->projection.matrix.forward.k = perpendicular.k * cosine - tangent.k * sine;
    preparation->projection.matrix.left.i = tangent.i * cosine + perpendicular.i * sine;
    preparation->projection.matrix.left.j = tangent.j * cosine + perpendicular.j * sine;
    preparation->projection.matrix.left.k = tangent.k * cosine + perpendicular.k * sine;

    preparation->texture_definition = (s_decal_bitmap_view *)g_tag_instances[definition->bitmap_index & 0xffff].bytes;
    if (preparation->texture_definition->sequence_count > 0)
    {
        if (unknown1 != NONE)
            preparation->sequence_index = unknown1;
        else
        {
            if (!state->reuse)
                state->sequence_choice = random_index(&g_random_seeds->seed, (short)((short)preparation->texture_definition->sequence_count - 1));
            preparation->sequence_index = (short)(state->sequence_choice < 0 ? 0
                : state->sequence_choice > preparation->texture_definition->sequence_count - 1
                    ? preparation->texture_definition->sequence_count - 1 : state->sequence_choice);
        }
    }
    else
        preparation->sequence_index = 0;
    preparation->frame_index = 0;
    if (radius == 0.0f)
        radius = 1.0f;
    if (!state->reuse)
        state->radius_fraction = random_next_real(&g_random_seeds->seed, NULL, 0);
    preparation->projection.radius = ((definition->maximum_radius - definition->minimum_radius)
        * state->radius_fraction + definition->minimum_radius) * radius;
    if (preparation->texture_definition->type == 3 && decal_compute_frame_rectangles((s_decal_sprite_definition const *)definition,
        preparation->sequence_index, 0, preparation->projection.radius,
        &preparation->texture_bounds, &preparation->projection.bounds))
    {
        preparation->sequence = (s_decal_sprite_sequence *)(preparation->texture_definition->sequences + preparation->sequence_index * 0x3c);
        preparation->frame = (s_decal_sprite_frame *)(*(byte **)((byte *)preparation->sequence + 0x38) + preparation->frame_index * 0x20);
        preparation->bitmap_index = *(short *)preparation->frame;
    }
    else
    {
        real aspect = 1.0f;
        if (definition->flags & 0x100)
        {
            byte *data = preparation->texture_definition->bitmaps + preparation->bitmap_index * 0x74;
            aspect = (real)*(short *)(data + 6) / (real)*(short *)(data + 4);
        }
        preparation->projection.bounds.x0 = 0.0f - preparation->projection.radius;
        preparation->projection.bounds.y0 = 0.0f - preparation->projection.radius * aspect;
        preparation->projection.bounds.x1 = preparation->projection.radius;
        preparation->projection.bounds.y1 = preparation->projection.radius * aspect;
        preparation->texture_bounds.x0 = preparation->texture_bounds.y0 = 0.0f;
        preparation->texture_bounds.x1 = preparation->texture_bounds.y1 = 1.0f;
    }
    if (!unknown0)
    {
        s_bitmap_predict_view *data = (s_bitmap_predict_view *)(preparation->texture_definition->bitmaps + preparation->bitmap_index * 0x74);
        D3DTexture *texture = NULL;
        if (data->last_frame > g_texture_cache_frame_index)
            texture = data->texture;
        if (!texture)
        {
            _mm_prefetch((char const *)&data->flags, _MM_HINT_T0);
            _mm_prefetch((char const *)&data->data_offset, _MM_HINT_T0);
            _mm_prefetch((char const *)&data->data_offset1, _MM_HINT_T0);
            _mm_prefetch((char const *)&data->data_offset2, _MM_HINT_T0);
            _mm_prefetch((char const *)data->texture, _MM_HINT_T0);
            if (!texture_cache_bitmap_get_texture((s_bitmap_data *)data, 2, 0.0f)
                && !texture_cache_bitmap_fetch_texture((s_bitmap_data *)data, 2, 0.0f))
                result = false;
        }
    }
    if (result)
    {
        decal_quad_build(&preparation->projection.matrix, (real const *)&preparation->projection.bounds, &preparation->projection.quad);
        preparation->projection.orientation_bounds[0] = preparation->projection.orientation_bounds[1] = preparation->projection.matrix.up.i;
        preparation->projection.orientation_bounds[2] = preparation->projection.orientation_bounds[3] = preparation->projection.matrix.up.j;
        preparation->projection.orientation_bounds[4] = preparation->projection.orientation_bounds[5] = preparation->projection.matrix.up.k;
    }
    return result;
}

struct s_effect_source;
struct s_collision_test_result;
struct s_slot_entry_list;
extern s_slot_entry_list *g_structure_collision_bsp;
bool g_decal_placement_enabled = true;
real vector3f_normalize_get_length(vector3f *vector);
bool __stdcall collision_trace_line(long flags, point3f const *point, vector3f const *vector,
    long ignore_object_index, long ignore_unit_index, s_collision_test_result *result);
plane3f *matrix4x3_unapply_plane(transform4x3f const *matrix, plane3f const *plane, plane3f *out);
int __stdcall matrix4x3_apply_to_point_array(transform4x3f const *matrix, long count,
    point3f const *source, point3f *destination);

/* a section of the level's geometry (0xc8 bytes), with its collision mesh at +0x70 */
struct s_decal_mesh_record
{
    byte unknown00[0x70];
    s_decal_mesh_view view;
    byte unknowna0[0xc8 - 0x70 - sizeof(s_decal_mesh_view)];
};

// Uses the supplied hit or traces along the vector if the hit is missing or on an object. Deterministic
// placement makes permanent decals, seeds random choices from the point and restores the seed afterward.
// unknown1 selects the sprite sequence (NONE for random). A nonzero unknown2 skips the nearby limit.
// @retail 0x17e670
void decal_place_at_point(point3f const *point, s_effect_source *source, long tag_index,
    vector3f const *vector, real radius, bool deterministic, long unknown1, long unknown2)
{
    if (!g_decal_placement_enabled)
        return;
    s_decal_tag_settings const *definition =
        (s_decal_tag_settings const *)g_tag_instances[tag_index & 0xffff].bytes;
    dword saved_seed = g_random_seeds->seed;
    bool world_hit = false;
    long excluded = -1;
    long cluster = -1;
    if (deterministic)
    {
        dword const *bits = (dword const *)point;
        g_random_seeds->seed = bits[0] ^ bits[1] ^ bits[2] ^ 0xdeadc0de;
    }
    point3f center;
    vector3f direction = *vector;
    vector3f_normalize_get_length(&direction);
    point3f start;
    point_offset_along_vector(point, &direction, -0.01f, &start);
    {
        s_decal_placement collision;
        collision.material_type = -1;
        s_decal_placement *placement = (s_decal_placement *)source;
        bool found = true;
        if (!placement || placement->collision_type == 4)
        {
            found = collision_trace_line(0x20800007, &start, vector, -1, -1,
                (s_collision_test_result *)&collision);
        }
        if (found)
        {
            if (!placement || placement->collision_type == 4)
                placement = &collision;
            cluster = (short)placement->cluster_index;
            if (placement->collision_type == 1)
            {
                world_hit = true;
                center = placement->position;
                g_decal_requested_position = placement->position;
                g_decal_placement_pass_kind = 0;
                decal_place_chain((s_decal_mesh_view const *)g_structure_collision_bsp, 0, tag_index,
                    placement, vector, radius, deterministic, unknown1, unknown2);
            }
            else if (placement->collision_type == 3)
            {
                s_decal_target_instance *bound = &((s_decal_instance_tables *)g_loaded_level_section)->bounds[placement->instance_index];
                s_decal_mesh_record const *mesh = &((s_decal_mesh_record const *)((s_decal_instance_tables *)g_loaded_level_section)->meshes)[bound->mesh_index];
                transform4x3f const *matrix = (transform4x3f const *)bound;
                if (placement != &collision)
                    decal_placement_copy(&collision, placement);
                excluded = placement->instance_index;
                center = placement->position;
                matrix4x3_unapply_point(matrix, &collision.position, &collision.position);
                matrix4x3_unapply_plane(matrix, &collision.plane, &collision.plane);
                vector3f local_direction;
                matrix4x3_unapply_vector(matrix, vector, &local_direction);
                g_decal_requested_position = center;
                g_decal_placement_pass_kind = 1;
                // If clipping yields polygons, transform the four points at unknown2 in place to world space.
                if (decal_place_chain(&mesh->view, matrix, tag_index, &collision, &local_direction,
                    radius, deterministic, unknown1, unknown2) && unknown2)
                    matrix4x3_apply_to_point_array(matrix, 4, (point3f const *)unknown2, (point3f *)unknown2);
            }
        }
    }
    // Only temporary decals with a maximum unscaled diameter above 0.2 units try nearby instances.
    // After an instance hit, six axial rays also look for a surface of the level itself.
    if (definition->maximum_radius * 2.0f > 0.2f && !deterministic && (world_hit || excluded != -1))
    {
        real search_radius = radius * definition->maximum_radius * 0.25f;
        s_decal_target_instance *nearby[1024];
        long count = decal_find_nearby_instances(excluded, cluster, &center, search_radius, 1024, nearby);
        for (long i = 0; i < count; ++i)
        {
            s_decal_target_instance *bound = nearby[i];
            s_decal_mesh_record const *mesh = &((s_decal_mesh_record const *)((s_decal_instance_tables *)g_loaded_level_section)->meshes)[bound->mesh_index];
            s_decal_placement adjacent;
            adjacent.material_type = -1;
            vector3f delta;
            vector3d_from_points3d(&center, &bound->center, &delta);
            if (vector3f_normalize_get_length(&delta) >= 0.0001f)
            {
                point3f origin;
                point_offset_along_vector(&center, &delta, 0.01f, &origin);
                vector3f_scale(&delta, search_radius * 2.0f, &delta);
                if (collision_trace_line(0x800005, &origin, &delta, -1, -1,
                    (s_collision_test_result *)&adjacent) && adjacent.collision_type == 3
                    && bound == &((s_decal_instance_tables *)g_loaded_level_section)->bounds[adjacent.instance_index])
                {
                    transform4x3f const *matrix = (transform4x3f const *)bound;
                    matrix4x3_unapply_point(matrix, &adjacent.position, &adjacent.position);
                    matrix4x3_unapply_plane(matrix, &adjacent.plane, &adjacent.plane);
                    matrix4x3_unapply_vector(matrix, &delta, &delta);
                    g_decal_placement_pass_kind = 2;
                    decal_place_chain(&mesh->view, matrix, tag_index, &adjacent, &delta,
                        radius, false, unknown1, 0);
                }
            }
        }
        if (!world_hit)
        {
            vector3f axes[6] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
            for (long j = 0; j < sizeof(axes) / sizeof(axes[0]); ++j)
            {
                s_decal_placement world;
                world.material_type = -1;
                point3f origin;
                point_offset_along_vector(&center, &axes[j], 0.01f, &origin);
                vector3f ray;
                vector3f_scale(&axes[j], search_radius * 2.0f, &ray);
                if (collision_trace_line(0x20800007, &origin, &ray, -1, -1,
                    (s_collision_test_result *)&world) && world.collision_type == 1)
                {
                    g_decal_placement_pass_kind = 3;
                    if (decal_place_chain((s_decal_mesh_view const *)g_structure_collision_bsp, 0, tag_index,
                        &world, &ray, radius, false, unknown1, 0))
                        break;
                }
            }
        }
    }
    if (deterministic)
        g_random_seeds->seed = saved_seed;
}
