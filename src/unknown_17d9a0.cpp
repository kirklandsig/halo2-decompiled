// @flags /O2 /arch:SSE /Gr
/* UNKNOWN_17D9A0.CPP: decal placement and rendering (0x17d9a0 onwards) */

#include "unknown_11c920.h"
#include "vector_products.h"
#include "vector2f_products.h"
#include "segment_sphere.h"
#include "unknown_0259d0.h"
#include "normalize3d.h"
#include <float.h>
#include "globals.h"
#include "unknown_03bcb0.h"
#include "unknown_1428b0.h"
#include <string.h>
#include <math.h>

#include "cluster_marks_storage.h"
short __stdcall function_14a5b0(short cluster_index, point3f const *point, real radius, short maximum_count, short *clusters);

struct s_decal_cluster_17e490
{
	byte unknown00[0x98];
	long count;
	short *indices;
	byte unknowna0[0x10];
};

struct s_decal_bound_17e490
{
	byte unknown00[0x34];
	short mesh_index;
	byte unknown36[6];
	point3f center;
	real radius;
	byte unknown4c[0xc];
};

struct s_decal_bsp_17e490
{
	byte unknown00[0xa0];
	s_decal_cluster_17e490 *clusters;
	byte unknowna4[0x98];
	byte *meshes;
	byte unknown140[4];
	s_decal_bound_17e490 *bounds;
};

