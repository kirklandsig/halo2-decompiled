// @flags /O2 /arch:SSE /Gr
/* Adds collision shapes to a shape collection: prisms for surfaces, cylinders for edges, and spheres or
   upright capsules for vertices. The shapes are the level or an object grown by the size of the upright
   capsule that is to be tested against them (height between the centers of its ends, radius), so that a test
   of the center of its lower end is enough. */

#include "base_definitions.h"
#include "matrix_transform.h"
#include "normalize3d.h"
#include "real_math_types.h"
#include <math.h>
#include "vector_products.h"
#include "vector_magnitudes.h"
#include "collision_shape_construction.h"
#include "vector_dominant_axis.h"
#include "ctf_assault.h"

#include "collision_shape_tests.h"

enum
{
	_axis_x = 0,
	_axis_y,
	_axis_z
};

enum
{
	k_maximum_collision_shapes = 256,
	k_edge_strip_corner_count = 4
};

#define k_bsp_plane_index_mask 0x7fff
#define k_bsp_plane_flipped_bit 15
#define k_real_epsilon 0.0001f

/* Leaves out one axis of a point; side is 1 when the plane's normal points along the positive axis. */
PRIVATE inline void collision_project_prism_vertex(point3f const *point, short axis,
	byte side, point2f *out)
{
	real x = point->n[g_projection_axis_order_table[axis * 2 + side][0]];
	real y = point->n[g_projection_axis_order_table[axis * 2 + side][1]];
	out->x = x;
	out->y = y;
}

/* Fills the next prism of the collection. With a height, a surface that looks down is lowered by it: its
   plane, and in the flattened polygon the coordinate that comes from z. Nothing is added to a full
   collection. local_points is there to match the original's code. */
PRIVATE __forceinline void collision_store_projected_face(real thickness, short count, point3f const *points, plane3f const *plane,
	real height, long object_index, long bsp_key, long surface_index, byte surface_flags,
	byte breakable_index, short material_index, s_collision_shape_collection *collection)
{
	point3f const *const *local_points = &points;
	if (collection->prism_count < k_maximum_collision_shapes)
	{
		s_prism_shape *prism = &collection->prisms[collection->prism_count++];
		prism->header.object_index = object_index;
		prism->header.bsp_key = bsp_key;
		prism->header.surface_index = surface_index;
		prism->header.surface_flags = surface_flags;
		prism->header.breakable_index = breakable_index;
		prism->header.material_index = material_index;
		prism->plane = *plane;
		prism->thickness = thickness;
		prism->axis = vector3f_get_dominant_axis(&prism->plane.n);
		prism->side = prism->plane.n.n[prism->axis] > 0.f ? 1 : 0;
		prism->point_count = count;
		for (short i = 0; i < prism->point_count; ++i)
		{
			collision_project_prism_vertex(&(*local_points)[i], prism->axis, prism->side, &prism->points[i]);
		}
		if (height > 0.f && plane->k < 0.f)
		{
			prism->plane.d -= prism->plane.k * height;
			if (prism->axis != _axis_z)
			{
				short z_coordinate_index = g_projection_axis_order_table[prism->axis * 2 + prism->side][1] == _axis_z;
				for (short i = 0; i < prism->point_count; ++i)
					((real *)&prism->points[i])[z_coordinate_index] -= height;
			}
		}
	}
}

// Each polygon prism keeps its source object, BSP key and surface properties.
// @retail 0x245270
void collision_add_polygon_prism(real thickness, short count, point3f const *points, plane3f const *plane,
	real height, long object_index, long bsp_key, long surface_index, byte surface_flags,
	byte breakable_index, short material_index, s_collision_shape_collection *collection)
{
	collision_store_projected_face(thickness, count, points, plane, height, object_index, bsp_key,
		surface_index, surface_flags, breakable_index, material_index, collection);
}

