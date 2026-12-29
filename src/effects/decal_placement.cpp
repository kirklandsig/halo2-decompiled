// @flags /O2 /arch:SSE /Gr
/* Places decals on level surfaces. These are pictures such as marks left by hits. An effect or the level
   itself supplies the placement. The decal settings (tag) decide whether a decal folds over edges
   and whether another decal is chained to it. A hit can also leave marks on nearby instances,
   placed copies of a shared mesh. Start at decal_place_at_point, at the end.
   decal_prepare_projection checks the limit on nearby marks and chooses the picture and its size.
   decal_project_onto_mesh clips the picture to the faces it covers. */

#include "collision_flags.h"
#include "layout_checks.h"
#include "bit_vector.h"
#include "tag_links.h"
#include "base_definitions.h"
#include "vector_products.h"
#include "vector2f_products.h"
#include "segment_sphere.h"
#include "real_math_types.h"
#include "normalize3d.h"
#include <float.h>
#include "globals.h"
#include "bitmap_texture_fetch.h"
#include "bitmap_sequences.h"
#include "matrix_products.h"
#include <string.h>
#include <math.h>

#include "cluster_marks_storage.h"

#include "decal_placement.h"
#include "structure_cluster_portals.h"
#include "vector_dominant_axis.h"
#include "new_hud_player_icon.h"
#include "vector_angle_and_perpendicular.h"
#include "polygon_clip_and_projection.h"
#include "polygon2d_geometry.h"
#include "clamped_arccosine.h"
#include "decal_quad_creation.h"
#include "decal_records.h"
#include "angles.h"
#include "collision_result.h"
#include "collision_bsp_queries.h"
#include "collision_shape_tests.h"
#include "structure_geometry.h"
#include "shader_pass_parameters.h"
#include "decal_frame_geometry.h"
#include "matrix4x3.h"
#include "breakable_surface_groups.h"
#include "vector_magnitudes.h"
#include "collision_queries.h"

// Lists placements of shared meshes whose bounding spheres touch the search sphere and returns the count written.
// Skips excluded unless it is NONE and writes at most maximum_count instances.
// The search follows portals between level regions (clusters) from cluster_index. NONE gives no results.
// The portal test allows a margin along each edge, so a sphere can just miss a corner and still pass.
// @retail 0x17e490
long decal_find_nearby_instances(long excluded, short cluster_index, point3f const *point, real radius, long maximum_count, s_structure_geometry_instance **output)
{
	short clusters[k_decal_cluster_limit];
	short count = 0;
	// A zero radius keeps the search in the starting cluster.
	if (cluster_index != NONE)
	{
		if (radius > 0.0f)
		{
			g_cluster_marks_storage.current_cluster_stamp++;
			g_cluster_marks_storage.is_cluster_walk_active = true;
			count = structure_flood_from_sphere(cluster_index, point, radius, k_decal_cluster_limit, clusters);
			g_cluster_marks_storage.is_cluster_walk_active = false;
		}
		else
		{
			count = 1;
			clusters[0] = cluster_index;
		}
	}
	if (count > k_decal_cluster_limit)
		count = k_decal_cluster_limit;
	long cluster_count = count;
	long result = 0;

	// An instance spanning several clusters counts only once.
	dword visited[k_structure_instance_limit / k_bit_vector_dword_bits];
	memset(visited, 0, sizeof(visited));
	if (excluded != NONE)
		visited[excluded >> k_bit_vector_dword_shift] |= 1 << (excluded & k_bit_vector_dword_mask);
	for (long i = 0; i < cluster_count; ++i)
	{
		s_level_cluster *cluster = &g_loaded_level_section->clusters[clusters[i]];
		for (long j = 0; j < cluster->instance_count; ++j)
		{
			// The collision search reads these unsigned slots as signed shorts.
			long index = ((short const *)cluster->instance_indices)[j];
			dword bit = 1 << (index & k_bit_vector_dword_mask);
			if (!(visited[index >> k_bit_vector_dword_shift] & bit) && result < maximum_count)
			{
				s_structure_geometry_instance *instance = &g_loaded_level_section->instances[index];
				real total_radius = instance->radius + radius;
				real x = point->x - instance->center.x;
				real y = point->y - instance->center.y;
				real z = point->z - instance->center.z;
				real distance_squared = x * x;
				distance_squared += z * z;
				distance_squared += y * y;
				if (distance_squared <= total_radius * total_radius)
				{
					output[result++] = instance;
					visited[index >> k_bit_vector_dword_shift] |= bit;
				}
			}
		}
	}
	return result;
}

// A face of the collision mesh that decals are clipped to. first_edge_index starts the ring of edges around it.
// plane_index can carry k_bsp3d_plane_is_reversed_flag. The flags are the surface flags in collision_flags.h.
// Decals read first_edge_index as unsigned where s_collision_bsp_surface_view uses a short.
struct s_decal_mesh_face
{
	short plane_index;
	word first_edge_index;
	byte flags;
	byte breakable_index;
	short material_index;
};
CHECK_SIZE(s_decal_mesh_face, 8);

/* Writes the corner at offsets bounds[x] along the forward axis and bounds[y] along the left axis. Returns point.
   The bounds are numbers read by index (x0, x1, y0, y1) to match the original's code. */
PRIVATE inline real *decal_quad_get_corner(transform4x3f const *matrix, real const *bounds, long x, long y, real *point)
{
	point[0] = matrix->forward.i * bounds[x] + matrix->left.i * bounds[y] + matrix->position.x;
	point[1] = matrix->left.j * bounds[y] + matrix->forward.j * bounds[x] + matrix->position.y;
	point[2] = matrix->forward.k * bounds[x] + matrix->left.k * bounds[y] + matrix->position.z;
	return point;
}

/* Projects a point onto two axes by dropping the axis with the largest absolute normal component.
   The side of the plane determines their order in g_projection_axis_order_table. */
inline void decal_flatten_point(real const *point, short axis, bool side, point2f *out)
{
	point2f_set(out, point[g_projection_axis_order_table[axis * (int)k_prism_projection_side_count + side][0]],
		point[g_projection_axis_order_table[axis * (int)k_prism_projection_side_count + side][1]]);
}

#define k_decal_minimum_edge_squared 0.0001f

