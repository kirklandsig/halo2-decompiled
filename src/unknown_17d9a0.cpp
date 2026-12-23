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
s_decal_placement *decal_placement_copy(s_decal_placement *out, s_decal_placement const *in)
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
	return out;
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

/* one of the structure's meshes (0xc8 bytes) */
struct s_decal_mesh_record
{
    byte unknown00[0x70];
    s_decal_mesh_view view;
    byte unknowna0[0xc8 - 0x70 - sizeof(s_decal_mesh_view)];
};

// Matched (machine 3 lane 5 r355) from a form by andrewnakas that read 14. Three things closed it. The collision record is
// copied by 0x17ed70 with the destination first and returned. The impact point is read back from memory after the calls,
// which the compiler does only when a callee stores through a pointer it can't trace to a parameter: 0x1428b0's stepped
// store. The three results (world_hit, excluded, cluster) are set ahead of the deterministic test.
// @retail 0x17e670
void function_17e670(point3f const *point, s_effect_source *source, long tag_index,
    vector3f const *vector, real radius, bool deterministic, long unknown1, long unknown2)
{
    if (!g_46dd48)
        return;
    s_decal_definition_17ef10 const *definition =
        (s_decal_definition_17ef10 const *)g_4e3b44[tag_index & 0xffff].bytes;
    dword saved_seed = g_4e7408->seed;
    bool world_hit = false;
    long excluded = -1;
    long cluster = -1;
    if (deterministic)
    {
        dword const *bits = (dword const *)point;
        g_4e7408->seed = bits[0] ^ bits[1] ^ bits[2] ^ 0xdeadc0de;
    }
    point3f center;
    vector3f direction = *vector;
    function_30bf0(&direction);
    point3f start;
    point_offset_along_vector(point, &direction, -0.01f, &start);
    {
        s_decal_placement collision;
        collision.unknown24 = -1;
        s_decal_placement *placement = (s_decal_placement *)source;
        bool found = true;
        if (!placement || placement->unknown00 == 4)
        {
            found = function_1697c0(0x20800007, &start, vector, -1, -1,
                (s_collision_result_1697c0 *)&collision);
        }
        if (found)
        {
            if (!placement || placement->unknown00 == 4)
                placement = &collision;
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
                s_decal_mesh_record const *mesh = &((s_decal_mesh_record const *)((s_decal_bsp_17e490 *)g_4e0348)->meshes)[bound->mesh_index];
                transform4x3f const *matrix = (transform4x3f const *)bound;
                if (placement != &collision)
                    decal_placement_copy(&collision, placement);
                excluded = placement->unknown3c;
                center = placement->position;
                function_142700(matrix, &collision.position, &collision.position);
                function_1428b0(matrix, &collision.plane, &collision.plane);
                vector3f local_direction;
                function_1427f0(matrix, vector, &local_direction);
                g_510c80 = center;
                g_46dd4c = 1;
                if (function_17ee20(&mesh->view, matrix, tag_index, &collision, &local_direction,
                    radius, deterministic, unknown1, unknown2) && unknown2)
                    function_1429d0(matrix, 4, (point3f const *)unknown2, (point3f *)unknown2);
            }
        }
    }
    if (definition->maximum_radius * 2.0f > 0.2f && !deterministic && (world_hit || excluded != -1))
    {
        real search_radius = radius * definition->maximum_radius * 0.25f;
        s_decal_bound_17e490 *nearby[1024];
        long count = function_17e490(excluded, cluster, &center, search_radius, 1024, nearby);
        for (long i = 0; i < count; ++i)
        {
            s_decal_bound_17e490 *bound = nearby[i];
            s_decal_mesh_record const *mesh = &((s_decal_mesh_record const *)((s_decal_bsp_17e490 *)g_4e0348)->meshes)[bound->mesh_index];
            s_decal_placement adjacent;
            adjacent.unknown24 = -1;
            vector3f delta;
            vector3d_from_points3d(&center, &bound->center, &delta);
            if (function_30bf0(&delta) >= 0.0001f)
            {
                point3f origin;
                point_offset_along_vector(&center, &delta, 0.01f, &origin);
                vector3f_scale(&delta, search_radius * 2.0f, &delta);
                if (function_1697c0(0x800005, &origin, &delta, -1, -1,
                    (s_collision_result_1697c0 *)&adjacent) && adjacent.unknown00 == 3
                    && bound == &((s_decal_bsp_17e490 *)g_4e0348)->bounds[adjacent.unknown3c])
                {
                    transform4x3f const *matrix = (transform4x3f const *)bound;
                    function_142700(matrix, &adjacent.position, &adjacent.position);
                    function_1428b0(matrix, &adjacent.plane, &adjacent.plane);
                    function_1427f0(matrix, &delta, &delta);
                    g_46dd4c = 2;
                    function_17ee20(&mesh->view, matrix, tag_index, &adjacent, &delta,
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
                world.unknown24 = -1;
                point3f origin;
                point_offset_along_vector(&center, &axes[j], 0.01f, &origin);
                vector3f ray;
                vector3f_scale(&axes[j], search_radius * 2.0f, &ray);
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