/* The same as collision_store_projected_face, with the plane given as four numbers. */
PRIVATE __forceinline void collision_add_edge_prism(real thickness, short count, point3f const *points, real normal_i, real normal_j, real normal_k, real plane_distance,
	real height, long object_index, long bsp_key, long surface_index, byte surface_flags,
	byte breakable_index, short material_index, s_collision_shape_collection *collection)
{
	if (collection->prism_count < k_maximum_collision_shapes)
	{
		s_prism_shape *prism = &collection->prisms[collection->prism_count++];
		prism->header.object_index = object_index;
		prism->header.bsp_key = bsp_key;
		prism->header.surface_index = surface_index;
		prism->header.surface_flags = surface_flags;
		prism->header.breakable_index = breakable_index;
		prism->header.material_index = material_index;
		vector3f *normal = &prism->plane.n;
		normal->i = normal_i;
		normal->j = normal_j;
		normal->k = normal_k;
		prism->plane.d = plane_distance;
		prism->thickness = thickness;
		prism->axis = vector3f_get_dominant_axis(&prism->plane.n);
		prism->side = prism->plane.n.n[prism->axis] > 0.f ? 1 : 0;
		prism->point_count = count;
		for (short i = 0; i < prism->point_count; ++i)
		{
			collision_project_prism_vertex(&points[i], prism->axis, prism->side, &prism->points[i]);
		}
		if (height > 0.f && normal_k < 0.f)
		{
			prism->plane.d -= prism->plane.k * height;
			if (prism->axis != _axis_z)
			{
				short z_coordinate_index = g_projection_axis_order_table[prism->axis * 2 + prism->side][1] == _axis_z;
				for (short i = 0; i < prism->point_count; ++i)
					((real *)&prism->points[i])[z_coordinate_index] -= height;
			}
		}
	}
}

/* the direction turned to the left by a quarter turn in the horizontal plane; not normalized */
PRIVATE __forceinline void collision_edge_horizontal_normal(vector3f const *direction, vector2f *perpendicular)
{
	perpendicular->i = -direction->j;
	perpendicular->j = direction->i;
}

/* Adds an edge as a cylinder. With a height, it also adds the edge lowered by it and a prism for each side of
   the upright strip between the two. A vertical edge has no such strip. */
// @retail 0x244de0
void collision_add_extruded_edge(point3f const *start, vector3f const *edge_vector, real height,
	real edge_radius, long owner_object_index, long bsp_position, long surface_index, byte surface_flags,
	byte breakable_index, short material_index, s_collision_shape_collection *collection)
{
	if (collection->cylinder_count < k_maximum_collision_shapes)
	{
		s_cylinder_shape *cylinder = &collection->cylinders[collection->cylinder_count++];
		cylinder->header.object_index = owner_object_index;
		cylinder->header.bsp_key = bsp_position;
		cylinder->header.surface_index = surface_index;
		cylinder->header.surface_flags = surface_flags;
		cylinder->header.breakable_index = breakable_index;
		cylinder->header.material_index = material_index;
		cylinder->origin = *start;
		cylinder->vector = *edge_vector;
		cylinder->radius = edge_radius;
	}
	if (height > 0.f)
	{
		if (collection->cylinder_count < k_maximum_collision_shapes)
		{
			s_cylinder_shape *cylinder = &collection->cylinders[collection->cylinder_count++];
			cylinder->header.object_index = owner_object_index;
			cylinder->header.bsp_key = bsp_position;
			cylinder->header.surface_index = surface_index;
			cylinder->header.surface_flags = surface_flags;
			cylinder->header.breakable_index = breakable_index;
			cylinder->header.material_index = material_index;
			real_point3d_set(&cylinder->origin, start->x, start->y, start->z - height);
			cylinder->vector = *edge_vector;
			cylinder->radius = edge_radius;
		}
		vector2f side_normal;
		collision_edge_horizontal_normal(edge_vector, &side_normal);
		if (normalize2d_fast(&side_normal) != 0.f)
		{
			real plane_distance = start->y * side_normal.j + start->x * side_normal.i;
			point3f corners[k_edge_strip_corner_count];
			corners[0] = *start;
			corners[1].x = start->x + edge_vector->i;
			corners[1].y = start->y + edge_vector->j;
			corners[1].z = start->z + edge_vector->k;
			corners[2] = corners[1];
			corners[2].z -= height;
			corners[3] = *start;
			corners[3].z -= height;
			collision_add_edge_prism(edge_radius, k_edge_strip_corner_count, corners, side_normal.i, side_normal.j, 0.f, plane_distance, 0.f, owner_object_index, bsp_position, surface_index, surface_flags, breakable_index, material_index, collection);
			point3f swapped_corner = corners[1];
			corners[1] = corners[3];
			corners[3] = swapped_corner;
			collision_add_edge_prism(edge_radius, k_edge_strip_corner_count, corners, 0.f - side_normal.i, 0.f - side_normal.j, 0.f, 0.f - plane_distance, 0.f, owner_object_index, bsp_position, surface_index, surface_flags, breakable_index, material_index, collection);
		}
	}
}