// Builds the decal rectangle from bounds (x0, x1, y0, y1). The inverse determinant converts flattened
// points to texture coordinates. It is zero if either flattened edge has squared length at most 0.0001.
// @retail 0x17d9a0
void decal_quad_build(transform4x3f const *matrix, box2f const *bounds, s_decal_projection_quad *quad)
{
	real point[k_real_axis_count];
	quad->matrix = *matrix;
	quad->bounds = *bounds;
	plane3f_from_normal_and_point(&quad->plane, &matrix->up, &matrix->position);
	quad->axis = vector3f_get_dominant_axis(&quad->plane.n);
	quad->positive = quad->plane.n.n[quad->axis] > 0.0f;
	decal_flatten_point(decal_quad_get_corner(matrix, (real const *)bounds, 0, 2, point),
		quad->axis, quad->positive, &quad->corners[0]);
	decal_flatten_point(decal_quad_get_corner(matrix, (real const *)bounds, 1, 2, point),
		quad->axis, quad->positive, &quad->corners[1]);
	decal_flatten_point(decal_quad_get_corner(matrix, (real const *)bounds, 1, 3, point),
		quad->axis, quad->positive, &quad->corners[2]);
	decal_flatten_point(decal_quad_get_corner(matrix, (real const *)bounds, 0, 3, point),
		quad->axis, quad->positive, &quad->corners[3]);
	vector2d_from_points2d(&quad->corners[0], &quad->corners[1], &quad->edges[0].xy);
	vector2d_from_points2d(&quad->corners[0], &quad->corners[3], &quad->edges[1].xy);
	if (quad->edges[0].i * quad->edges[0].i + quad->edges[0].j * quad->edges[0].j > k_decal_minimum_edge_squared &&
		quad->edges[1].i * quad->edges[1].i + quad->edges[1].j * quad->edges[1].j > k_decal_minimum_edge_squared)
		quad->inverse_determinant = 1.0f / cross_product2d(&quad->edges[0], &quad->edges[1]);
	else
		quad->inverse_determinant = 0.0f;
}

/* An edge between two faces of the mesh. For faces[0] it runs from vertices[0] to vertices[1].
   For faces[1] it runs the other way, which the code calls reverse. Each face follows
   next_edge_indices on its side of the edge. NONE marks a missing face. */
struct s_decal_mesh_edge
{
	word vertices[2];
	word next_edge_indices[2];
	short faces[2];
};

// The level and each instance definition have a collision tree (BSP). Clipping uses s_bsp3d to look up planes.
// The decal view of s_collision_bsp_geometry indexes the endpoints, next edges and faces by side.
struct s_decal_mesh_view
{
	byte node_data[8];
	long plane_count;
	plane3f const *planes;
	byte leaves_references_and_bsp2d[0x18];
	long surface_count;
	s_decal_mesh_face const *surfaces;
	long edge_count;
	s_decal_mesh_edge const *edges;
	long vertex_count;
	s_collision_bsp_vertex const *vertices;
};
CHECK_SIZE(s_decal_mesh_view, 0x40);

// Returns the smallest distance from the vertices of a mesh face to a plane.
// @retail 0x17d900
real mesh_face_distance_to_plane(s_decal_mesh_view const *mesh, long face_index, plane3f const *plane)
{
	s_decal_mesh_face const *face = &mesh->surfaces[face_index];
	real minimum = FLT_MAX;
	long edge_index = face->first_edge_index;
	// The loop test uses a second pointer to the same face to match the original's code.
	s_decal_mesh_face const *first_face = face;

	do
	{
		s_decal_mesh_edge const *edge = &mesh->edges[edge_index];
		bool reverse = edge->faces[1] == face_index;
		real distance = (real)fabs(plane_distance_to_point(plane, &mesh->vertices[edge->vertices[!reverse]].position));

		if (!(distance > minimum))
			minimum = distance;
		edge_index = edge->next_edge_indices[reverse];
	} while (edge_index != first_face->first_edge_index);
	return minimum;
}

/* The limits for spreading a decal to neighboring faces. The tag's wrap_mode picks a row of
   g_decal_wrap_settings_table. Wrap angles are in degrees between face and decal normals.
   maximum_angle also limits the angle between faces that fold as one group.
   Direct clipping requires an angle at most maximum_angle and a vertex near the decal plane.
   Rejected faces within adjacent_angle become candidates. Only modes with k_decal_wrap_folds_flag
   try to fold the rectangle onto them. The last mode collects candidates but skips that step.
   The edge search uses the decal's radius times radius_scale. */
struct s_decal_wrap_settings
{
	real maximum_angle;
	real adjacent_angle;
	real radius_scale;
	long flags;  /* k_decal_wrap_folds_flag or 0 */
};

enum { k_decal_wrap_folds_flag = 1 };

/* A face passes the distance test if at least one vertex lies closer to the plane
   than this fraction of the decal's radius. */
#define k_decal_plane_distance 0.05f

PRIVATE s_decal_wrap_settings const g_decal_wrap_settings_table[4] =
{
	// Direct angle, candidate angle, edge search radius multiplier, flags.
	{ 40.0f, 110.0f, 1.5f, k_decal_wrap_folds_flag },
	{ 40.0f, 110.0f, 1.5f, k_decal_wrap_folds_flag },
	{ 40.0f, 110.0f, 1.5f, k_decal_wrap_folds_flag },
	{ 10.0f, 10.0f, 1.5f, 0 }
};

/* Cuts start with the decal rectangle and alternate between two output buffers. */
enum { k_decal_clip_vertex_limit = 12 };
point2f g_decal_clip_polygons[2][k_decal_clip_vertex_limit];

struct s_bsp3d;

/* How many faces a decal can reach */
enum { k_decal_face_limit = 1024 };