// @retail 0x17e490
long function_17e490(long excluded, short cluster_index, point3f const *point, real radius, long maximum_count, s_decal_bound_17e490 **output)
{
	short clusters[512];
	short count = 0;
	if (cluster_index != NONE)
	{
		if (radius > 0.0f)
		{
			g_4e7414++;
			g_4e7411 = true;
			count = function_14a5b0(cluster_index, point, radius, 512, clusters);
			g_4e7411 = false;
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
		s_decal_cluster_17e490 *cluster = &((s_decal_bsp_17e490 *)g_4e0348)->clusters[clusters[i]];
		for (long j = 0; j < cluster->count; ++j)
		{
			long index = cluster->indices[j];
			dword bit = 1 << (index & 31);
			if (!(visited[index >> 5] & bit) && result < maximum_count)
			{
				s_decal_bound_17e490 *bound = &((s_decal_bsp_17e490 *)g_4e0348)->bounds[index];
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

struct s_decal_mesh_face
{
	short plane_index;
	word first_edge;
	byte unknown04[4];
};

struct s_decal_quad_17d9a0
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

short function_120850(vector3f const *v);

inline void point2f_set(point2f *point, real x, real y);

/* the quad corner at (bounds[x], bounds[y]) on the matrix's forward/left plane */
PRIVATE inline real *decal_corner_point_17d9a0(transform4x3f const *matrix, real const *bounds, long x, long y, real *point)
{
	point[0] = matrix->forward.i * bounds[x] + matrix->left.i * bounds[y] + matrix->position.x;
	point[1] = matrix->left.j * bounds[y] + matrix->forward.j * bounds[x] + matrix->position.y;
	point[2] = matrix->forward.k * bounds[x] + matrix->left.k * bounds[y] + matrix->position.z;
	return point;
}

/* drops the axis the plane faces: the two remaining coordinates, in the table's order */
inline void decal_project_point_17d9a0(real const *point, short axis, bool side, point2f *out)
{
	point2f_set(out, point[g_440b94[axis * 2 + side][0]], point[g_440b94[axis * 2 + side][1]]);
}

// @retail 0x17d9a0
void function_17d9a0(transform4x3f const *matrix, real const *bounds, s_decal_quad_17d9a0 *quad)
{
	real point[3];
	quad->matrix = *matrix;
	quad->bounds = *(box2f const *)bounds;
	plane3f_from_normal_and_point(&quad->plane, &matrix->up, &matrix->position);
	quad->axis = function_120850(&quad->plane.n);
	quad->positive = ((real const *)&quad->plane.n)[quad->axis] > 0.0f;
	decal_project_point_17d9a0(decal_corner_point_17d9a0(matrix, bounds, 0, 2, point), quad->axis, quad->positive, &quad->corners[0]);
	decal_project_point_17d9a0(decal_corner_point_17d9a0(matrix, bounds, 1, 2, point), quad->axis, quad->positive, &quad->corners[1]);
	decal_project_point_17d9a0(decal_corner_point_17d9a0(matrix, bounds, 1, 3, point), quad->axis, quad->positive, &quad->corners[2]);
	decal_project_point_17d9a0(decal_corner_point_17d9a0(matrix, bounds, 0, 3, point), quad->axis, quad->positive, &quad->corners[3]);
	vector2d_from_points2d(&quad->corners[0], &quad->corners[1], (point2f *)&quad->edges[0]);
	vector2d_from_points2d(&quad->corners[0], &quad->corners[3], (point2f *)&quad->edges[1]);
	if (quad->edges[0].i * quad->edges[0].i + quad->edges[0].j * quad->edges[0].j > 0.0001f &&
		quad->edges[1].i * quad->edges[1].i + quad->edges[1].j * quad->edges[1].j > 0.0001f)
		quad->inverse_determinant = 1.0f / cross_product2d(&quad->edges[0], &quad->edges[1]);
	else
		quad->inverse_determinant = 0.0f;
}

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

// @retail 0x17d900
real function_17d900(s_decal_mesh_view const *mesh, long face_index, plane3f const *plane)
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

struct s_decal_vertex_17dd80
{
	point3f position;
	point2f texture;
};

struct s_decal_output_17dd80
{
	s_decal_vertex_17dd80 vertices[1024];
	short vertex_count;
	short polygon_sizes[1024];
	short polygon_count;
};

struct s_decal_limits_17dd80
{
	real maximum_angle;
	real adjacent_angle;
	real radius_scale;
	long flags;
};

PRIVATE s_decal_limits_17dd80 const g_444a38[4] =
{
	{ 40.0f, 110.0f, 1.5f, 1 },
	{ 40.0f, 110.0f, 1.5f, 1 },
	{ 40.0f, 110.0f, 1.5f, 1 },
	{ 10.0f, 10.0f, 1.5f, 0 }
};
point2f g_55ec10[2][12];

struct s_bsp3d;
struct plane2f { vector2f n; real d; };
plane3f *bsp3d_get_plane(s_bsp3d const *bsp, long plane_index, plane3f *plane);
real function_11cf50(vector3f const *a, vector3f const *b);
real *function_120790(real const *plane, real const *point, short axis, byte side, real *out);
short function_23a6f0(point2f *output, short count, point2f const *points,
	plane2f const *plane, short capacity, dword *point_mask, bool *clipped, real epsilon);

PRIVATE __forceinline void decal_add_adjacent_17dd80(s_decal_mesh_view const *mesh, s_decal_mesh_edge const *edge,
	bool reverse, point3f const *start, s_decal_quad_17d9a0 const *quad, real radius, short mode, long *adjacent, short *count)
{
	if (*count < 1024)
	{
		point3f const *end = &mesh->vertices[edge->vertices[reverse]].position;
		vector3f direction;
		vector3d_from_points3d(start, end, &direction);
		if (function_11e5e0(start, &direction, &quad->matrix.position, g_444a38[mode].radius_scale * radius))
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

// The clip line is built as 0x239b80 builds its line. 0x120790 takes its output last, as 0x120810 does: retail forms the
// vertex address ahead of the side at that call.
// @retail 0x17dd80
void __stdcall function_17dd80(s_decal_mesh_view const *mesh, s_decal_quad_17d9a0 const *quad,
	s_decal_output_17dd80 *output, long face_index, bool gather, real radius, short mode,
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
	real angle = function_11cf50(&plane.n, &quad->plane.n);
	if (g_444a38[mode].maximum_angle * 0.017453292f >= angle &&
		function_17d900(mesh, face_index, &quad->plane) < radius * 0.05f)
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
			polygon_points = g_55ec10[iteration & 1];
			if (iteration == 0)
			{
				point3f const *first_vertex = &mesh->vertices[edge->vertices[reverse]].position;
				decal_project_point_17d9a0((real const *)first_vertex, quad->axis, quad->positive, &previous);
			}
			point2f current;
			decal_project_point_17d9a0((real const *)vertex, quad->axis, quad->positive, &current);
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
				point_count = function_23a6f0(polygon_points, point_count, points, &clip, 12, &point_mask, &clipped, 0.0f);
				if (gather && clipped)
					decal_add_adjacent_17dd80(mesh, edge, reverse, vertex, quad, radius, mode, adjacent, &count);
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
		if (point_count >= 3 && point_count <= 1024 - output->vertex_count && !(face->unknown04[0] & 0x2b))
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
				function_120790((real const *)&plane, (real const *)&polygon_points[i], quad->axis, quad->positive,
					(real *)&output->vertices[output->vertex_count].position);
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
			decal_add_adjacent_17dd80(mesh, edge, reverse, &mesh->vertices[edge->vertices[!reverse]].position, quad, radius,
				mode, adjacent, &count);
			edge_index = edge->next_edges[reverse];
		} while (edge_index != face->first_edge);
		if (g_444a38[mode].adjacent_angle * 0.017453292f >= angle && other_count < 1024)
			secondary[other_count++] = face_index;
	}
	if (gather)
	{
		*adjacent_count = count;
		*secondary_count = other_count;
	}
}

/* the state a decal is placed with (0x5c bytes) */
struct s_decal_placement
{
	long unknown00;
	long unknown04;
	point3f position;
	long unknown14;
	long unknown18;
	long unknown1c;
	long unknown20;
	short unknown24;
	byte unknown26[2];
	plane3f plane;
	long unknown38;
	long unknown3c;
	long unknown40;
	short unknown44;
	short unknown46;
	long unknown48;
	long unknown4c;
	long unknown50;
	long unknown54;
	byte unknown58;
	byte unknown59;
	short unknown5a;
};

// @retail 0x17ed70
void decal_placement_copy(s_decal_placement const *in, s_decal_placement *out)
{
	out->unknown00 = in->unknown00;
	out->unknown04 = in->unknown04;
	out->position = in->position;
	out->unknown14 = in->unknown14;
	out->unknown18 = in->unknown18;
	out->unknown1c = in->unknown1c;
	out->unknown20 = in->unknown20;
	out->unknown24 = in->unknown24;
	out->plane = in->plane;
	out->unknown38 = in->unknown38;
	out->unknown3c = in->unknown3c;
	out->unknown40 = in->unknown40;
	out->unknown44 = in->unknown44;
	out->unknown46 = in->unknown46;
	out->unknown48 = in->unknown48;
	out->unknown4c = in->unknown4c;
	out->unknown50 = in->unknown50;
	out->unknown54 = in->unknown54;
	out->unknown58 = in->unknown58;
	out->unknown59 = in->unknown59;
	out->unknown5a = in->unknown5a;
}

struct s_decal_projection_17fd20
{
	s_decal_quad_17d9a0 quad;
	real orientation_bounds[6];
	real radius;
	transform4x3f matrix;
	box2f bounds;
};

PRIVATE __forceinline void decal_face_plane_17fd20(s_decal_mesh_view const *mesh, long face_index, plane3f *plane)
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

real function_50650(real cosine);

PRIVATE __forceinline real decal_normal_angle_17fd20(vector3f const *a, vector3f const *b)
{
	if (*(dword const *)&a->i == *(dword const *)&b->i &&
		*(dword const *)&a->j == *(dword const *)&b->j &&
		*(dword const *)&a->k == *(dword const *)&b->k)
		return 0.0f;
	real cosine = dot3f(a, b);
	cosine = cosine < -1.0f ? -1.0f : cosine > 1.0f ? 1.0f : cosine;
	return function_50650(cosine);
}

PRIVATE __forceinline void decal_rotate_vector_17fd20(transform4x3f const *m,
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

PRIVATE __forceinline void decal_matrix3x3_rotation_17fd20(matrix3x3 *m, vector3f const *axis, real sine, real cosine)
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

PRIVATE __forceinline void decal_transform_rotation_17fd20(transform4x3f *matrix, vector3f const *axis, real sine, real cosine)
{
	matrix->scale = 1.0f;
	decal_matrix3x3_rotation_17fd20(&matrix->rotation, axis, sine, cosine);
	matrix->position.z = 0.0f;
	matrix->position.y = 0.0f;
	matrix->position.x = 0.0f;
}

// @retail 0x17fd20
void function_17fd20(s_decal_mesh_view const *mesh, long tag_index,
	s_decal_output_17dd80 *output, s_decal_projection_17fd20 *projection, s_decal_placement const *placement)
{
	long faces[1024];
	long secondary[1024];
	byte const *definition = g_4e3b44[tag_index & 0xffff].bytes;
	output->polygon_count = 0;
	output->vertex_count = 0;
	faces[0] = placement->unknown50;
	short face_count = 1;
	short secondary_count = 0;
	for (short i = 0; i < face_count;)
	{
		long face = faces[i++];
		function_17dd80(mesh, &projection->quad, output, face, true, projection->radius,
			*(short const *)(definition + 2), faces, &face_count, secondary, &secondary_count);
	}
	if ((byte)g_444a38[*(short const *)(definition + 2)].flags)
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
				decal_face_plane_17fd20(mesh, first_face, &first_plane);
				faces[group_count++] = first_face;
				secondary[i] = NONE;
				for (j = i + 1; j < secondary_count; ++j)
				{
					face = secondary[j];
					if (face != NONE)
					{
						plane3f plane;
						decal_face_plane_17fd20(mesh, face, &plane);
						if (g_444a38[*(short const *)(definition + 2)].maximum_angle * 0.017453292f >= decal_normal_angle_17fd20(&first_plane.n, &plane.n) &&
							projection->radius * 0.05f > function_17d900(mesh, face, &first_plane) &&
							projection->radius * 0.05f > function_17d900(mesh, first_face, &plane))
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
						if (selected_face == NONE || (selected_minimum >= minimum && selected_maximum >= maximum))
						{
							decal_face_plane_17fd20(mesh, face, &selected_plane);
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
				s_decal_quad_17d9a0 quad;
				if (normalize3d(&axis) > 0.0f)
				{
					vector3f cross;
					cross3f(&selected_plane.n, &projection->quad.plane.n, &cross);
					real sign = dot3f(&cross, &axis) < 0.0f ? 1.0f : -1.0f;
					real angle = decal_normal_angle_17fd20(&selected_plane.n, &projection->quad.plane.n) * sign;
					real sine = (real)sin(angle);
					real cosine = (real)cos(angle);
					transform4x3f rotation;
					decal_transform_rotation_17fd20(&rotation, &axis, sine, cosine);
					transform4x3f matrix;
					vector3d_from_points3d(&start, &projection->matrix.position, (vector3f *)&matrix.position);
					decal_rotate_vector_17fd20(&rotation, (vector3f *)&matrix.position, (vector3f *)&matrix.position);
					decal_rotate_vector_17fd20(&rotation, &projection->matrix.forward, &matrix.forward);
					decal_rotate_vector_17fd20(&rotation, &projection->matrix.left, &matrix.left);
					decal_rotate_vector_17fd20(&rotation, &projection->matrix.up, &matrix.up);
					matrix.position.x += start.x;
					matrix.position.y += start.y;
					matrix.position.z += start.z;
					matrix.scale = 1.0f;
					function_17d9a0(&matrix, (real const *)&projection->bounds, &quad);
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
					function_17dd80(mesh, &quad, output, faces[j], false, projection->radius,
						*(short const *)(definition + 2), 0, 0, 0, 0);
				}
				remaining -= group_count;
			}
		}
	}
}

struct s_decal_bitmap_view_17ef10;
struct s_decal_sprite_sequence;
struct s_decal_sprite_frame;

/* Layout recovered from the preparation, projection and commit accesses. */
struct s_decal_preparation_17ef10
{
    s_decal_projection_17fd20 projection;
    box2f texture_bounds;
    short sequence_index;
    short frame_index;
    short bitmap_index;
    short unknown102;
    s_decal_bitmap_view_17ef10 *field_104_2;
    s_decal_sprite_sequence *sequence;
    s_decal_sprite_frame *frame;
};

struct s_decal_chain_state_17ee20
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

struct s_180d84;
struct s_cluster_query;
struct s_180d81;
struct s_180d83;
long __stdcall function_180d80(s_180d84 const *preparation,
    transform4x3f const *transform, long tag_index,
    s_cluster_query const *placement, bool unknown0,
    s_180d81 const *output, s_180d83 *state);
bool function_17ef10(transform4x3f const *transform, long tag_index,
    s_decal_placement const *placement, vector3f const *direction, real radius,
    bool unknown0, short unknown1, long unknown2,
    s_decal_preparation_17ef10 *preparation, s_decal_chain_state_17ee20 *state);

// @retail 0x17ee20
bool function_17ee20(s_decal_mesh_view const *mesh,
    transform4x3f const *transform, long tag_index,
    s_decal_placement const *placement, vector3f const *direction, real radius,
    bool unknown0, long unknown1, long unknown2)
{
    bool result = false;
    s_decal_chain_state_17ee20 state;
    memset(&state, 0, sizeof(state));
    // retail stores the flag byte again after the seven dword clears
    state.reuse = false;
    while (tag_index != -1 && (short)placement->unknown20 != -1)
    {
        s_decal_preparation_17ef10 preparation;
        memset(&preparation, 0, sizeof(preparation));
        s_decal_output_17dd80 output;
        if (!function_17ef10(transform, tag_index, placement, direction, radius,
            unknown0, unknown1, unknown2, &preparation, &state))
            break;
        output.polygon_count = 0;
        function_17fd20(mesh, tag_index, &output, &preparation.projection, placement);
        tag_index = function_180d80((s_180d84 const *)&preparation,
            transform, tag_index, (s_cluster_query const *)placement, unknown0,
            (s_180d81 const *)&output, (s_180d83 *)&state);
        if (output.polygon_count > 0)
            result = true;
    }
    return result;
}

struct s_decal_recent_17ef10
{
    long tag_index;
    point3f position;
    real radius;
    point3f unknown14;
    long unknown20;
    real expires;
    dword frame;
};
struct s_decal_globals;
extern s_decal_globals *g_4ea94c;
extern __int64 g_485aa0;
long g_46dd4c = NONE;
point3f g_510c80;
short g_468cac[8] = {1, 1, -1, -1, 0, 1, 0, -1};
short g_468cc0[8] = {1, -1, -1, 1, 1, 0, -1, 0};

struct s_decal_definition_17ef10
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
struct s_decal_bitmap_view_17ef10
{
    short type;
    byte unknown02[0x3c - 2];
    long sequence_count;
    byte *sequences;
    long bitmap_count;
    byte *bitmaps;
};
struct s_decal_sprite_definition;
bool function_17cb00(s_decal_sprite_definition const *definition,
    short sequence_index, short frame_index, real scale,
    box2f *texture_bounds, box2f *position_bounds);
void function_142390(plane3f const *plane, transform4x3f *out);
vector3f *function_11d000(vector3f const *v, vector3f *out);

PRIVATE __forceinline real decal_time_17ef10()
{
    return g_510c54 && g_510c54->active
        ? (real)g_510c54->game_time * g_510c54->rate : 0.0f;
}

/* The shared scale-and-rotate functions 0x142570, 0x142640 and 0x1427f0, which
   retail expands inside 0x17ef10 (their scale tests are at 0x17ef6b, 0x17f501
   and 0x17f5bf, and 0x17f3c1). */
PRIVATE __forceinline void decal_point_to_world_17ef10(transform4x3f const *matrix,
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

PRIVATE __forceinline void decal_vector_to_world_17ef10(transform4x3f const *matrix,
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

PRIVATE __forceinline void decal_vector_to_local_17ef10(transform4x3f const *matrix,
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

/* Fills a slot of the recent-decal list; retail has it twice inside 0x17ef10,
   for the first empty slot (its lifetime test is at 0x17f2b4) and for the
   oldest one (0x17f222). The frame is the low half of the 64-bit counter at
   0x485aa0, which retail reads after the store of the expiry. */
PRIVATE __forceinline void decal_recent_fill_17ef10(s_decal_recent_17ef10 *entry,
    s_decal_definition_17ef10 const *definition, long tag_index,
    point3f const *position, real scale)
{
    entry->tag_index = tag_index;
    entry->position = *position;
    entry->radius = definition->maximum_radius * scale;
    entry->unknown14 = g_510c80;
    entry->unknown20 = g_46dd4c;
    entry->expires = 0.0f;
    entry->frame = *(dword const *)&g_485aa0;
    real const *lifetime = &definition->lifetime;
    if (*lifetime != 0.0f)
    {
        real time = decal_time_17ef10();
        entry->expires = *lifetime + time;
    }
}

// @retail 0x17ef10
bool function_17ef10(transform4x3f const *transform, long tag_index,
    s_decal_placement const *placement, vector3f const *direction, real radius,
    bool unknown0, short unknown1, long unknown2,
    s_decal_preparation_17ef10 *preparation, s_decal_chain_state_17ee20 *state)
{
    s_decal_definition_17ef10 const *definition =
        (s_decal_definition_17ef10 const *)g_4e3b44[tag_index & 0xffff].bytes;
    point3f position = placement->position;
    bool result = true;
    if (transform)
        decal_point_to_world_17ef10(transform, &placement->position, &position);
    if (definition->nearby_limit > 0 && !unknown2)
    {
        real scale = definition->nearby_scale;
        real now = decal_time_17ef10();
        long count = 0;
        if (scale == 0.0f)
            scale = 1.0f;
        for (long i = 0; i < 24; ++i)
        {
            s_decal_recent_17ef10 const *entry = &((s_decal_recent_17ef10 *)((byte *)g_4ea94c + 0x380c))[i];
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
            s_decal_recent_17ef10 *entry = &((s_decal_recent_17ef10 *)((byte *)g_4ea94c + 0x380c))[j];
            if (!entry->tag_index || (entry->expires > 0.0f && now > entry->expires))
            {
                decal_recent_fill_17ef10(entry, definition, tag_index, &position, scale);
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
            s_decal_recent_17ef10 *entry = &((s_decal_recent_17ef10 *)((byte *)g_4ea94c + 0x380c))[chosen];
            decal_recent_fill_17ef10(entry, definition, tag_index, &position, scale);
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
            function_142390(&placement->plane, &basis);
            vector3f local;
            decal_vector_to_local_17ef10(&basis, direction, &local);
            long selected = 4;
            real minimum = FLT_MAX;
            for (long k = 0; k < 8; ++k)
            {
                vector2f axis;
                axis.i = (real)g_468cac[k];
                axis.j = (real)g_468cc0[k];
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
                tangent.i = (real)g_468cac[selected];
                tangent.j = (real)g_468cc0[selected];
                tangent.k = 0.0f;
                perpendicular.i = (real)g_468cc0[selected];
                perpendicular.j = (real)-g_468cac[selected];
                perpendicular.k = 0.0f;
                decal_vector_to_world_17ef10(&basis, &tangent, &tangent);
                decal_vector_to_world_17ef10(&basis, &perpendicular, &perpendicular);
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
            state->angle = function_259d0(&g_4e7408->seed, NULL, 0, 0.0f, 6.2831854820251465f);
        real angle = state->angle;
        cosine = (real)cos(angle);
        sine = (real)sin(angle);
        function_11d000(&normal, &tangent);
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

    preparation->field_104_2 = (s_decal_bitmap_view_17ef10 *)g_4e3b44[definition->bitmap_index & 0xffff].bytes;
    if (preparation->field_104_2->sequence_count > 0)
    {
        if (unknown1 != NONE)
            preparation->sequence_index = unknown1;
        else
        {
            if (!state->reuse)
                state->sequence_choice = random_index(&g_4e7408->seed, (short)((short)preparation->field_104_2->sequence_count - 1));
            preparation->sequence_index = (short)(state->sequence_choice < 0 ? 0
                : state->sequence_choice > preparation->field_104_2->sequence_count - 1
                    ? preparation->field_104_2->sequence_count - 1 : state->sequence_choice);
        }
    }
    else
        preparation->sequence_index = 0;
    preparation->frame_index = 0;
    if (radius == 0.0f)
        radius = 1.0f;
    if (!state->reuse)
        state->radius_fraction = function_x82e52f(&g_4e7408->seed, NULL, 0);
    preparation->projection.radius = ((definition->maximum_radius - definition->minimum_radius)
        * state->radius_fraction + definition->minimum_radius) * radius;
    if (preparation->field_104_2->type == 3 && function_17cb00((s_decal_sprite_definition const *)definition,
        preparation->sequence_index, 0, preparation->projection.radius,
        &preparation->texture_bounds, &preparation->projection.bounds))
    {
        preparation->sequence = (s_decal_sprite_sequence *)(preparation->field_104_2->sequences + preparation->sequence_index * 0x3c);
        preparation->frame = (s_decal_sprite_frame *)(*(byte **)((byte *)preparation->sequence + 0x38) + preparation->frame_index * 0x20);
        preparation->bitmap_index = *(short *)preparation->frame;
    }
    else
    {
        real aspect = 1.0f;
        if (definition->flags & 0x100)
        {
            byte *data = preparation->field_104_2->bitmaps + preparation->bitmap_index * 0x74;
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
        s_bitmap_predict_view *data = (s_bitmap_predict_view *)(preparation->field_104_2->bitmaps + preparation->bitmap_index * 0x74);
        D3DTexture *texture = NULL;
        if (data->last_frame > g_4e6488)
            texture = data->texture;
        if (!texture)
        {
            _mm_prefetch((char const *)&data->flags, _MM_HINT_T0);
            _mm_prefetch((char const *)&data->data_offset, _MM_HINT_T0);
            _mm_prefetch((char const *)&data->data_offset1, _MM_HINT_T0);
            _mm_prefetch((char const *)&data->data_offset2, _MM_HINT_T0);
            _mm_prefetch((char const *)data->texture, _MM_HINT_T0);
            if (!texture_cache_bitmap_get_texture((s_bitmap_data *)data, 2, 0.0f)
                && !function_12ce00((s_bitmap_data *)data, 2, 0.0f))
                result = false;
        }
    }
    if (result)
    {
        function_17d9a0(&preparation->projection.matrix, (real const *)&preparation->projection.bounds, &preparation->projection.quad);
        preparation->projection.orientation_bounds[0] = preparation->projection.orientation_bounds[1] = preparation->projection.matrix.up.i;
        preparation->projection.orientation_bounds[2] = preparation->projection.orientation_bounds[3] = preparation->projection.matrix.up.j;
        preparation->projection.orientation_bounds[4] = preparation->projection.orientation_bounds[5] = preparation->projection.matrix.up.k;
    }
    return result;
}

struct s_effect_source;
struct s_collision_result_1697c0;
struct s_slot_entry_list;
extern s_slot_entry_list *g_4e0340;
bool g_46dd48 = true;
real function_30bf0(vector3f *vector);
bool __stdcall function_1697c0(long flags, point3f const *point, vector3f const *vector,
    long ignore_object_index, long ignore_unit_index, s_collision_result_1697c0 *result);
plane3f *function_1428b0(transform4x3f const *matrix, plane3f const *plane, plane3f *out);
int __stdcall function_1429d0(transform4x3f const *matrix, long count,
    point3f const *source, point3f *destination);

// score 363 (was 430): kept in M3 lane 13 r163 (h2m fast with both matched callers 0x17a8a0 and 0x23aad0, plain check
// 363, callers MATCH): the deterministic restore and the neighbour search as one exit (search under `!deterministic &&
// radius test && (world hit || excluded bound)`, then `if (deterministic)` restore), 430 -> 368 at retail's 1787 B;
// `cluster` as a `long` (retail stores it as a sign-extended dword) 363 (428 on the old body). Left: frame 0x1178
// against 0x1170; retail keeps the vector in EBP, the source in ESI, the point in EDI and the sixth argument in BL with
// `excluded` in memory, where this build keeps `excluded` in EDI, the point in ESI and the source in EBX; the search
// radius is x87 with a float 0.25 in retail (a double constant here; `0.25f` in the double expression folds to the same
// double constant, 363). Leads, not kept: the sixth parameter as a `bool` (retail tests it as BL, pushes the register
// whole to 0x17ee20's bool argument and re-reads the argument byte at the end; the callers' declarations follow, both
// callers still match) 429 on the old body, 421 with the long cluster, 385 on the kept body; the restore test after the
// radius test (retail's test order) 390; the collision query only for a missing or type-4 source and that test repeated
// to pick the collision record, as retail does with no found flag, 414; the old body's returns with the three
// constant-initialised locals declared above the seed block 443; `deterministic` declared first 417; the placement
// pointer declared first 387.
// M3 lane 7 r235 (plain checks: the reduced image builds this function at 415 even with the whole file listed or the
// full ballast link): kept, the search radius as plain float math (`radius * definition->maximum_radius * 0.25f`,
// retail's x87 sequence and float constant, the double casts gone) 363. A frame trace explains the 8 extra bytes: the
// `deterministic` local takes a 4-byte slot and the case-3 mesh pointer is spilled, where retail keeps the sixth
// argument (a bool) in EBX and later the mesh there. Tried: the axes loop bounded by NUMBEROF(axes) 363 (retail's
// unsigned `jb`); the neighbour placement renamed to sort after the collision record 363 (its slot does not move);
// the sixth parameter as bool on this body 385 (frame 0x1174; the argument is read from memory and `excluded` keeps
// EDI), with the constant-initialised locals above the seed block 412, with the float radius 385; the radius with a
// double `0.25` and no casts 398 (1773 B).
// Gemini lane GA r31 (not kept): 338 at 1787 B (frame 0x1170; retail's registers for the vector, the source, the
// point and the sixth argument up to line 61) by dropping the `deterministic` local for the parameter test, declaring
// world_hit, excluded and cluster above the seed block, the seed as bits[2] ^ bits[1] ^ bits[0], the mesh as `meshes +
// mesh_index * 0xc8` with + 0x70 at the two calls, the tail guard in retail's test order (alone 355), `bound` on the
// left of the neighbour test, an unsigned axes counter and the existing vector3d_from_points3d and vector3f_scale for
// the direction and the rays. Most of that gain is declaration, statement and operand order, kept only with a byte
// match, so it is held as a lead; the rest alone (the parameter test, the two helpers and the unsigned counter in this
// body's order) is 393 in the full check. vector3f_add_scaled was left out: it adds a helper instance in this file and
// moves the whole-image canaries 0x1c4590 and 0x24cf66. Also from that round: retail's sixth parameter is a bool (with
// the callers changed, retail's mov ebx); retail tests `!source || source->unknown00 == 4` again after 0x1697c0 (4
// instructions, 1787 B) and keeps `collision` and `axes` at the same stack offset with `adjacent` at 0xc8. Tried: the
// bool parameter with a found flag, a scoped collision record, an outer adjacent record and plain axes, about 390; the
// short-circuit `(source && source->unknown00 != 4) || function_1697c0(...)` and its spellings 349 (retail's size and
// re-test, but -1 and the radius take EBP, the vector moves to EBX and the sixth argument to CL).
// M3 lane 15 r156 (plain checks with 0x17a8a0, 0x23aad0, 0x17ee20, 0x17e490 and 0x17ed70, all MATCH each run; the
// reduced image still builds this file's cluster differently). Lead, not kept (held as a patch; match-only forms): 245 at
// 1787 B with frame 0x1170, retail's frame offsets and retail's registers through the head and the tail guard (aligned
// rows 54). It is the sixth parameter as `bool deterministic` (no local; both callers' declarations follow) with: the
// head from the collision record through the type arms in its own block (the axes table then shares the record's slot,
// as retail); the collision query only for a missing or type-4 source and that test repeated inside the found block to
// pick the record (`if (!placement || placement->unknown00 == 4) placement = &collision;`, retail's re-test); the mesh as
// the 0xc8-byte record pointer with + 0x70 added at both 0x17ee20 calls (retail's `add ebx, 0x70`: the case-3 mesh then
// holds EBX and the frame drops to 0x1170); the tail guard in retail's test order (radius, parameter, hit or excluded:
// this moves the parameter into EBX, the vector into EBP from entry, the source into ESI and the point into EDI);
// world_hit declared above the seed block; `bound ==` on the left of the neighbour test; the axes loop bounded by
// `sizeof(axes) / sizeof(axes[0])` (retail's `jb`). Steps: the bool parameter alone 385 (1776 B), with the block 404,
// with the re-test 352, with the mesh record 414 (frame 0x1170, the -1 constant takes EBP), with the tail order 251, with
// world_hit above the seed block 245, with the bound and the axes bound 245. Left on that lead: retail's two -1 entry
// stores ahead of the seed test (any -1 local declared above the seed block brings the constant back into EBP: all three
// 353, in main's order 353, excluded or cluster alone 352/352); the copy's `lea eax, [esp + 0x6c]` (ours reuses the
// compare's ECX, 2 bytes short, which also changes the neighbour loop's padding); the neighbour loop's direction loads in
// xmm1/xmm2/xmm3 for i/j/k where retail has xmm3/xmm1/xmm2 (the order follows the origin rows' loads, reversed: with the
// rows written y, z, x the loads take retail's registers but the j and k products still differ); the axes loop's pointer
// base (+0x70 against retail's +0x74: the rays through vector3f_scale or a named axis pointer give retail's base but turn
// the ray product round). Other forms: the head as a file-local forceinline helper with out-pointers 357 (1771 B, the
// out-pointers are scalar-replaced); `&collision != placement` 252 (the compare turns round); the scaling through
// vector3f_scale 247 (same loop code); the origin through vector3f_add_scaled the same code (fast screen); the natural
// forms alone (bool parameter, axes bound, world_hit above the seed block) 385; the bool parameter with world_hit,
// excluded and cluster above the seed block and the tail order, without the block 379 (callers 0x17a8a0 and 0x23aad0 lost).
// M3 lane GB r38 (18 plain trials with 0x17a8a0, 0x23aad0, 0x17ee20, 0x17e490 and 0x17ed70 MATCH unless noted; control 363):
// on HEAD, typed s_decal_mesh_def_17e670 (+0x70 mesh_data) 384 (1769 B, frame 0x1174), + separate neighbour vector3f delta
// 384 (same code), + vector3f_scale / inline search_radius * 2.0f / dword j 385 (1768 B), + c_type_47f957 unknown24 385
// (0x17ed70 stays MATCH). On r156's 245 lead (re-measured 245 at 1787 B, +0x4e with typed s_decal_mesh_def_17e670):
// short-circuit `||` form 389 (with sep delta + inline length 359, with length before axes + vector3f_scale 367 recovering
// lea esi,[esp+0x74] without reversing ray products, with c_type_47f957 + -1 above seed 385, with direction/start in head
// block 362); on the 245 base, s_decal_placement world at top of axes loop + length before axes + vector3f_scale 246 (with
// vector3f_add_scaled) / 247 (with c_type_47f957), fixing world.unknown24=-1 placement; vector3f_add_scaled + vector3f_scale
// in neighbour loop 245 (same neighbour XMM code); decal_placement_copy(out, in) 319-356 (breaks 0x17ed70 at 42, confirming
// (in, out) is retail's parameter order). Body unchanged.
// M3 lane 1 r181 (fast screen with the file's matched functions, 0x22bbca, 0x17a8a0 and 0x23aad0, all MATCH; it reads 363
// here as in the full build; body unchanged): the seed XORed high word first 363, with the constant first 363, from the
// point's components read as dwords 363 (all the same code); the neighbour loop's mesh lookup inside the hit block 416
// (1761 B); the neighbour record's -1 initialiser just before its collision query 363.
// M3 lane 6 r258 (plain checks with 0x17ef10's file mates, 0x17a8a0 and 0x23aad0, all MATCH; control 363): the
// `deterministic` local dropped for `(byte)unknown0` tested and passed at each use (the parameter kept a long) 383; the
// axes counter as a dword 363 (retail's `jb` now, the score unchanged); both 383; the world arm storing `center` to
// g_510c80 as the mesh arm does 363 (same code); `center` assigned once ahead of the two type arms 431 (1761 B).
// M3 lane 1 r185 (h2m fast with this file's functions, 0x22bbca, 0x17a8a0 and 0x23aad0; plain check 355 with the callers
// and 0x17fd20 MATCH). 363 -> 355, not kept at review (operand order is kept only when it finishes a byte match; a lead):
// the neighbour search's guard tested in the order retail executes it (the radius product, then the flag, then hit or
// excluded bound; retail reads the definition's radius before it tests the flag).
// Tried: excluded, cluster and world_hit initialised above the seed block (retail stores the two -1s and the false there)
// 361, with world_hit first or cluster first 361/361, with the guard order 353; the sixth parameter declared `bool
// deterministic` with no local (both callers' declarations too) plus that move 412 (1776 B). On 355: that parameter alone
// 409 (both callers lose their match); `bound ==` on the left of the neighbour test 355; the axes counter a dword bounded by
// the table's element count 355; the axes ray through the existing vector3f_scale 349 (lead, under 8), with the neighbour
// direction scaled through it too 349, with the axes origin through vector3f_add_scaled 349; the neighbour direction
// alone through vector3f_scale 355.
// M3 lane 1 r188 (fast screen with this file's functions, 0x22bbca, 0x17a8a0 and 0x23aad0; control 363, the matched ones
// MATCH throughout; body unchanged): a missed query clearing the placement pointer in place of the found flag
// (`placement = query ? &collision : NULL;`, then `if (placement)`) 416 (1773 B); the mesh arm reading the excluded
// bound first and indexing the bounds by it 409 (1760 B); both mesh indices as longs 363; the collision record's -1
// set just ahead of its query 363; the world arm's two position copies as one chained assignment 363 (the last three
// the same code).
// The frame still uses 0x1178 against 0x1170. With the full-score preview, typed instance fields and retaining
// the supplied-record test each gave 363. Searching only after a found hit gave 398, saving the seed only when
// replacing it 402, three component-wise origin loops 1133, the point setter at all three origins 363, a separate
// scaled neighbour ray 368, an axis pointer walk 388, skipping a degenerate neighbour 363, initial-hit scratch
// scoped apart from the neighbour direction 399, a raw mode byte 383, and choosing the record before the query 411.
// GA45 (24 fast trials across 2 batches on faithful 12-VA fast list, control 363 at 1787/1787 B, all 8 matched peers
// MATCH throughout; body unchanged): on HEAD, head `{ ... }` block 397 (1776 B), mesh without +0x70 384 (1769 B), both
// 384, existing `vector3d_from_points3d` + `vector3f_add_scaled` + `vector3f_scale` 357 (1787 B, -6 under bar). On the
// 245 lead (control 245, al 55, mk 33): `vector3f_add_scaled` for neighbour and axes origins 245 (al 50, mk 28), plus
// `world` declared at top of axes loop 245 (al 48, mk 26; fixes `world.unknown24=-1` placement; only 4 hunks remain);
// with `vector3f_scale` for axes ray 245 (al 63, mk 39); neighbour `vector3d_from_points3d` + `vector3f_scale` 247 (al 75);
// neighbour `length` before `origin` 244 (al 68), `length * dir` 245 (al 50); `length` before `axes` 245 (al 89; + `world`
// top 245, al 87), inline `search_radius * 2.0f` in axes 246 (al 65), manual axes origin + `vector3f_scale` 246 (al 61);
// `excluded`/`cluster`/`world_hit` before `if (!g_46dd48) return;` 256 (al 54, mk 32; keeps `vector` in EBP without `-1`
// CSE into `0x1697c0` pushes, confirming why `-1` beats `vector` when initialized after the guard), after guard before
// `definition` 388 (1796 B), after `saved_seed` 353 (with ternary `placement` 352), `short cluster` before seed 409,
// `direction = *vector` before seed 385; ternary `placement` from `source` 357; `if (placement == &collision) ; else`
// 245 (al 50); only `collision` in head block 245 (al 55).
// M3 lane 14 r180 (fast screen with this file's functions, 0x22bbca, 0x17a8a0 and 0x23aad0; control 363, the matched ones
// MATCH unless noted). Reading from the allocator: the placement pointer (priority 165) takes EBX because 0x17ee20
// takes it in EBX, and the sixth argument as a `bool` parameter gets no register candidate (its four uses are
// memory operands, cost 0), where retail loads it whole into EBX at entry, tests BL and pushes EBX at the first
// 0x17ee20 call, then re-reads the stack byte; a forced-ranking search on the bool shape lists eight register
// moves, best single decision the placement EBX -> ESI. Forms: the bool parameter (callers' declarations too) with
// the neighbour direction through vector3d_from_points3d, both origins through vector3f_add_scaled and both scalings
// through vector3f_scale 387 (1774 B); the bool parameter with the two mesh pointers as the 0xc8-byte records and
// + 0x70 at the 0x17ee20 calls 396 (1787 B); the bool parameter with the tail guard in retail's order (radius,
// parameter, hit or excluded) 409 (0x17a8a0 6 and 0x23aad0 32: both lost); the bool parameter with the query under
// `placement && placement->unknown00 != 4 || query` and the missing-or-type-4 test repeated inside to pick the
// collision record 368 (1771 B). Lead, match-only forms (the repeated test and the guard's operand order): those
// two with the bool parameter and the mesh records 282 (1766 B, first difference +0x21, callers MATCH). Restored.
// Taking the excluded bound and center from the mesh copy scored 365, the saved center as point
// input 364, both transforms from the selected hit 378, and both search inputs plus center input 386.
// Saving the world hit before copying scored 390. Carrying the hit kind, classifying the world hit
// before dispatch, or carrying its record scored 403/380/406. Reusing the initial direction for the
// mesh ray scored 361, or 406 after copying the ray in. A separately copied ray also scored 406.
// NOT kept: the two-point gain shares direction buffers that retail keeps apart. The frame stays 0x1178.
// Ending the nearby-list scope before the six probes scored 363, a pointer range 376, a shared
// probe length 402, and returning after a completed world hit 363. Reusing the primary origin for
// the nearby or axial rays scored 402/401, or 400 for one common outward origin. All three shrink
// the frame to 0x116c, four bytes below retail. A common world/instance projection call scored 452.
// Resolving the excluded index from the surviving instance record scored 423, or 406 when the accepted hit
// carries it into the search. Both use a 0x1174 frame. Paired axial probes grouped by axis or by sign scored
// 431/440, a diagonal-initialized table 447, one signed direction 527, and a pair per axis 470. Consuming
// each table entry in place as its scaled ray scored 401 and grew the frame to 0x11b4.
// AO r10 (fast with this file's functions, 0x22bbca, 0x17a8a0 and 0x23aad0, all MATCH each run; control 363). Retail's
// slots: the collision record and the axes table share +0x6c, the neighbour record is at +0xc8 and the probe record at
// +0x124; here the neighbour record shares the axes table's slot and the collision record sits above both. Forms: both
// probe origins through the existing point_offset_along_vector 388 (1791 B); the neighbour origin alone through it 363
// (same code); the sixth parameter as `bool` with the local kept as its copy 386 (1775 B, frame 0x1174: the copy is
// propagated and the parameter still gets no register); the body under `if (g_46dd48)` with no early return 363 (same
// code); the probe record declared once ahead of the axes loop 363; the neighbour record declared once ahead of its loop
// 395 (1792 B); the neighbour direction through vector3d_from_points3d alone 398 (1773 B); the mesh arm's local
// direction declared with `direction` 363.
// W2 r1318 (same fast list, control 363; body unchanged): the flag as a `byte` local copy of the low byte 383, and no
// local with `(byte)unknown0 != 0` at each use 383. Retail pushes the whole dword it loaded into EBX at the first
// 0x17ee20 call (0x17e7fb) and re-reads the byte at 0x17ed47; that needs a `bool` parameter, whose declarations
// are in other files (unknown_175bd0.cpp, unknown_23aa70.cpp), so it is out of this lane's scope.
// F544 (control 363, frame 0x1178). On the bool, scoped hit, mesh base and radius-first lead, discard type 4
// then promote a query hit 382, select inside success 374, resolve to record or null 422. With the repeated
// source test, chain both default indices before seeding 385, carry the supplied record across the seed,
// default before saving it or XOR the point in a loop 353 each. Initial vector3f_assign 316, or ecx, -1
// but both callers lost (6/32). On 245 with the world record first, both origins via real_point3d_set,
// point_offset_along_vector or aggregates 245 each, both rays via vector3f_assign 245, vector3f_scale 246
// (axes base +0x74 but five padding bytes). Input memcpy or initial point setter with early defaults
// 353/353, late defaults and world record first 245/245. NOT kept: order, repeated test and parameter type.
// Still +0x4e on 245, late index stores, copy reuses ECX, neighbour products and axes base differ.
// F556 on the scoped bool form with both -1 indices before seeding and the world record first.
// Begin the collision record before seeding 354 or before normalization 350, scope the initial
// point with the record 350, assign the cluster only on a hit 316 (1774 B), unsigned indices 350.
// Set the material only for a new query 344, select a const hit on success 354, copy the seed
// words with memcpy 420, save the seed only in deterministic mode 313, separate query directions
// 350. NOT kept: type, order and repeated test. The 313 frame is 0x1170 but EBP still carries -1
// through the query instead of the input vector. The original frame remains 0x1178.
// M3 lane GD r89 (19 untried compiled fast trials across 3 batches on faithful 12-VA/9-VA fast lists, all matched
// peers MATCH unless noted; control 363 at 1787/1787 B, +0x1, fr=0x1178, al=176, mk=139; body unchanged): retail's
// caller parameter order `(tag_index, point, vector, radius, unknown0, unknown1, unknown2, source)` (updating both
// callers) ties 363 (`1787 B`, callers MATCH), with `bool deterministic` 385 (`1776 B, fr=0x1174`, callers MATCH),
// with `short unknown1` + `point3f *unknown2` 387 (`1772 B`, callers MATCH), with typed `0xc8`-byte mesh record 396
// (`bool`) / 384 (`long`); on HEAD, typed `s_decal_bound_17e490` (`matrix` + `mesh_index`) and inline seed accessors
// tie 363, scoped head block alone 397 (`1776 B`), scoped ternary query 399 (`1775 B`), `word unknown24 = 0xffff` with
// `vector3f_add_scaled` + `vector3f_scale` + `dword j` 357 (`1787 B, al=152, mk=115`, -6 under bar), `vector3f_add_scaled`
// on `start`/neighbour/axes + `vector3f_scale` 357 (`al=153, mk=116`), and member copy method taking `in` 377 (breaks
// 0x17ed70 at 42). On r156's held 245 lead (`fr=0x1170`, callers MATCH): retail parameter order ties 245 (`al=69,
// mk=58`), + `short unknown1` + `point3f *unknown2` 150 (`1788 B, al=72, mk=62`: positional shift from `movsx`, not
// retail), + all three defaults pre-seed 388 (`1796 B`, `-1` still takes EBP, and 412 with `word unknown24 = 0xffff`);
// axes `vector3f_scale` recovers retail's `lea esi, [esp+0x74]` at 245 (`1787 B, al=61, mk=39`; same 245 with `word
// unknown24 = 0xffff` or member copy taking `out` keeping 0x17ed70 MATCH; member copy taking `in` 160 at `al=59, mk=36`
// while breaking 0x17ed70 at 42). Body unchanged at 363.
// M3 lane GC r88 (25 untried compiled fast trials across 3 batches with all 9 matched peers 0x17e490, 0x17d9a0,
// 0x17d900, 0x17ed70, 0x17fd20, 0x17ee20, 0x22bbca, 0x17a8a0 and 0x23aad0 MATCH every run, 0 caveats on 0x17e670;
// control 363 at 1787/1787 B, +0x1, fr=0x1178, al=319, mk=100; body unchanged): on HEAD (7), `switch (placement->unknown00)`
// 382 (`1776 B`, + existing `c_type_47f957` 382), inline `vector3f_scale` passed directly in `function_1697c0` 357
// (`1787 B`, -6 under bar; + existing `point_offset_along_vector` + `dword j` 357 at `mk=86`; + inline `real_point3d_set`
// 376), `do...while (false)` head 777 (`2095 B`), and diagnostic `decal_placement_copy(out, in)` returning `out` 363
// (`0x17ed70` MATCH). On r156's held 245 lead (`fr=0x1170`, `mk=27`, callers MATCH): `switch (placement->unknown00)` 201
// (`mk=91`), inline `vector3f_scale` in `function_1697c0` 245 (recovers `lea esi, [esp+0x74]` with `mulss xmm1, xmm0`
// on `i`/`j`), `do...while (false)` head with pre-seed `-1` 768 (`2074 B`; + `c_type_47f957` 768; post-seed 735; stops
// `-1` from stealing `EBP`, yielding `or ecx, -1`), `goto` pre-seed 412 (`1796 B`), axes `point_offset_along_vector` /
// manual origin / `length * i, length * j, k * length` all 245, neighbour `length * i, j * length, k * length` / inline
// `vector3f_scale` / `0.01f * dir` / `vector3f_assign` all tie 245 (`191` on the copy-return base), and a 3-iteration
// component loop 625 (`2087 B`). Held diagnostic lead (NOT kept: edits `0x17ed70`'s body and uses the match-only 245
// base): changing `0x17ed70` to `(out, in)` returning `out` (or a member copy method returning `this`) keeps `0x17ed70`
// MATCH (`in` in `ECX`, `out` in `EAX`) and fixes the `mov ecx, esi; lea eax, [esp+0x6c]` copy call setup, dropping the
// 245 lead to 191 (`1787/1787 B, +0x4e, al=129, mk=24`, 203 consecutive instructions byte-exact), and with axes
// `vector3f_scale` (or a file-local right-hand-scale helper) to 158 (`1787/1787 B, +0x21`, all 9 peers MATCH). Body
// unchanged at 363.
// F620: collision_reference_get_data for the first instance, world hits, both primary paths,
// neighbours or all four paths 441/404/428/415/423. Extra calls, both callers lost except on 415.
// Native 0x5c results with s_location for the first hit, probes or both 363 each. Byte parameter 383,
// bool with native results 385, initial copy_vector 369, initial point_offset_along_vector 363.
// On the scoped bool form with indices before/after seeding, copy_vector 291/318 (both callers lost),
// native results 350/245. Early defaults still take EBP on 350, late stores still differ at +0x4e on 245.
// NOT kept: order and repeated source test, held as patches. Original frame 0x1178 against 0x1170.
// AC762: Typed section table and signed index held separately to both mesh calls 409 (frame 0x117c).
// Point output with the full selection dword 363, plus bool mode 385, plus section and bound matrix
// instead 400, all three 402. One maximum radius in the search arm with separate seed restore 397
// (0x116c), at the original guard 391 (extra float spill), named diameter 363. Const axes, aggregate
// ray or all three point aggregates 363 each. In-place scale_particle_vector_2b 363, both rays via
// vector3f_assign with vector3d_from_points3d 398. Both center copies via memcpy 363, continue on
// missed or wrong probe hits 363, first miss to shared seed cleanup 373 (EBP holds -1).
// Typed output, bool and section with scoped collision 403 (section saved at +0x38), with direct
// miss to cleanup 387 (1787 B, +0x11). The latter gets frame 0x1170 and hits at +0x6c/0xc8/0x124
// without retesting the source, but EBP holds -1, EBX the vector and CL the mode. Restored.
// M3 lane GC r96 (15 untried compiled fast trials across 2 batches with all 9 matched peers 0x17e490, 0x17d9a0,
// 0x17d900, 0x17ed70, 0x17fd20, 0x17ee20, 0x22bbca, 0x17a8a0 and 0x23aad0 MATCH when both caller declarations
// follow, 0 caveats on 0x17e670; body unchanged): on HEAD (9), vector3f_add_scaled + vector3f_scale + dword axes
// counter with scale_particle_vector_2b or with world declared at top of the axes loop both 357 (1787 B, -6 under
// bar, NOT kept); world_hit/excluded/cluster initialized ahead of if (!g_46dd48) (early return or enclosing if)
// 362/362 (1787 B); world_hit above seed with axes vector3f_scale and dword counter 363; scoped collision block
// alone 397 (1776 B); reusing direction as the axes ray 401 (1776 B); bool parameter with 0xc8 mesh record, vector
// helpers, dword counter and top-of-loop world 402 (1773 B); bool parameter with pre-guard defaults 414 (1776 B).
// On the held 245 lead (6): pre-guard world_hit/excluded/cluster (early return, enclosing if, or with point3f *
// output parameter) 255 (1787 B, +0xa, keeping vector in EBP without -1 CSE, but emitting the three stores ahead
// of the enable branch); scale_particle_vector_2b, point_offset_along_vector with length*i and right-hand j/k, and
// adjacent declared before the neighbour loop (with or without point3f * output) all tie 245 (1787 B, +0x21);
// reusing direction as the axes ray 296 (1767 B). Body unchanged at 363.
// F637. Separate seed restore and search arms 428. Indexed section at the primary or both
// instance submissions 431/437, with a Boolean input at the primary 410 (0x1170, mode in CL).
// Copy on source identity 369, select world probes by the excluded index 390, effect source
// position and cluster 363. Updating the source on a trace 364, retaining admission for the
// copy 395, copying an instance on admission 394. Both callers lost at 369 and 395.
// On the scoped Boolean form with early indices, updating the source 361 gets the entry
// registers and immediate pushes but omits the second source test. Recheck at success 385,
// with admission tested first 350, inside trace success 350, on the selected placement 355.
// NOT kept: type, order and repeated tests, held as patches. Both 350s put -1 in EBP,
// the vector in EBX and the mode in CL. The original frame is still 0x1178 against 0x1170.
// F646. Use the writable hit after copying 415, separate neighbour direction 373,
// normalize only for a trace 407, TAG_GET 363, assign cluster only on a hit 408.
// In-place inset 410, three scaled offsets 394, also scale both rays 392, consume
// bounds in order by count 397, aggregate input components 377. Frame still 0x1178.
// On the scoped Boolean form with early indices, aggregate input 316 gets both ECX
// stores but loses both callers. In-place inset 440, writable hit after copying 413.
// With late indices, writable hit 416, three scaled offsets 256 at +0x4e.
// The latter gets the entry registers but the two default stores still follow the seed.
// NOT kept: repeated source test, order and type. Held as patches.
// M3 lane 1 r254 (fast screen with this file's functions, 0x22bbca, 0x17a8a0 and 0x23aad0, the matched ones MATCH each
// run; control 363 at 1787 B): the keyword `inline` on one callee's definition at a time (it stays out of line, so this
// function loses that callee's register summary): on 0x142700 403; on 0x1427f0 363; on 0x1428b0 403; on 0x1429d0 363;
// on 0x17e490 363; on decal_placement_copy 363; on 0x17ee20 363. Body unchanged.
// M3 lane 16 r282 (fast screens with this file's functions, 0x22bbca, 0x17a8a0 and 0x23aad0, the matched ones MATCH
// each run; control 363). On the held lead rebuilt from its recipe above (245 at +0x4e): the copy helper's parameters
// as (out, in) returning `out` (retail's call sets ECX = source before EAX = destination) 189, 0x17ed70 still MATCH;
// with that, the axes ray through vector3f_scale 160 at +0x21. Left there: the two -1 entry stores, the neighbour
// loop's XMM registers and products, and the axes ray products. Axes on the 189 form: length computed in the loop
// 190, that with vector3f_scale 161; the probe record declared at the loop's top 191, with length in the loop 192;
// the ray rows ahead of the origin rows 191; a named axis pointer 190 (retail's +0x74 base, the i and j products
// length-first), that with length in the loop 191. Neighbour on the 160 form: the existing scale_particle_vector_2b
// with a named length or the product inline 160/160 (same code); the origin rows y, z, x 166 (the loads take
// retail's xmm3/xmm1/xmm2, the products stay length-first); the ray rows j, k, i 159; both 161; the ray rows k, j,
// i 166; the products with `search_radius * 2.0f` written in each row 215 (1802 B), with rows y, z, x 218; the
// neighbour direction a loop-local vector (the first one scoped to the head) 160 (same code), with length declared
// beside it 160 (all three products in place), with length where it is 189, declared ahead of the neighbour record
// 189. Reading: the compiler orders a product's operands by a rank, higher first; the direction's fields rank below
// length, so each product copies length and multiplies, where retail's j and k products are in place (their fields
// rank above length) and its i product is not. Head on the 160 form: world_hit, excluded and cluster above the seed
// test (retail's store position) in two orders and as one declaration 403/403/403, with the indices typed dword 403
// (1791 B: the -1, shared with the collision query's -1 arguments, takes EBP from the vector). On main's body: the
// copy helper (out, in) returning `out` with the axes ray through vector3f_scale 357 (under 8), that with the bool
// parameter and the mesh record pointer 404 (1772 B). Body unchanged.
// M3 lane GB r175 (13 untried compiled fast trials across 2 batches with all 9 matched peers 0x17e490, 0x17d9a0,
// 0x17d900, 0x17ed70, 0x17fd20, 0x17ee20, 0x22bbca, 0x17a8a0 and 0x23aad0 MATCH every run, 0 caveats on 0x17e670;
// control 363 at 1787/1787 B, +0x1, fr=0x1178; body unchanged): on HEAD (9): nested radius-first tail guard 355
// (1787 B, al=310, mk=83; NOT kept: same tail-guard test order as lane 1 r185's held 355); named axis pointer with
// dword counter 357 (1787 B, -6 under bar); union cluster/leaf location in s_decal_placement and const pointers on
// placement/bound both tie 363 (1787 B); random local pointer + high-word-first seed + point_offset_along_vector +
// vector3f_scale + dword counter 367 (1776 B); random local pointer alone 368 (1787 B); typed 0xc8 mesh entry struct
// 384 (1769 B, fr=0x1174); neighbour length before origin 393 (1792 B); if (!deterministic) ... else restore_seed
// 400 (1776 B, fr=0x116c). On r156's held 245 lead (4, fr=0x1170): neighbour point_offset_along_vector + inline
// vector3f_scale 245 (1787 B, +0x4e); both point_offset_along_vector + axes vector3f_scale 247 (1787 B, +0x21);
// random local pointer or file-local inline tag/seed getters with pre-seed defaults both 353 (1787 B, +0x11: -1
// still takes EBP). Body unchanged at 363.
// M3 lane 16 r285 (fast screens with the file's matched functions, 0x22bbca, 0x120790, 0x14a300, 0x11cf50, 0x11e5e0,
// 0x23a6f0, 0x17a8a0 and 0x23aad0, all MATCH each run; control 363). On main's body, each on top of the copy
// helper as (out, in) returning `out` with the axes ray through vector3f_scale (357 again, -6): the axes loop bounded
// by `sizeof(axes) / sizeof(axes[0])` 357; the neighbour direction through vector3d_from_points3d 357; both mesh
// pointers as the 0xc8-byte record with + 0x70 at the two 0x17ee20 calls (no bool parameter) 384 (1769 B); the
// sixth parameter as `bool deterministic` (both callers' declarations too, callers MATCH) 388 (1771 B). Body
// unchanged.
// Lane AO r21 (fast with the file's matched functions, 0x22bbca, 0x17a8a0 and 0x23aad0, all MATCH; control 363). Kept,
// same code (363): the bound's mesh index and the BSP's mesh table as named fields of their records in place of the
// raw 0x34 and 0x13c reads, the start point and the neighbour origin through the existing point_offset_along_vector,
// and the neighbour ray scaled in place through vector3f_scale. Tried: the seed's words xored in retail's load order,
// the world-hit global copied from the centre 363 each (same code); the axes ray through vector3f_scale 357 (under 8),
// with the axes origin through point_offset_along_vector too 357, that origin alone 388 (1791 B); the neighbour
// difference through vector3d_from_points3d 401 (1771 B); the axes as a function-local static table 583 (1597 B).
// M3 lane 1 r265 (fast screens with 0x17a8a0, 0x23aad0, 0x17ed70, 0x17ee20, 0x17e490 and 0x22bbca, the matched ones
// MATCH each run; control 363; the screen of this function alone reads 396 for the first form, so list the peers).
// Retail stores the two -1s and the hit flag ahead of the parameter test from one `or ecx, -1`; the chained `excluded =
// cluster = -1;` with world_hit, all declared above the seed block, gives that (the -1 is no longer shared with the
// collision query's -1 arguments) but the tag index then takes EDI: 361 (a declaration move under 4); that with the
// sixth parameter as `bool` (callers' declarations too, callers MATCH) 417 (1771 B); with the copy helper as (out, in)
// returning `out` and the axes ray through vector3f_scale 395 (1773 B; those two alone 357 again); with the tail guard
// testing the radius product first 353; with world_hit left below the seed block 361. Body unchanged.
// M3 lane GB r179 (12 untried compiled fast trials across 2 batches with all 9 matched peers 0x17e490, 0x17d9a0,
// 0x17d900, 0x17ed70, 0x17fd20, 0x17ee20, 0x22bbca, 0x17a8a0 and 0x23aad0 MATCH every run, 0 caveats on 0x17e670;
// control 363 at 1787/1787 B, +0x1; body unchanged): on HEAD (5): explicit subtracted start point, post-seed chained
// `excluded = cluster = -1`, and post-seed `cluster = excluded` all tie 363 (`1787 B`, identical code); `0xc8` mesh
// record base with `+ 0x70` at both 0x17ee20 calls plus axes `point_offset_along_vector`, `vector3f_scale`, `dword`
// counter and top-of-loop `world` 385 (`1769 B`, frame `0x1174`); enclosing `if (g_46dd48)` with pre-seed chained `-1`
// and axes helpers 394 (`1774 B`). On r156's held 245 lead with pre-seed `world_hit`/`excluded`/`cluster` (7, frame
// `0x1170` unless noted): pre-seed `cluster = excluded`, pre-seed chained `excluded = cluster = -1`, and passing
// `excluded` for both `-1` query arguments all score 385 (`1787 B, +0x11`: `-1` still beats `bool deterministic` for
// EBP across the five uses including `unknown24`, shifting `vector` to EBX); nested `if (radius * 2 > 0.2f) { if
// (!deterministic && ...) }` 350 (`1787 B, +0x11`); split `if (deterministic)` restore arms inside and after the
// radius guard (with `short` or `word` `unknown24`) 440/440 (`1765 B`, frame `0x1108`); enclosing `if (g_46dd48)` with
// nested restore 442 (`1749 B`). Body unchanged at 363.
// M3 lane GA r181 (13 untried compiled fast trials with all 9 matched peers 0x17e490, 0x17d9a0, 0x17d900, 0x17ed70,
// 0x17fd20, 0x17ee20, 0x22bbca, 0x17a8a0 and 0x23aad0 MATCH every run, 0 caveats on 0x17e670; control 363 at 1787/1787
// B, +0x1; body unchanged): on HEAD (7 trials), existing `c_type_47f957` + explicit subtracted start + axes
// `point_offset_along_vector` + `vector3f_scale` + `dword` counter scores 357 (`1787 B`, -6 under bar); inline
// `search_radius * 2.0f` in axes `vector3f_scale` + `point_offset_along_vector` + `dword` counter scores 357 (`1787 B`,
// -6 under bar); `bool deterministic` parameter (updating both callers' declarations) + `c_type_47f957` + axes helpers
// + `dword` counter scores 386 (`1772 B`, frame `0x1174`); chaining `function_1427f0` directly into `function_17ee20`
// scores 388 (`1787 B`, frame `0x1184`); axes `point_offset_along_vector` + manual right-hand `axes[j] * length` +
// `dword` counter scores 388 (`1791 B`); plain struct assignment `collision = *placement` scores 401 (`1788 B`, inline
// block copy instead of calling `0x17ed70`); shared search-block `origin` + reusing `direction` in axes via
// `vector3f_scale` scores 417 (`1760 B`, frame `0x1160`). On r156's held 245 lead (6 trials, frame `0x1170` unless
// noted): splitting neighbour `length = search_radius * 2.0f` between `origin.x` and `origin.y` ties 245 (`1787 B,
// +0x4e`, same three length-first multiplies); axes `point_offset_along_vector` + manual right-hand `axes[j] * length`
// scores 247 (`1787 B, +0x21`, anchors pointer at `axes[0].i` instead of `axes[0].k`); chaining `function_1427f0` with
// a shared search-block `origin` scores 249 (`1772 B, +0x21`); reusing `direction` in axes via `vector3f_scale` scores
// 249 (`1771 B`, frame `0x1164`); pre-seed `world_hit`/`excluded`/`cluster` with either `c_type_47f957` + subtracted
// start or passing `(excluded, cluster)` to the first `function_1697c0` both score 344 (`1787 B, +0x11`, `-1` still
// promoted to EBP). Body unchanged at 363.
// M3 lane GB r187 (20 untried compiled fast trials across 2 batches with all 9 matched peers 0x17e490, 0x17d9a0,
// 0x17d900, 0x17ed70, 0x17fd20, 0x17ee20, 0x22bbca, 0x17a8a0 and 0x23aad0 MATCH unless noted, 0 caveats on 0x17e670;
// control 363 at 1787/1787 B, +0x1, fr=0x1178; body unchanged): on clean HEAD (8 trials): axes
// `point_offset_along_vector` + `vector3f_scale` + `dword j` + top-of-loop `world` + `bound ==` left scores `357`
// (`1787 B, al=166, mk=86`, -6 under keep bar, NOT kept); replacing `bool found` with a `goto` past the primary
// dispatch (`363`, `1787 B`) and `vector3f_add_scaled` start + mesh lookup after `decal_placement_copy` (`363`,
// `1787 B`) both tie HEAD; reusing `collision` for `adjacent` (`393`, `1791 B, fr=0x1164`) or for both `adjacent`
// and `world` (`387`, `1787 B, fr=0x1108`), memberwise `vector3f_assign` on `axes[0..5]` (`398`, `1773 B`), pre-seed
// `world_hit`/`excluded`/`cluster` + high-word-first seed XOR + `goto` (`403`, `1765 B`), and short-circuit `||`
// with repeated source test on HEAD (`414`, `1787 B`) all regress. Match-pursuit trials on the `decal_placement_copy(out,
// in)` returning `out` + `bool deterministic` + scoped collision + `0xc8` mesh + radius-first tail-guard base (12
// trials, NOT kept: edits `0x17ed70` and uses match-only forms): short-circuit `||` base scores `416` (`1796 B,
// +0x11, fr=0x1170, al=142, mk=66`; same `416` with pre-seed `memcpy` direction copy, mixed neighbour scaling, or
// axes `point_offset_along_vector` + `vector3f_assign`; `394` with pre-seed `vector3f_assign` or component direction
// copy, breaking `0x17a8a0` and `0x23aad0`); on the `if (found)` + repeated-test `160` base (`1787 B, +0x21,
// fr=0x1170, al=59, mk=39`, all 9 peers MATCH): pre-seed `excluded`/`cluster` with `memcpy` direction copy keeps
// `vector` in `ebp` and ties `160` (`al=59, mk=39`, still sinking `or eax, -1` below the seed block), mixed
// neighbour scaling ties `160`, `goto` replacing `bool found` scores `416` (`1796 B`), pre-seed `vector3f_assign`
// scores `395` (`1804 B`, breaking both callers), and top-of-loop `world` + axes `point_offset_along_vector` +
// `vector3f_assign(&ray, axes[j].* * length)` scores `191` (`1787/1787 B, +0x4e, fr=0x1170`, dropping aligned diffs
// to `al=44, mk=24`, leaving only the 3-instruction pre-seed `-1`, the neighbour XMM `xmm3/xmm1/xmm2` products, and
// the axes `esi` base offset). Body unchanged at 363.
// AC790. Discard a type-4 source before the query join 410, with a scoped primary hit 415.
// Select a read-only hit after admission 364, default to the query record 409, use record identity
// for query and copy 432. Read-only selection with a bool mode 408, typed section entries 385,
// both 408, plus scoped hit 411, or scoped ownership 407. The last two get the 0x1170 frame
// and hit slots at +0x6c, +0xc8 and +0x124 but EBP holds -1 through the query instead of the input vector.
// Dispatch on a resolved kind 399, with source recheck 414, kind from the trace 414, scoped kind
// with bool and sections 389. The original frame is 0x1178 and its last return is nine bytes early.
// M3 lane GB r190 (15 valid untried compiled fast trials across 2 batches with all 9 matched peers 0x17e490,
// 0x17d9a0, 0x17d900, 0x17ed70, 0x17fd20, 0x17ee20, 0x22bbca, 0x17a8a0 and 0x23aad0 MATCH every run, 0 caveats on
// 0x17e670; control 363 at 1787/1787 B, +0x1, fr=0x1178; body unchanged): on clean HEAD (11 trials): caching
// `s_decal_bsp_17e490 *` in case 3, compound `*=` in neighbour ray scaling, reversed `0.2f <` radius guard,
// `c_type_47f957` on `s_decal_placement::unknown24` alone (keeping `0x17ed70` MATCH and dropping the three manual
// `-1` stores), and `s_effect_source const *` parameter (both callers updated) all tie `363` (`1787 B`); `short`
// seventh parameter alone (both callers updated) scores `365` (`1787 B`); axes `length` inside the loop with
// `point_offset_along_vector` + `vector3f_scale` + `dword j`, `c_type_47f957` + top-of-loop `world` + axes
// `point_offset_along_vector` + `vector3f_scale` + `dword j`, and a file-local right-hand vector-scale helper (in
// axes alone or at both loops) with top-of-loop `world` + `point_offset_along_vector` + `dword j` all score `357`
// (`1787 B`, -6 under keep bar, NOT kept); caching `s_decal_bsp_17e490 *` in both case 3 and the neighbour loop
// scores `417` (`1761 B`). On the diagnostic `160` base (4 trials, NOT kept: edits `0x17ed70` and uses match-only
// forms): a file-local right-hand vector-scale helper in the axes loop with top-of-loop `world` +
// `point_offset_along_vector` (paired with right-hand scaling or mixed-order scaling in the neighbour loop, with or
// without `c_type_47f957` + explicit subtracted start) scores `158` (`1787/1787 B, +0x21, fr=0x1170`), recovering
// retail's `lea esi, [esp+0x74]` axes base and `movss xmm1, [esi-8/-4]; mulss xmm1, xmm0` on `i`/`j` (leaving only
// `mulss xmm0, [esi]` on `k`, the pre-seed `-1` stores, and the neighbour XMM products); pre-seed chained `excluded =
// cluster = -1` with `c_type_47f957` still promotes `-1` to `ebp` at `412` (`1796 B, +0x11`). Body unchanged at 363.
// F660. Separate query and decal views for the primary hit, both probes or all three records
// 363 each. The native query record with a writable instance view 398. Default to the local
// hit and accept a supplied one with the success flag 409, query by address 411. Both test
// BL but still normalize the byte and use the 0x1178 frame.
// On the scoped Boolean form the three query views give 245 at 1787 bytes with late indices,
// still +0x4e, or 350 with both defaults before the seed. The latter shares -1 in EBP with
// both query arguments. After positive admission, recheck the supplied hit 355, prefer the
// local hit 416, choose by conditional expression 354. Accept a borrowed hit and success
// together 349 or query by address 417. NOT kept: parameter type, scope, order and repeated
// source test. At 349 the second test is missing. At 245 the copy still reuses ECX.
// On the original entry, positive admission and a conditional choice 426, one decision for
// the query and selection 364, also for the copy 395 (0x17a8a0 and 0x23aad0 lose at 6/32).
// M3 lane 16 r295 (fast screens, every matched peer MATCH each run; control 363 at 1787 B, +0x1): one named diameter
// shared by the neighbour ray and the six probe rays 407 (1765 B); the neighbour's mesh looked up at its projection
// call 419 (1761 B); the neighbour's bound compared by its index in the bounds instead of by address 418 (1808 B); the
// deterministic flag read before the seed is saved 413 (1760 B); the probe loop ended by a placed flag in its
// condition 390 (1787 B); the neighbour's direction transformed into its own local, as the primary hit's is, 392 (1792
// B). Repeats: the excluded index set first and used to index the bounds 409, the published point and the center
// assigned in one chain 363. Body unchanged.
// M3 lane 5 r355 (fast screens; control 363 at 1787 B, +0x1). A BYTE MATCH exists and is NOT kept: it needs 0x17ed70,
// another contributor's finished function, to take the destination first and return it. Confirmed by a full check with 0
// lost; 0x17ed70 and every caller still MATCH. It starts from a 14 form by andrewnakas: that copy, a bool sixth
// parameter (both callers' declarations follow), typed 0xc8-byte mesh records, the first query's record in its own
// scope with the source tested again after the query, the radius tested first, a direction of its own in the
// neighbour loop, `sizeof` as the axes bound. What kept its two -1 stores late:
// - `world_hit`, `excluded` and `cluster` belong ahead of the deterministic test. With them there the 14 form reads 411
//   (1796 B, +0x11): the center's three components stay live across the mesh arm's transforms, rank 56 each and take
//   EBP from the vector (53).
// - Retail reads the center back from memory after those transforms. The compiler does that only when a callee stores
//   through a pointer that cannot be traced to one of its parameters.
// - That callee is 0x1428b0, whose only caller is this function: its normal stored through a stepped pointer (`real
//   *component = &out->n.i; *component++ = ...`) keeps 0x1428b0 MATCH and gives the match here. Its distance
//   cleared through one matches too. 0x142700's zero arm stepped or looped also gives the match here, but looped it
//   loses 0x10b850 (2) and 0x14a8e0 (17) in a full check; 0x1427f0 with a stepped store loses 0x129aa0.
// Other forms of the callees, on the 411 form: 0x1428b0 with the normal stored in a loop over the axes (four spellings)
// matches here but reads 3 itself; its normal through an inline vector transform 411, the same returning the result 411,
// through a named normal 411, as a whole vector 413 (0x1428b0 itself 105), `inline` 413, a distance setter 411; 0x142700
// clearing by constant index 413; `inline` on 0x1427f0 411 (loses 0x210770).
// With 0x17ed70 as it is (the rest of the matching form, NOT kept: match-only forms): 230 (1787 B, +0x11e), where only
// the copy's two argument moves differ. Retail sets the source first and the destination second, which this parameter
// order does not give. The compare written the other way 231, a named source record 230, no scope of its own 259, the
// record chosen in the query's branch 364. An inline assignment operator around the copy 2 with the address compare
// outside it, 231 with the compare inside: NOT kept, it would only reorder argument setup.
// Dropping one part of the matching form (these with 0x142700's store): 0x17ed70 returning nothing 305 (0x17ed70 itself
// 42), no scope 71, the record chosen in the query's branch 364, byte-offset meshes 375, the deterministic flag tested
// first 424, the neighbour's bound on the right of its compare 1, a signed axes counter 1. The start through
// point_offset_along_vector still matches.
// On the 411 form, all NOT kept: chained -1 stores 409, an enclosing enable test 411, the first query taking `excluded`
// and `cluster` 411, short-circuit in place of `found` 409, the record by conditional expression 409, a switch on the
// kind 411 (1787 B), the published point set by components 247 (+0x11e), by memcpy 411, by a vector copy 409; the center
// through a pointer 411, through a copy helper 381 (1776 B), by components 285 (+0x21), from the copied record 367; the
// center declared later 411, with its reals overlapping it 411, as an array 411, as reals 411, in one record with the
// cluster 409; the start scoped with the record 411; the working pointer moved to the copied record 407 and, for the
// transforms only, 407 (1792 B), without the repeated test 369, with the late -1 stores 90. One helper for the two record
// transforms in both arms 364 (1749 B), in the mesh arm only 316 (1772 B), for all three transforms 434, with late stores
// 438. A forced-ranking search found no useful single decision (best 410). Body unchanged.
// M3 lane 16 r300 (body written again from the listing, block by block; fast screens, all nine matched peers MATCH each
// run; control 363 at 1787 B, first differing row +0x1, 194 rows differ once aligned, 126 with the stack offsets masked,
// 64 with the registers masked too). Best 16 (1787 B, +0x4e, 5 rows aligned), NOT kept: it needs 0x17ed70 to return its
// output pointer, with the output as its second parameter, and that function is matched as it is. Its parts: a bool sixth
// parameter for the deterministic flag; the supplied hit's default above the seed block and the seed in its own block;
// the missing-or-type-4 test repeated once a hit is found; the mesh as a byte pointer with 0x70 added at both calls; the
// last guard in the order radius, deterministic, hit; the bound on the left of the neighbour's address test; both axes
// loops through one helper with the world vector first; and the neighbour's offset as its own vector, made by
// vector3d_from_points3d and turned by the existing helpers. Steps on the way: 158 (+0x21), 132 (1788 B), 191, 196, 199,
// 230. Without the change to 0x17ed70 the same parts give 243 (1787 B, +0x4e, 8 rows aligned); of those the bool
// parameter, the guard order and the repeated test are kept only with a match, and without them: no repeated test 378,
// main's long parameter copied to a local 349 (1773 B), main's guard order and address test 425 (1772 B), that without
// the inner scope 410, that with the long parameter 422. With the -1 values ahead of the test, 0x17ed70 changed too:
// 406, from each other 412, with both ahead of the hit or in one chain 411, 409, 411, with one joined condition 409, a
// short cluster 407, the vector copied with memcpy 411, the hit chosen by a conditional expression 407 or defaulted and
// then replaced 411, the hit published through one helper 411, the center copied with memcpy 411, the kind stored first
// 410.
// 0x1697c0 reading its point and vector directly, not through their own addresses (that read keeps a caller's locals live
// to its end; it was the whole frame difference of 0x1f6090), is not the cause here: main's body 415 (1770 B), the
// 243 form 331 (1774 B), the 411 form 417 (1793 B), the 16 form 331 (1774 B), and 0x1697c0 and 0x17ee20 lose their
// matches (155, 95).
// What is left at 16: retail stores -1 to the excluded index and the cluster from one register ahead of the
// deterministic test; the form at 16 stores them after the seed block, and moving them up gives that constant the
// register retail keeps for the vector. The first differing row of main's body (+0x1) is the frame, 0x1178 where retail
// has 0x1170: the long sixth parameter's local copy takes 4 of the 8 bytes (every form with a bool parameter has
// retail's frame, the forms that keep the long one have 0x1174). Body unchanged at 363.
// @retail 0x17e670
void function_17e670(point3f const *point, s_effect_source *source, long tag_index,
    vector3f const *vector, real radius, long unknown0, long unknown1, long unknown2)
{
    if (!g_46dd48)
        return;
    s_decal_definition_17ef10 const *definition =
        (s_decal_definition_17ef10 const *)g_4e3b44[tag_index & 0xffff].bytes;
    dword saved_seed = g_4e7408->seed;
    bool deterministic = (byte)unknown0 != 0;
    if (deterministic)
    {
        dword const *bits = (dword const *)point;
        g_4e7408->seed = bits[0] ^ bits[1] ^ bits[2] ^ 0xdeadc0de;
    }
    long excluded = -1;
    long cluster = -1;
    bool world_hit = false;
    point3f center;
    vector3f direction = *vector;
    function_30bf0(&direction);
    point3f start;
    point_offset_along_vector(point, &direction, -0.01f, &start);
    s_decal_placement collision;
    collision.unknown24 = -1;
    s_decal_placement *placement = (s_decal_placement *)source;
    bool found = true;
    if (!placement || placement->unknown00 == 4)
    {
        found = function_1697c0(0x20800007, &start, vector, -1, -1,
            (s_collision_result_1697c0 *)&collision);
        placement = &collision;
    }
    if (found)
    {
        cluster = (short)placement->unknown20;
        if (placement->unknown00 == 1)
        {
            world_hit = true;
            center = placement->position;
            g_510c80 = placement->position;
            g_46dd4c = 0;
            function_17ee20((s_decal_mesh_view const *)g_4e0340, 0, tag_index,
                placement, vector, radius, deterministic, unknown1, unknown2);
        }
        else if (placement->unknown00 == 3)
        {
            s_decal_bound_17e490 *bound = &((s_decal_bsp_17e490 *)g_4e0348)->bounds[placement->unknown3c];
            s_decal_mesh_view const *mesh = (s_decal_mesh_view const *)(((s_decal_bsp_17e490 *)g_4e0348)->meshes + bound->mesh_index * 0xc8 + 0x70);
            transform4x3f const *matrix = (transform4x3f const *)bound;
            if (placement != &collision)
                decal_placement_copy(placement, &collision);
            excluded = placement->unknown3c;
            center = placement->position;
            function_142700(matrix, &collision.position, &collision.position);
            function_1428b0(matrix, &collision.plane, &collision.plane);
            vector3f local_direction;
            function_1427f0(matrix, vector, &local_direction);
            g_510c80 = center;
            g_46dd4c = 1;
            if (function_17ee20(mesh, matrix, tag_index, &collision, &local_direction,
                radius, deterministic, unknown1, unknown2) && unknown2)
                function_1429d0(matrix, 4, (point3f const *)unknown2, (point3f *)unknown2);
        }
    }
    if (!deterministic && definition->maximum_radius * 2.0f > 0.2f && (world_hit || excluded != -1))
    {
        real search_radius = radius * definition->maximum_radius * 0.25f;
        s_decal_bound_17e490 *nearby[1024];
        long count = function_17e490(excluded, cluster, &center, search_radius, 1024, nearby);
        for (long i = 0; i < count; ++i)
        {
            s_decal_bound_17e490 *bound = nearby[i];
            s_decal_mesh_view const *mesh = (s_decal_mesh_view const *)(((s_decal_bsp_17e490 *)g_4e0348)->meshes + bound->mesh_index * 0xc8 + 0x70);
            s_decal_placement adjacent;
            adjacent.unknown24 = -1;
            direction.i = bound->center.x - center.x;
            direction.j = bound->center.y - center.y;
            direction.k = bound->center.z - center.z;
            if (function_30bf0(&direction) >= 0.0001f)
            {
                point3f origin;
                point_offset_along_vector(&center, &direction, 0.01f, &origin);
                vector3f_scale(&direction, search_radius * 2.0f, &direction);
                if (function_1697c0(0x800005, &origin, &direction, -1, -1,
                    (s_collision_result_1697c0 *)&adjacent) && adjacent.unknown00 == 3
                    && &((s_decal_bsp_17e490 *)g_4e0348)->bounds[adjacent.unknown3c] == bound)
                {
                    transform4x3f const *matrix = (transform4x3f const *)bound;
                    function_142700(matrix, &adjacent.position, &adjacent.position);
                    function_1428b0(matrix, &adjacent.plane, &adjacent.plane);
                    function_1427f0(matrix, &direction, &direction);
                    g_46dd4c = 2;
                    function_17ee20(mesh, matrix, tag_index, &adjacent, &direction,
                        radius, false, unknown1, 0);
                }
            }
        }
        if (!world_hit)
        {
            vector3f axes[6] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
            real length = search_radius * 2.0f;
            for (long j = 0; j < 6; ++j)
            {
                point3f origin;
                origin.x = axes[j].i * 0.01f + center.x;
                origin.y = axes[j].j * 0.01f + center.y;
                origin.z = axes[j].k * 0.01f + center.z;
                vector3f ray;
                ray.i = axes[j].i * length;
                ray.j = axes[j].j * length;
                ray.k = axes[j].k * length;
                s_decal_placement world;
                world.unknown24 = -1;
                if (function_1697c0(0x20800007, &origin, &ray, -1, -1,
                    (s_collision_result_1697c0 *)&world) && world.unknown00 == 1)
                {
                    g_46dd4c = 3;
                    if (function_17ee20((s_decal_mesh_view const *)g_4e0340, 0, tag_index,
                        &world, &ray, radius, false, unknown1, 0))
                        break;
                }
            }
        }
    }
    if (deterministic)
        g_4e7408->seed = saved_seed;
}