/* A surface of the BSP. In plane_index the bit 0x8000 tells that the surface faces against its plane. */
struct s_collision_bsp_face
{
	short plane_index;
	short first_edge_index;
	byte flags;
	byte breakable_index;
	short material_index;
};

/* an edge: its two ends and the surfaces on its two sides */
struct s_collision_bsp_edge
{
	word tail_vertex_index;
	word head_vertex_index;
	byte field_04[4];
	short forward_surface_index;
	short reverse_surface_index;
};

struct s_collision_bsp_vertex
{
	point3f point;
	word first_edge_index;
	word field_0e;
};

struct s_collision_bsp_geometry
{
	byte field_00[0xc];
	plane3f *planes;
	byte field_10[0x1c];
	s_collision_bsp_face *surfaces;
	long field_30;
	s_collision_bsp_edge *edges;
	long field_38;
	s_collision_bsp_vertex *vertices;
};

PRIVATE inline point3f *collision_transform_vertex(transform4x3f const *matrix,
	point3f const *point, point3f *out)
{
	real x = point->x;
	real y = point->y;
	real z = point->z;
	if (matrix->scale != 1.f)
	{
		x = matrix->scale * x;
		y = matrix->scale * y;
		z = matrix->scale * z;
	}
	out->x = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x + matrix->position.x;
	out->y = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x + matrix->position.y;
	out->z = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x + matrix->position.z;
	return out;
}

// Adds a vertex of the BSP as a sphere or, with a height, as an upright capsule that reaches down from it.
// matrix places the BSP in the world, or is null if it is there already. The surface properties are those of
// the first edge's forward surface. object_index is the object and bsp_key the packed key of the BSP.
// @retail 0x245400
void collision_bsp_build_vertex_capsule(s_collision_bsp_geometry const *source, long vertex_index,
	transform4x3f const *matrix, real height, real radius, long object_index,
	long bsp_key, s_line_list *list)
{
	s_collision_bsp_vertex const *vertex = &source->vertices[vertex_index];
	s_collision_bsp_edge const *edge = &source->edges[vertex->first_edge_index];
	s_collision_bsp_face const *face = &source->surfaces[edge->forward_surface_index];
	point3f transformed;
	point3f const *point = matrix ?
		collision_transform_vertex(matrix, &vertex->point, &transformed) : &vertex->point;
	collision_add_vertical_capsule(height, radius, list, object_index, bsp_key, edge->forward_surface_index,
		face->flags, face->breakable_index, point, face->material_index);
}