// Queues the face across an edge once if the edge passes inside the search sphere.
// A full queue skips the test. A tangent, a touch at the far endpoint or a missing face adds nothing.
PRIVATE __forceinline void decal_queue_face_across_edge(s_decal_mesh_view const *mesh, s_decal_mesh_edge const *edge,
	bool reverse, point3f const *start, s_decal_projection_quad const *quad, real radius, short mode, long *adjacent, short *count)
{
	if (*count < k_decal_face_limit)
	{
		point3f const *end = &mesh->vertices[edge->vertices[reverse]].position;
		vector3f direction;
		vector3d_from_points3d(start, end, &direction);
		if (segment_intersects_sphere(start, &direction, &quad->matrix.position,
			g_decal_wrap_settings_table[mode].radius_scale * radius))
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

// Clips the decal to one face and appends the polygon if the surface accepts decals,
// at least three vertices survive and all fit in the output.
// With gather set, the clipper tests each crossed edge once for a neighbor while the queue has room.
// On an angle or distance rejection, gather tries every edge and saves the face for possible
// folding if it meets the adjacent angle limit and the list has room.
// @retail 0x17dd80
void __stdcall decal_clip_to_face(s_decal_mesh_view const *mesh, s_decal_projection_quad const *quad,
	s_decal_clipped_polygons *output, long face_index, bool gather, real radius, short mode,
	long *adjacent, short *adjacent_count, long *fold_candidates, short *fold_candidate_count_out)
{
	if (face_index == NONE)
		return;
	s_decal_mesh_face const *face = &mesh->surfaces[face_index];
	short queued_face_count, fold_candidate_count;
	if (gather)
	{
		queued_face_count = *adjacent_count;
		fold_candidate_count = *fold_candidate_count_out;
	}
	plane3f plane;
	bsp3d_get_plane((s_bsp3d const *)mesh, face->plane_index, &plane);
	real angle = unit_vector3f_angle_between(&plane.n, &quad->plane.n);
	if (g_decal_wrap_settings_table[mode].maximum_angle * k_radians_per_degree >= angle &&
		mesh_face_distance_to_plane(mesh, face_index, &quad->plane) < radius * k_decal_plane_distance)
	{
		// Cut the rectangle by the line of each edge
		long edge_index = face->first_edge_index;
		short iteration = 0;
		point2f const *points = quad->corners;
		short point_count = k_decal_quad_corner_count;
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
				decal_flatten_point(first_vertex->n, quad->axis, quad->positive, &previous);
			}
			point2f current;
			decal_flatten_point(vertex->n, quad->axis, quad->positive, &current);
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
				point_count = polygon2d_clip_with_vertex_mask(polygon_points, point_count, points, &clip,
					k_decal_clip_vertex_limit, &point_mask, &clipped, 0.0f);
				// A vertex on the line next to one on the discarded side also counts as an intersection.
				if (gather && clipped)
					decal_queue_face_across_edge(mesh, edge, reverse, vertex, quad, radius, mode, adjacent, &queued_face_count);
			}
			else
			{
				point_count = 0;
			}
			++iteration;
			edge_index = edge->next_edge_indices[reverse];
			previous = current;
			points = polygon_points;
		} while (edge_index != face->first_edge_index && point_count > 0);

		// Measure texture coordinates along the original rectangle's edges, then project onto the face.
		if (point_count >= 3 && point_count <= k_decal_vertex_limit - output->vertex_count &&
			!(face->flags & k_surface_without_decals_mask))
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
				// The projection helper takes four plane coefficients and two coordinates as arrays.
				// It sets the missing coordinate to zero if the normal component there is below 0.0001 in magnitude.
				plane_unproject_point((real const *)&plane, (real const *)&polygon_points[i], quad->axis, quad->positive,
					output->vertices[output->vertex_count].position.n);
				// Move a surviving corner of the decal off the surface along the face normal.
				// point_mask has one bit per vertex, clear for a corner and set for an intersection
				// made by a cut. Only the corner gets this offset.
				// At zero tolerance a corner and a coincident intersection stay separate.
				if (!(point_mask & (1 << i)))
				{
					point3f *position = &output->vertices[output->vertex_count].position;
					position->x += plane.n.i * k_decal_surface_offset;
					position->y += plane.n.j * k_decal_surface_offset;
					position->z += plane.n.k * k_decal_surface_offset;
				}
				++output->vertex_count;
			}
		}
	}
	else
	{
		if (!gather)
			return;
		// Even a rejected face can lead to others within reach.
		long edge_index = face->first_edge_index;
		do
		{
			s_decal_mesh_edge const *edge = &mesh->edges[edge_index];
			bool reverse = edge->faces[1] == face_index;
			decal_queue_face_across_edge(mesh, edge, reverse, &mesh->vertices[edge->vertices[!reverse]].position, quad, radius,
				mode, adjacent, &queued_face_count);
			edge_index = edge->next_edge_indices[reverse];
		} while (edge_index != face->first_edge_index);
		// Folding can reach steeper faces than direct projection.
		if (g_decal_wrap_settings_table[mode].adjacent_angle * k_radians_per_degree >= angle && fold_candidate_count < k_decal_face_limit)
			fold_candidates[fold_candidate_count++] = face_index;
	}
	if (gather)
	{
		*adjacent_count = queued_face_count;
		*fold_candidate_count_out = fold_candidate_count;
	}
}

/* The hit that a decal is placed on, with the layout of s_collision_test_result.
   The trace and quad builder use that type. This view names its surface index
   separately for clipping. decal_placement_copy reads the fraction as bits and copies each
   cluster and BSP pair as one long. The cluster occupies the low half. */
struct s_decal_placement
{
	long type;  /* e_collision_hit */
	long fraction_bits;
	point3f point;
	long start_leaf_index;
	long start_cluster_and_bsp_index;
	long end_leaf_index;
	long end_cluster_and_bsp_index;
	short material_type;
	byte skipped_after_material_type[2];
	plane3f plane;
	long fog_plane_index;
	long geometry_instance_index;
	long struck_object_index;
	short region_index;
	short node_index;
	long bsp_key;
	long leaf_index;
	long surface_index;
	long plane_index;
	byte surface_flags;
	byte breakable_index;
	short material_index;
};

CHECK_SIZE(s_decal_placement, sizeof(s_collision_test_result));
CHECK_OFFSET(s_decal_placement, plane, 0x28);
CHECK_OFFSET(s_decal_placement, leaf_index, 0x4c);

// Copies a placement field by field and returns the destination.
// The two bytes after material_type stay unchanged in the destination.
// @retail 0x17ed70
s_decal_placement *decal_placement_copy(s_decal_placement *out, s_decal_placement const *in)
{
	out->type = in->type;
	out->fraction_bits = in->fraction_bits;
	out->point = in->point;
	out->start_leaf_index = in->start_leaf_index;
	out->start_cluster_and_bsp_index = in->start_cluster_and_bsp_index;
	out->end_leaf_index = in->end_leaf_index;
	out->end_cluster_and_bsp_index = in->end_cluster_and_bsp_index;
	out->material_type = in->material_type;
	out->plane = in->plane;
	out->fog_plane_index = in->fog_plane_index;
	out->geometry_instance_index = in->geometry_instance_index;
	out->struck_object_index = in->struck_object_index;
	out->region_index = in->region_index;
	out->node_index = in->node_index;
	out->bsp_key = in->bsp_key;
	out->leaf_index = in->leaf_index;
	out->surface_index = in->surface_index;
	out->plane_index = in->plane_index;
	out->surface_flags = in->surface_flags;
	out->breakable_index = in->breakable_index;
	out->material_index = in->material_index;
	return out;
}

// Gets the plane of a face, turned round for a face that looks the other way.
PRIVATE __forceinline void decal_mesh_face_get_plane(s_decal_mesh_view const *mesh, long face_index, plane3f *plane)
{
	long index = mesh->surfaces[face_index].plane_index;
	plane3f const *source = &mesh->planes[index & k_bsp3d_plane_index_mask];
	if (index & k_bsp3d_plane_is_reversed_flag)
	{
		plane->n.i = 0.0f - source->n.i;
		plane->n.j = 0.0f - source->n.j;
		plane->n.k = 0.0f - source->n.k;
		plane->d = 0.0f - source->d;
	}
	else
		*plane = *source;
}

// Returns the angle in radians between two unit normals. Folding turns the rectangle about the
// selected edge by the angle between the decal and face normals. Bitwise identical normals give
// zero even if rounding would make their dot product less than one.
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

// Rotates a vector without translating it. To pivot about the edge, the caller rotates the offset
// from its first endpoint to the projection origin, then adds the endpoint back.
// The projection origin is the hit point. A sprite can have its pivot away from its center.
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

// Builds a rotation matrix from the normalized edge direction and the sine and cosine of the
// signed fold angle. Its three axes give the rotated directions.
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

// Builds the fold rotation with unit scale and no translation.
PRIVATE __forceinline void decal_transform_from_axis_rotation(transform4x3f *matrix, vector3f const *axis, real sine, real cosine)
{
	matrix->scale = 1.0f;
	decal_rotation_from_axis(&matrix->rotation, axis, sine, cosine);
	matrix->position.z = 0.0f;
	matrix->position.y = 0.0f;
	matrix->position.x = 0.0f;
}

// Spreads the decal from the hit face to nearby faces. Folding turns the rectangle about
// one edge per group of candidate faces and clips it again against each face in the group.
// An edge too short to normalize leaves the rectangle unturned.
// @retail 0x17fd20
void decal_project_onto_mesh(s_decal_mesh_view const *mesh, long tag_index,
	s_decal_clipped_polygons *output, s_decal_projection_frame *projection, s_decal_placement const *placement)
{
	long faces[k_decal_face_limit];
	long fold_candidates[k_decal_face_limit];
	// The tag table exposes decal settings as bytes. The low half of the index selects the tag.
	s_decal_tag_settings const *definition = (s_decal_tag_settings const *)g_tag_instances[tag_index & k_tag_index_mask].bytes;

	// The first pass grows the queue from the hit face. Only faces that fail the angle or distance test
	// but meet the adjacent angle limit can enter fold_candidates.
	output->polygon_count = 0;
	output->vertex_count = 0;
	faces[0] = placement->surface_index;
	short face_count = 1;
	short fold_candidate_count = 0;
	for (short i = 0; i < face_count;)
	{
		long face = faces[i++];
		decal_clip_to_face(mesh, &projection->quad, output, face, true, projection->radius,
			definition->wrap_mode, faces, &face_count, fold_candidates, &fold_candidate_count);
	}

	// Divide the candidates into groups and fold the rectangle onto each group. The first pass is done
	// with the array faces, so it now holds the current group. A face taken from fold_candidates
	// leaves NONE in its place.
	if ((byte)g_decal_wrap_settings_table[definition->wrap_mode].flags)
	{
		short remaining = fold_candidate_count;
		while (remaining > 0)
		{
			short group_count = 0;
			for (short i = 0; !group_count && i < fold_candidate_count; ++i)
			{
				long first_face = fold_candidates[i];
				if (first_face == NONE)
					continue;
				// Each face must be within maximum_angle of the first. One vertex of each
				// must lie near the other's plane. The rest can be much farther away.
				short j;
				long face;
				plane3f first_plane;
				decal_mesh_face_get_plane(mesh, first_face, &first_plane);
				faces[group_count++] = first_face;
				fold_candidates[i] = NONE;
				for (j = i + 1; j < fold_candidate_count; ++j)
				{
					face = fold_candidates[j];
					if (face != NONE)
					{
						plane3f plane;
						decal_mesh_face_get_plane(mesh, face, &plane);
						if (g_decal_wrap_settings_table[definition->wrap_mode].maximum_angle * k_radians_per_degree >=
								decal_angle_between_normals(&first_plane.n, &plane.n) &&
							projection->radius * k_decal_plane_distance > mesh_face_distance_to_plane(mesh, face, &first_plane) &&
							projection->radius * k_decal_plane_distance > mesh_face_distance_to_plane(mesh, first_face, &plane))
						{
							faces[group_count++] = face;
							fold_candidates[j] = NONE;
						}
					}
				}

				// Choose an edge of the group by both endpoints' distances to the decal's plane
				long selected_face = NONE;
				real selected_minimum, selected_maximum;
				point3f start, end;
				plane3f selected_plane;
				for (j = 0; j < group_count; ++j)
				{
					face = faces[j];
					long edge_index = mesh->surfaces[face].first_edge_index;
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
						edge_index = edge->next_edge_indices[reverse];
					} while (edge_index != first_edge);
				}

				// The direction from start to end is the rotation axis. Comparing it with the cross
				// product of the normals gives the sign of the turn toward the selected face.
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
					// Until start is added back, position holds a displacement from the edge.
					vector3d_from_points3d(&start, &projection->matrix.position, (vector3f *)&matrix.position);
					decal_vector_rotate(&rotation, (vector3f *)&matrix.position, (vector3f *)&matrix.position);
					decal_vector_rotate(&rotation, &projection->matrix.forward, &matrix.forward);
					decal_vector_rotate(&rotation, &projection->matrix.left, &matrix.left);
					decal_vector_rotate(&rotation, &projection->matrix.up, &matrix.up);
					matrix.position.x += start.x;
					matrix.position.y += start.y;
					matrix.position.z += start.z;
					matrix.scale = 1.0f;
					decal_quad_build(&matrix, &projection->bounds, &quad);
					// decal_create_from_polygons uses the range of normals to decide whether one offset suits all faces.
					for (long k = 0; k < k_decal_normal_component_count; ++k)
					{
						real value = matrix.up.n[k];
						projection->orientation_bounds[k].lo =
							value > projection->orientation_bounds[k].lo ? projection->orientation_bounds[k].lo : value;
						projection->orientation_bounds[k].hi =
							value > projection->orientation_bounds[k].hi ? value : projection->orientation_bounds[k].hi;
					}
				}
				else
					quad = projection->quad;

				// This pass tests the group's rectangle without gathering more neighbors.
				for (j = 0; j < group_count; ++j)
				{
					decal_clip_to_face(mesh, &quad, output, faces[j], false, projection->radius,
						definition->wrap_mode, 0, 0, 0, 0);
				}
				remaining -= group_count;
			}
		}
	}
}