// Skips edges between faces with identical oriented plane indices.
// For distinct planes, the triple product rejects concave corners with a tolerance of 0.0001.
// The edge uses the forward surface's properties and the same world transform as a vertex.
// @retail 0x245540
void collision_bsp_add_edge(s_collision_bsp_geometry const *source, long edge_index,
	transform4x3f const *matrix, real height, real radius,
	long object_index, long bsp_position, s_collision_shape_collection *collection)
{
	s_collision_bsp_edge const *edge = &source->edges[edge_index];
	s_collision_bsp_face const *surfaces = source->surfaces;
	s_collision_bsp_face const *reverse_face = &surfaces[edge->reverse_surface_index];
	short reverse_plane_index = reverse_face->plane_index;
	long first_surface_index = edge->forward_surface_index;
	s_collision_bsp_face const *forward_face = &surfaces[first_surface_index];
	short forward_plane_index = forward_face->plane_index;
	if (forward_plane_index != reverse_plane_index)
	{
		s_collision_bsp_vertex const *vertices = source->vertices;
		s_collision_bsp_vertex const *tail_vertex = &vertices[edge->tail_vertex_index];
		point3f const *start = &tail_vertex->point;
		point3f const *end = &vertices[edge->head_vertex_index].point;
		long first_plane_reference = forward_plane_index;
		long first_plane_index = first_plane_reference & k_bsp_plane_index_mask;
		long second_plane_reference = reverse_face->plane_index;
		long second_plane_index = second_plane_reference & k_bsp_plane_index_mask;
		plane3f const *plane_table = source->planes;
		plane3f const *first_plane = &plane_table[first_plane_index];
		plane3f const *second_plane = &plane_table[second_plane_index];
		bool first_is_flipped = ((dword)first_plane_reference >> k_bsp_plane_flipped_bit) & 1;
		bool second_is_flipped = ((dword)second_plane_reference >> k_bsp_plane_flipped_bit) & 1;
		vector3f edge_vector;
		vector3d_from_points3d(&tail_vertex->point, end, &edge_vector);
		// Reject concave edges between distinct planes using the triple product.
		if (first_plane_index != second_plane_index)
		{
			if (!((first_is_flipped == second_is_flipped && triple_product3f(&first_plane->n, &second_plane->n, &edge_vector) > -k_real_epsilon) ||
				(first_is_flipped != second_is_flipped && triple_product3f(&first_plane->n, &second_plane->n, &edge_vector) < k_real_epsilon)))
				return;
		}
		// Transform the edge vector and start point into world space when a matrix is given.
		point3f transformed_start;
		if (matrix)
		{
			real edge_x = edge_vector.i;
			real edge_y = edge_vector.j;
			real edge_z = edge_vector.k;
			if (matrix->scale != 1.f)
			{
				edge_x = matrix->scale * edge_x;
				edge_y = matrix->scale * edge_y;
				edge_z = matrix->scale * edge_z;
			}
			real up_i = matrix->up.i * edge_z;
			real left_i = matrix->left.i * edge_y;
			real forward_i = matrix->forward.i * edge_x;
			edge_vector.i = (forward_i + left_i) + up_i;
			real up_j = matrix->up.j * edge_z;
			real left_j = matrix->left.j * edge_y;
			real forward_j = matrix->forward.j * edge_x;
			edge_vector.j = (up_j + forward_j) + left_j;
			real up_k = matrix->up.k * edge_z;
			real left_k = matrix->left.k * edge_y;
			real forward_k = matrix->forward.k * edge_x;
			edge_vector.k = (forward_k + left_k) + up_k;
			real start_x = start->x;
			real start_y = start->y;
			real start_z = start->z;
			if (matrix->scale != 1.f)
			{
				start_x = matrix->scale * start_x;
				start_y = matrix->scale * start_y;
				start_z = matrix->scale * start_z;
			}
			real rotated_x = matrix->forward.i * start_x;
			rotated_x += matrix->up.i * start_z;
			rotated_x += matrix->left.i * start_y;
			transformed_start.x = rotated_x + matrix->position.x;
			real rotated_y = matrix->forward.j * start_x;
			rotated_y += matrix->up.j * start_z;
			rotated_y += matrix->left.j * start_y;
			transformed_start.y = rotated_y + matrix->position.y;
			real rotated_z = matrix->forward.k * start_x;
			rotated_z += matrix->up.k * start_z;
			rotated_z += matrix->left.k * start_y;
			transformed_start.z = rotated_z + matrix->position.z;
			start = &transformed_start;
		}
		collision_add_extruded_edge(start, &edge_vector, height, radius, object_index, bsp_position, first_surface_index,
			forward_face->flags, forward_face->breakable_index,
			forward_face->material_index, collection);
	}
}