bool decal_prepare_projection(transform4x3f const *transform, long tag_index,
	s_decal_placement const *placement, vector3f const *direction, real radius_scale,
	bool is_permanent, short sequence_index, long ignore_nearby_limit,
	s_decal_preparation *preparation, s_decal_chain_state *state);

// Projects a chain of decal tags on one hit and returns true if clipping yields any polygons.
// A missing hit cluster or a failure in preparation or creation ends the chain. Even a failed
// creation can leave a true result. Each tag can share its random choices with the next.
// sequence_index selects a sequence. NONE uses a random or shared choice.
// A nonzero ignore_nearby_limit skips the nearby limit for the whole chain.
// The caller supplies the mesh, hit point, plane and direction in the same coordinates.
// For an instance the transform takes the local hit point and clipped vertices to world space.
// Level geometry already uses world coordinates and takes a null transform.
// @retail 0x17ee20
bool decal_place_chain(s_decal_mesh_view const *mesh,
	transform4x3f const *transform, long tag_index,
	s_decal_placement const *placement, vector3f const *direction, real radius_scale,
	bool is_permanent, long sequence_index, long ignore_nearby_limit)
{
	bool result = false;
	s_decal_chain_state state;
	memset(&state, 0, sizeof(state));
	state.reuse = false;
	while (tag_index != NONE && (short)placement->end_cluster_and_bsp_index != NONE)
	{
		s_decal_preparation preparation;
		memset(&preparation, 0, sizeof(preparation));
		s_decal_clipped_polygons output;
		if (!decal_prepare_projection(transform, tag_index, placement, direction, radius_scale,
			is_permanent, sequence_index, ignore_nearby_limit, &preparation, &state))
			break;
		output.polygon_count = 0;
		decal_project_onto_mesh(mesh, tag_index, &output, &preparation.projection, placement);
		tag_index = decal_create_from_polygons(&preparation, transform, tag_index,
			(s_collision_test_result const *)placement, is_permanent, &output, &state);
		if (output.polygon_count > 0)
			result = true;
	}
	return result;
}

/* What decal_place_at_point places a decal on */
enum e_decal_placement_pass
{
	_decal_pass_level = 0,  /* the level that was hit */
	_decal_pass_instance = 1,  /* the instance that was hit */
	_decal_pass_nearby_instance = 2,
	_decal_pass_nearby_level = 3,  /* a surface of the level close by an instance */
};

long g_decal_placement_pass_kind = NONE;  /* e_decal_placement_pass */
// Where the decal first hit, in world space, for s_decal_recent_placement::original_hit_position. The passes over
// nearby surfaces keep it. Despite the name it is the point of the hit, not the point that the caller asked for.
point3f g_decal_requested_position;
/* the eight directions in a plane that a decal can be snapped to */
enum { k_decal_snap_positive_y = 4, k_decal_snap_direction_count = 8 };
short g_decal_snap_axis_x_table[k_decal_snap_direction_count] = {1, 1, -1, -1, 0, 1, 0, -1};
short g_decal_snap_axis_y_table[k_decal_snap_direction_count] = {1, -1, -1, 1, 1, 0, -1, 0};

// Returns elapsed game time in seconds, or zero outside an active game.
PRIVATE __forceinline real decal_get_game_seconds()
{
	return g_game_time_globals && g_game_time_globals->active
		? (real)g_game_time_globals->game_time * g_game_time_globals->seconds_per_tick : 0.0f;
}

/* Converts a point to world space for the nearby decal test. The next two helpers convert
   directions between the surface's own frame and the coordinates used for clipping.
   Clipping uses world coordinates for the level and local coordinates for an instance.
   These three are copies of transform4x3f_apply_point, matrix4x3_turn_and_scale_vector and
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

// Turns and scales a direction from the surface frame into the coordinates used for clipping.
PRIVATE __forceinline void decal_vector_from_surface_frame(transform4x3f const *matrix,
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

// Undoes the scale and rotation to express a direction in the surface frame.
PRIVATE __forceinline void decal_vector_to_surface_frame(transform4x3f const *matrix,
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

/* The list of recent attempts to place a decal, reached by its offset to match the original's code.
   A recorded attempt can count even if the texture check, clipping or creation fails later. */
#define DECAL_RECENT_PLACEMENTS \
	((s_decal_recent_placement *)((byte *)g_decal_globals + offsetof(s_decal_globals, recent_placements)))

/* Records an attempt with an expiration time lifetime_upper seconds ahead in game time.
   Zero means no expiration. A full list can replace the entry before it expires.
   The frame is the low half of the 64-bit g_render_frame_count. */
PRIVATE __forceinline void decal_remember_placement(s_decal_recent_placement *entry,
	s_decal_tag_settings const *definition, long tag_index,
	point3f const *position, real scale)
{
	entry->tag_index = tag_index;
	entry->position = *position;
	entry->radius = definition->maximum_radius * scale;
	entry->original_hit_position = g_decal_requested_position;
	entry->placement_pass_kind = g_decal_placement_pass_kind;
	entry->expires = 0.0f;
	// Taking the address of the count matches the original's code in decal_prepare_projection.
	entry->frame = *(dword const *)&g_render_frame_count;
	real const *lifetime = &definition->lifetime_upper;
	if (*lifetime != 0.0f)
	{
		real time = decal_get_game_seconds();
		entry->expires = *lifetime + time;
	}
}

#define k_decal_direction_dot_limit -0.0001f

// Chooses the decal's orientation, size and sprite and returns whether it can be projected.
// The caller supplies a zeroed preparation. A zero radius multiplier counts as 1.
// A zero limit or nonzero ignore_nearby_limit skips both testing and recording of nearby attempts.
// Reaching the limit or failing to get a texture for a temporary decal returns false.
// @retail 0x17ef10
bool decal_prepare_projection(transform4x3f const *transform, long tag_index,
	s_decal_placement const *placement, vector3f const *direction, real radius_scale,
	bool is_permanent, short sequence_index, long ignore_nearby_limit,
	s_decal_preparation *preparation, s_decal_chain_state *state)
{
	s_decal_tag_settings const *definition =
		(s_decal_tag_settings const *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
	point3f position = placement->point;
	bool result = true;
	if (transform)
		decal_point_to_world(transform, &placement->point, &position);

	// An unexpired attempt with this tag and a positive radius counts if the two spheres
	// touch or overlap in world space. Each radius uses the tag maximum times nearby_scale
	// (zero means one), independent of the chosen size and the caller's radius_scale.
	if (definition->nearby_limit > 0 && !ignore_nearby_limit)
	{
		real scale = definition->nearby_scale;
		real now = decal_get_game_seconds();
		long count = 0;
		if (scale == 0.0f)
			scale = 1.0f;
		for (long i = 0; i < k_decal_recent_placement_count; ++i)
		{
			s_decal_recent_placement const *entry = &DECAL_RECENT_PLACEMENTS[i];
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

		// The first empty or expired slot wins. At the instant of expiry an attempt stops
		// counting, but its slot qualifies as expired only later. Otherwise the last slot
		// with the lowest frame wins. A choice of frame zero always yields to the next slot.
		long chosen = NONE;
		dword oldest = 0;
		for (dword j = 0; j < k_decal_recent_placement_count; ++j)
		{
			s_decal_recent_placement *entry = &DECAL_RECENT_PLACEMENTS[j];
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
			s_decal_recent_placement *entry = &DECAL_RECENT_PLACEMENTS[chosen];
			decal_remember_placement(entry, definition, tag_index, &position, scale);
		}
	}

	// A hit pointing far enough into the surface can set the orientation. Otherwise
	// the chain supplies a saved angle or draws a new one.
	vector3f normal = placement->plane.n;
	vector3f tangent, perpendicular;
	real cosine, sine;
	if ((definition->flags & k_decal_follows_direction_flag) &&
		k_decal_direction_dot_limit > dot3f(&normal, direction))
	{
		cosine = -1.0f;
		sine = 0.0f;
		if (definition->flags & k_decal_snaps_direction_flag)
		{
			// Of eight directions in the surface plane, the tangent most opposed to the hit wins.
			// With cosine -1 and sine 0 the decal's left axis points the other way.
			transform4x3f basis;
			matrix4x3_on_plane(&placement->plane, &basis);
			vector3f local;
			decal_vector_to_surface_frame(&basis, direction, &local);
			long selected = k_decal_snap_positive_y;
			real minimum = FLT_MAX;
			for (long k = 0; k < k_decal_snap_direction_count; ++k)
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
			// The starting choice and every possible replacement are valid indices, so the fallback is unreachable.
			if (selected != k_decal_snap_direction_count)
			{
				tangent.i = (real)g_decal_snap_axis_x_table[selected];
				tangent.j = (real)g_decal_snap_axis_y_table[selected];
				tangent.k = 0.0f;
				perpendicular.i = (real)g_decal_snap_axis_y_table[selected];
				perpendicular.j = (real)-g_decal_snap_axis_x_table[selected];
				perpendicular.k = 0.0f;
				decal_vector_from_surface_frame(&basis, &tangent, &tangent);
				decal_vector_from_surface_frame(&basis, &perpendicular, &perpendicular);
			}
			else
			{
				tangent = basis.left;
				perpendicular = basis.up;
			}
		}
		else
		{
			// Without snapping, the tangent is perpendicular to the incoming direction and
			// the surface normal. A head-on hit makes both cross products zero.
			cross3f_staged(&normal, direction, &tangent);
			cross3f_staged(&normal, &tangent, &perpendicular);
		}
	}
	else
	{
		// Chained decals can share the same random rotation.
		if (!state->reuse)
			state->angle = random_real_between(&g_random_seeds->local_seed, NULL, 0, 0.0f, k_radians_per_turn);
		real angle = state->angle;
		cosine = (real)cos(angle);
		sine = (real)sin(angle);
		vector3f_get_any_perpendicular(&normal, &tangent);
		cross3f_staged(&normal, &tangent, &perpendicular);
	}
	normalize3d(&tangent);
	normalize3d(&perpendicular);
	preparation->projection.matrix.position = placement->point;
	preparation->projection.matrix.up = normal;
	preparation->projection.matrix.forward.i = perpendicular.i * cosine - tangent.i * sine;
	preparation->projection.matrix.forward.j = perpendicular.j * cosine - tangent.j * sine;
	preparation->projection.matrix.forward.k = perpendicular.k * cosine - tangent.k * sine;
	preparation->projection.matrix.left.i = tangent.i * cosine + perpendicular.i * sine;
	preparation->projection.matrix.left.j = tangent.j * cosine + perpendicular.j * sine;
	preparation->projection.matrix.left.k = tangent.k * cosine + perpendicular.k * sine;

	// With sequence_index set to NONE, a new or shared choice is clamped to this bitmap's range.
	// A bitmap without sequences uses index zero even for an explicit request.
	preparation->bitmap = g_tag_instances[definition->bitmap_tag_index & k_tag_index_mask].bitmap;
	if (preparation->bitmap->sequence_count > 0)
	{
		if (sequence_index != NONE)
			preparation->sequence_index = sequence_index;
		else
		{
			if (!state->reuse)
				// random_index excludes its upper bound, so a fresh choice skips the last of two or more sequences.
				state->sequence_choice = random_index(&g_random_seeds->local_seed,
					(short)((short)preparation->bitmap->sequence_count - 1));
			preparation->sequence_index = (short)(state->sequence_choice < 0 ? 0
				: state->sequence_choice > preparation->bitmap->sequence_count - 1
					? preparation->bitmap->sequence_count - 1 : state->sequence_choice);
		}
	}
	else
		preparation->sequence_index = 0;
	preparation->frame_index = 0;

	// The first sprite frame gives the bounds around its pivot. Otherwise the whole bitmap
	// covers a rectangle centered on the hit.
	if (radius_scale == 0.0f)
		radius_scale = 1.0f;
	if (!state->reuse)
		state->radius_fraction = random_next_real(&g_random_seeds->local_seed, NULL, 0);
	preparation->projection.radius = ((definition->maximum_radius - definition->minimum_radius)
		* state->radius_fraction + definition->minimum_radius) * radius_scale;
	if (preparation->bitmap->kind == _bitmap_kind_sprites && decal_compute_frame_rectangles(definition,
		preparation->sequence_index, 0, preparation->projection.radius,
		&preparation->texture_bounds, &preparation->projection.bounds))
	{
		preparation->sequence = &preparation->bitmap->sequences[preparation->sequence_index];
		preparation->frame = &preparation->sequence->sprites[preparation->frame_index];
		preparation->bitmap_index = preparation->frame->bitmap_index;
	}
	else
	{
		real aspect = 1.0f;
		if (definition->flags & k_decal_scale_height_by_aspect_flag)
		{
			s_bitmap_element *data = &preparation->bitmap->bitmaps[preparation->bitmap_index];
			aspect = (real)data->height / (real)data->width;
		}
		preparation->projection.bounds.x0 = 0.0f - preparation->projection.radius;
		preparation->projection.bounds.y0 = 0.0f - preparation->projection.radius * aspect;
		preparation->projection.bounds.x1 = preparation->projection.radius;
		preparation->projection.bounds.y1 = preparation->projection.radius * aspect;
		preparation->texture_bounds.x0 = preparation->texture_bounds.y0 = 0.0f;
		preparation->texture_bounds.x1 = preparation->texture_bounds.y1 = 1.0f;
	}

	// Temporary decals need a texture now. A substitute will do.
	if (!is_permanent)
	{
		// This view names s_bitmap_element's three block indices separately to match the original's code.
		s_bitmap_predict_view *data = (s_bitmap_predict_view *)&preparation->bitmap->bitmaps[preparation->bitmap_index];
		D3DTexture *texture = NULL;
		if (data->last_valid_frame > g_texture_cache_frame_index)
			texture = data->texture;
		if (!texture)
		{
			// This form stands to match the original's code.
			_mm_prefetch((char const *)&data->flags, _MM_HINT_T0);
			_mm_prefetch((char const *)&data->block_index_0, _MM_HINT_T0);
			_mm_prefetch((char const *)&data->block_index_1, _MM_HINT_T0);
			_mm_prefetch((char const *)&data->block_index_2, _MM_HINT_T0);
			_mm_prefetch((char const *)data->texture, _MM_HINT_T0);
			// The texture cache takes its own view of the bitmap element.
			// After a miss, the fetch can still return shared or resident pixels without starting a read.
			if (!texture_cache_bitmap_get_texture((s_bitmap_data *)data, k_bitmap_fetch_load_flag, 0.0f)
				&& !texture_cache_bitmap_fetch_texture((s_bitmap_data *)data, k_bitmap_fetch_load_flag, 0.0f))
				result = false;
		}
	}

	if (result)
	{
		decal_quad_build(&preparation->projection.matrix, &preparation->projection.bounds, &preparation->projection.quad);
		preparation->projection.orientation_bounds[0].lo = preparation->projection.orientation_bounds[0].hi = preparation->projection.matrix.up.i;
		preparation->projection.orientation_bounds[1].lo = preparation->projection.orientation_bounds[1].hi = preparation->projection.matrix.up.j;
		preparation->projection.orientation_bounds[2].lo = preparation->projection.orientation_bounds[2].hi = preparation->projection.matrix.up.k;
	}
	return result;
}

bool g_decal_placement_enabled = true;

#define k_decal_minimum_spread_diameter 0.2f
#define k_decal_search_radius_scale 0.25f

/* The initial trace starts behind the point and nearby traces start ahead of the hit.
   For a short initial vector the offset shrinks in proportion to its length. */
#define k_decal_trace_margin 0.01f

/* The seed of the random choices of a permanent decal, together with its place */
#define k_decal_permanent_seed 0xdeadc0de

// Places a decal on the level or an instance, then any decals that its tag chains to the same hit.
// For a level or instance hit, source must point to a full s_collision_test_result.
// A null source or object hit traces along trace_vector for its full length. The starting offset
// uses a normalized copy unless the vector is shorter than 0.0001, when the copy stays unchanged.
// Deterministic placement makes permanent decals, seeds from point and restores the old seed.
// A temporary decal can spread to nearby instances if the first tag's unscaled maximum diameter
// exceeds 0.2 world units. After an instance hit, up to six rays also search for level geometry.
// A nonzero quad_points supplies four writable corners and skips the nearby test and recording
// on the initial hit only. For an instance, supply local corners. Clipping any polygons there
// moves the corners to world space in place, even if creation fails.
// @retail 0x17e670
void decal_place_at_point(point3f const *point, s_effect_source *source, long tag_index,
	vector3f const *trace_vector, real radius_scale, bool deterministic, long sequence_index, long quad_points)
{
	if (!g_decal_placement_enabled)
		return;
	s_decal_tag_settings const *definition =
		(s_decal_tag_settings const *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
	dword saved_seed = g_random_seeds->local_seed;
	bool initial_level_hit = false;
	long excluded = NONE;
	long cluster = NONE;
	if (deterministic)
	{
		// The seed uses the bit patterns of all three coordinates.
		dword const *bits = (dword const *)point;
		g_random_seeds->local_seed = bits[0] ^ bits[1] ^ bits[2] ^ k_decal_permanent_seed;
	}
	// The surface that was hit, by the caller or by a trace
	point3f center;
	vector3f direction = *trace_vector;
	vector3f_normalize_get_length(&direction);
	point3f start;
	point_offset_along_vector(point, &direction, -k_decal_trace_margin, &start);
	{
		s_decal_placement collision;
		collision.material_type = NONE;
		// s_effect_source describes only the prefix of the caller's collision result.
		s_decal_placement *placement = (s_decal_placement *)source;
		bool found = true;
		if (!placement || placement->type == _collision_hit_object)
		{
			found = collision_trace_line(k_collision_decal_mask, &start, trace_vector, NONE, NONE,
				(s_collision_test_result *)&collision);
		}
		if (found)
		{
			if (!placement || placement->type == _collision_hit_object)
				placement = &collision;
			cluster = (short)placement->end_cluster_and_bsp_index;
			if (placement->type == _collision_hit_level)
			{
				initial_level_hit = true;
				center = placement->point;
				g_decal_requested_position = placement->point;
				g_decal_placement_pass_kind = _decal_pass_level;
				decal_place_chain((s_decal_mesh_view const *)g_structure_collision_bsp, 0, tag_index,
					placement, trace_vector, radius_scale, deterministic, sequence_index, quad_points);
			}
			else if (placement->type == _collision_hit_instance)
			{
				// Clip the decal in the instance's own coordinates.
				s_structure_geometry_instance *instance =
					&g_loaded_level_section->instances[placement->geometry_instance_index];
				s_structure_instance_definition const *instance_definition =
					&g_loaded_level_section->instance_definitions[instance->definition_index];
				transform4x3f const *matrix = &instance->transform;
				if (placement != &collision)
					decal_placement_copy(&collision, placement);
				excluded = placement->geometry_instance_index;
				center = placement->point;
				matrix4x3_unapply_point(matrix, &collision.point, &collision.point);
				matrix4x3_unapply_plane(matrix, &collision.plane, &collision.plane);
				vector3f local_direction;
				matrix4x3_unapply_vector(matrix, trace_vector, &local_direction);
				g_decal_requested_position = center;
				g_decal_placement_pass_kind = _decal_pass_instance;
				// Transform the four supplied points back to world space after a successful clip.
				if (decal_place_chain((s_decal_mesh_view const *)&instance_definition->bsp, matrix, tag_index,
					&collision, &local_direction, radius_scale, deterministic, sequence_index, quad_points) && quad_points)
					matrix4x3_apply_to_point_array(matrix, k_decal_quad_corner_count,
						(point3f const *)quad_points, (point3f *)quad_points);
			}
		}
	}

	// A level or instance hit can spread even if the first placement failed.
	// The cutoff uses the first tag's maximum diameter before scaling.
	if (definition->maximum_radius * 2.0f > k_decal_minimum_spread_diameter && !deterministic &&
		(initial_level_hit || excluded != NONE))
	{
		// Unlike projection, the nearby search keeps a zero radius scale.
		real search_radius = radius_scale * definition->maximum_radius * k_decal_search_radius_scale;
		s_structure_geometry_instance *nearby[k_structure_instance_limit];
		long count = decal_find_nearby_instances(excluded, cluster, &center, search_radius, k_structure_instance_limit, nearby);
		// Each ray must hit the instance it aims at.
		for (long i = 0; i < count; ++i)
		{
			s_structure_geometry_instance *instance = nearby[i];
			s_structure_instance_definition const *instance_definition =
				&g_loaded_level_section->instance_definitions[instance->definition_index];
			s_decal_placement adjacent;
			adjacent.material_type = NONE;
			vector3f delta;
			vector3d_from_points3d(&center, &instance->center, &delta);
			if (vector3f_normalize_get_length(&delta) >= k_real_math_minimum_length)
			{
				point3f origin;
				point_offset_along_vector(&center, &delta, k_decal_trace_margin, &origin);
				vector3f_scale(&delta, search_radius * 2.0f, &delta);
				if (collision_trace_line(k_collision_level_geometry_mask, &origin, &delta, NONE, NONE,
					(s_collision_test_result *)&adjacent) && adjacent.type == _collision_hit_instance
					&& instance == &g_loaded_level_section->instances[adjacent.geometry_instance_index])
				{
					transform4x3f const *matrix = &instance->transform;
					matrix4x3_unapply_point(matrix, &adjacent.point, &adjacent.point);
					matrix4x3_unapply_plane(matrix, &adjacent.plane, &adjacent.plane);
					matrix4x3_unapply_vector(matrix, &delta, &delta);
					g_decal_placement_pass_kind = _decal_pass_nearby_instance;
					decal_place_chain((s_decal_mesh_view const *)&instance_definition->bsp, matrix, tag_index,
						&adjacent, &delta, radius_scale, false, sequence_index, 0);
				}
			}
		}

		// From an instance, rays search both ways along each axis. The first level hit
		// that produces polygons ends the search, even if creation fails.
		if (!initial_level_hit)
		{
			vector3f ray_directions[2 * k_real_axis_count] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
			for (long j = 0; j < sizeof(ray_directions) / sizeof(ray_directions[0]); ++j)
			{
				s_decal_placement world;
				world.material_type = NONE;
				point3f origin;
				point_offset_along_vector(&center, &ray_directions[j], k_decal_trace_margin, &origin);
				vector3f ray;
				vector3f_scale(&ray_directions[j], search_radius * 2.0f, &ray);
				if (collision_trace_line(k_collision_decal_mask, &origin, &ray, NONE, NONE,
					(s_collision_test_result *)&world) && world.type == _collision_hit_level)
				{
					g_decal_placement_pass_kind = _decal_pass_nearby_level;
					if (decal_place_chain((s_decal_mesh_view const *)g_structure_collision_bsp, 0, tag_index,
						&world, &ray, radius_scale, false, sequence_index, 0))
						break;
				}
			}
		}
	}
	if (deterministic)
		g_random_seeds->local_seed = saved_seed;
}
