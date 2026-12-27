// @flags /O2 /arch:SSE /Gr
/* Adds collision shapes to a shape collection: prisms for surfaces, cylinders for edges, and spheres or
   upright capsules for vertices. The shapes are the level or an object grown by the size of the upright
   capsule that is to be tested against them (height between the centers of its ends, radius), so that a test
   of the center of its lower end is enough.
   Start at collision_add_polygon_prism for a face, collision_bsp_add_edge for an edge or
   collision_bsp_build_vertex_capsule for a vertex. */

#include "base_definitions.h"
#include "matrix_transform.h"
#include "real_math_types.h"
#include "vector_products.h"
#include "vector_magnitudes.h"
#include "collision_bsp_queries.h"
#include "collision_shape_construction.h"
#include "vector_dominant_axis.h"
#include "structure_geometry.h"
#include "collision_shape_tests.h"

enum
{
	_axis_x = 0,
	_axis_y,
	_axis_z
};

enum
{
	k_edge_strip_corner_count = 4
};

#define k_bsp_plane_flipped_bit 15
#define k_real_epsilon 0.0001f

// Projects a prism vertex onto the two remaining axes. Dropping the dominant axis gives
// the largest projection. The side keeps the winding consistent.
PRIVATE inline void collision_project_prism_vertex(point3f const *point, short axis,
	byte side, point2f *out)
{
	real x = point->n[g_projection_axis_order_table[axis * (long)k_prism_projection_side_count + side][0]];
	real y = point->n[g_projection_axis_order_table[axis * (long)k_prism_projection_side_count + side][1]];
	out->x = x;
	out->y = y;
}

/* Stores a face as a prism with its outline projected onto two axes. A full prism array gets no more faces.
   For positive height, a downward-facing surface moves down by height so the capsule's lower center tests
   contact at its upper end. If projection drops Z, only the plane needs moving.
   Keep the extra indirection through local_points, to match the original's code. */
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
				// The projected point has only x and y fields. Either can hold world Z.
				short z_coordinate_index = g_projection_axis_order_table[prism->axis * (long)k_prism_projection_side_count + prism->side][1] == _axis_z;
				for (short i = 0; i < prism->point_count; ++i)
					((real *)&prism->points[i])[z_coordinate_index] -= height;
			}
		}
	}
}

// Adds a prism for the polygon to the collection. The prism keeps its source object,
// BSP key and surface properties.
// @retail 0x245270
void collision_add_polygon_prism(real thickness, short count, point3f const *points, plane3f const *plane,
	real height, long object_index, long bsp_key, long surface_index, byte surface_flags,
	byte breakable_index, short material_index, s_collision_shape_collection *collection)
{
	collision_store_projected_face(thickness, count, points, plane, height, object_index, bsp_key,
		surface_index, surface_flags, breakable_index, material_index, collection);
}

// Adds a prism for one side of the upright strip between an edge and its lowered copy.
// The strip's corners already span the capsule height. Both sides pass zero for height and normal_k.
// Keep the separate stores for the original compiler.
PRIVATE __forceinline void collision_add_edge_prism(real thickness, short count, point3f const *points,
	real normal_i, real normal_j, real normal_k, real plane_distance,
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
				// The projected point has only x and y fields. Either can hold world Z.
				short z_coordinate_index = g_projection_axis_order_table[prism->axis * (long)k_prism_projection_side_count + prism->side][1] == _axis_z;
				for (short i = 0; i < prism->point_count; ++i)
					((real *)&prism->points[i])[z_coordinate_index] -= height;
			}
		}
	}
}

// Turn left in the horizontal plane. A vertical edge gives a zero vector.
PRIVATE __forceinline void collision_edge_horizontal_normal(vector3f const *direction, vector2f *perpendicular)
{
	perpendicular->i = -direction->j;
	perpendicular->j = direction->i;
}

/* Adds an edge as a cylinder. With a height, it also adds the edge lowered by it and a prism for each side of
   the upright strip between the two. An edge shorter than 0.0001 in the XY plane gets no strip. */
// @retail 0x244de0
void collision_add_extruded_edge(point3f const *start, vector3f const *edge_vector, real height,
	real edge_radius, long owner_object_index, long bsp_key, long surface_index, byte surface_flags,
	byte breakable_index, short material_index, s_collision_shape_collection *collection)
{
	if (collection->cylinder_count < k_maximum_collision_shapes)
	{
		s_cylinder_shape *cylinder = &collection->cylinders[collection->cylinder_count++];
		cylinder->header.object_index = owner_object_index;
		cylinder->header.bsp_key = bsp_key;
		cylinder->header.surface_index = surface_index;
		cylinder->header.surface_flags = surface_flags;
		cylinder->header.breakable_index = breakable_index;
		cylinder->header.material_index = material_index;
		cylinder->origin = *start;
		cylinder->vector = *edge_vector;
		cylinder->radius = edge_radius;
	}

	// The lower copy tests the upper end of the moving capsule.
	if (height > 0.f)
	{
		if (collection->cylinder_count < k_maximum_collision_shapes)
		{
			s_cylinder_shape *cylinder = &collection->cylinders[collection->cylinder_count++];
			cylinder->header.object_index = owner_object_index;
			cylinder->header.bsp_key = bsp_key;
			cylinder->header.surface_index = surface_index;
			cylinder->header.surface_flags = surface_flags;
			cylinder->header.breakable_index = breakable_index;
			cylinder->header.material_index = material_index;
			real_point3d_set(&cylinder->origin, start->x, start->y, start->z - height);
			cylinder->vector = *edge_vector;
			cylinder->radius = edge_radius;
		}

		// Sweep the edge down to cover contacts between the two ends.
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
			collision_add_edge_prism(edge_radius, k_edge_strip_corner_count, corners,
				side_normal.i, side_normal.j, 0.f, plane_distance, 0.f, owner_object_index, bsp_key,
				surface_index, surface_flags, breakable_index, material_index, collection);

			// Reverse the winding and the plane so the strip also blocks travel from the other side.
			point3f swapped_corner = corners[1];
			corners[1] = corners[3];
			corners[3] = swapped_corner;
			collision_add_edge_prism(edge_radius, k_edge_strip_corner_count, corners,
				0.f - side_normal.i, 0.f - side_normal.j, 0.f, 0.f - plane_distance, 0.f, owner_object_index,
				bsp_key, surface_index, surface_flags, breakable_index, material_index, collection);
		}
	}
}

// Adds a vertex of the BSP as a sphere or, with a height, as an upright capsule that reaches down from it.
// matrix places the BSP in the world, or is null if it is there already. The surface properties are those of
// the first edge's forward surface. object_index is the object and bsp_key the packed key of the BSP.
// @retail 0x245400
void collision_bsp_build_vertex_capsule(s_collision_bsp_geometry const *source, long vertex_index,
	transform4x3f const *matrix, real height, real radius, long object_index,
	long bsp_key, s_collision_shape_collection *list)
{
	s_collision_bsp_vertex const *vertex = &source->vertices[vertex_index];
	s_collision_bsp_edge const *edge = &source->edges[vertex->first_edge_index];
	s_collision_bsp_surface_view const *face = &source->surfaces[edge->forward_surface_index];
	point3f transformed;
	point3f const *point = matrix ?
		matrix_transform_point(matrix, &vertex->position, &transformed) : &vertex->position;
	collision_add_vertical_capsule(height, radius, list, object_index, bsp_key, edge->forward_surface_index,
		face->flags, face->breakable_index, point, face->material_index);
}

// Builds collision shapes around a BSP edge. A cylinder covers the edge. Positive height also adds
// a lowered copy and, where the edge has enough horizontal length, the two sides of the strip between them.
// Skips edges between faces with identical oriented plane indices.
// For distinct planes, the triple product rejects concave corners with a tolerance of 0.0001.
// The edge uses the forward surface's properties and the same world transform as a vertex.
// @retail 0x245540
void collision_bsp_add_edge(s_collision_bsp_geometry const *source, long edge_index,
	transform4x3f const *matrix, real height, real radius,
	long object_index, long bsp_key, s_collision_shape_collection *collection)
{
	s_collision_bsp_edge const *edge = &source->edges[edge_index];
	s_collision_bsp_surface_view const *surfaces = source->surfaces;
	s_collision_bsp_surface_view const *reverse_face = &surfaces[edge->reverse_surface_index];
	short reverse_plane_key = reverse_face->plane_index;
	long forward_surface_index = edge->forward_surface_index;
	s_collision_bsp_surface_view const *forward_face = &surfaces[forward_surface_index];
	short forward_plane_key = forward_face->plane_index;
	if (forward_plane_key != reverse_plane_key)
	{
		// The high bit reverses a face without changing which plane it uses.
		s_collision_bsp_vertex const *vertices = source->vertices;
		s_collision_bsp_vertex const *tail_vertex = &vertices[edge->endpoints[0]];
		point3f const *start = &tail_vertex->position;
		point3f const *end = &vertices[edge->endpoints[1]].position;
		long forward_plane_reference = forward_plane_key;
		long forward_plane_index = forward_plane_reference & k_bsp3d_plane_index_mask;
		long reverse_plane_reference = reverse_face->plane_index;
		long reverse_plane_index = reverse_plane_reference & k_bsp3d_plane_index_mask;
		plane3f const *plane_table = source->planes;
		plane3f const *forward_plane = &plane_table[forward_plane_index];
		plane3f const *reverse_plane = &plane_table[reverse_plane_index];
		bool forward_is_flipped = ((dword)forward_plane_reference >> k_bsp_plane_flipped_bit) & 1;
		bool reverse_is_flipped = ((dword)reverse_plane_reference >> k_bsp_plane_flipped_bit) & 1;
		vector3f edge_vector;
		vector3d_from_points3d(&tail_vertex->position, end, &edge_vector);

		// Reversing just one face swaps the sign of the convexity test.
		if (forward_plane_index != reverse_plane_index)
		{
			if (!((forward_is_flipped == reverse_is_flipped &&
					triple_product3f(&forward_plane->n, &reverse_plane->n, &edge_vector) > -k_real_epsilon) ||
				(forward_is_flipped != reverse_is_flipped &&
					triple_product3f(&forward_plane->n, &reverse_plane->n, &edge_vector) < k_real_epsilon)))
				return;
		}

		// Rotate and scale the edge into world space. The y terms are reordered to match the original's code.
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

			// Only the starting point also takes the translation.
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

		collision_add_extruded_edge(start, &edge_vector, height, radius, object_index, bsp_key, forward_surface_index,
			forward_face->flags, forward_face->breakable_index, forward_face->material_index, collection);
	}
}

PRIVATE inline void collision_set_capsule_point(point3f *point, real position_x, real position_y, real position_z)
{
	point->x = position_x;
	point->y = position_y;
	point->z = position_z;
}

// Adds an upright capsule to the list. position is the center of its upper sphere, and the lower one is
// height below it. Without a height the capsule is a single sphere. What does not fit in the list is left
// out.
// @retail 0x244ca0
void collision_add_vertical_capsule(real height, real radius, s_collision_shape_collection *list, long object_index, long bsp_key, long surface_index, byte surface_flags, byte breakable_index, point3f const *position, short material_index)
{
	if (list->sphere_count < k_maximum_collision_shapes)
	{
		s_sphere_shape *upper_sphere = &list->spheres[list->sphere_count++];

		upper_sphere->header.object_index = object_index;
		upper_sphere->header.bsp_key = bsp_key;
		upper_sphere->header.surface_flags = surface_flags;
		upper_sphere->header.breakable_index = breakable_index;
		upper_sphere->header.surface_index = surface_index;
		upper_sphere->header.material_index = material_index;
		upper_sphere->center = *position;
		upper_sphere->radius = radius;
	}

	// At zero height the upper sphere covers the whole capsule.
	if (height > 0.0f)
	{
		real lower_z = position->z - height;

		if (list->sphere_count < k_maximum_collision_shapes)
		{
			s_sphere_shape *lower_sphere = &list->spheres[list->sphere_count++];

			lower_sphere->header.object_index = object_index;
			lower_sphere->header.bsp_key = bsp_key;
			lower_sphere->header.surface_index = surface_index;
			lower_sphere->header.surface_flags = surface_flags;
			lower_sphere->header.breakable_index = breakable_index;
			lower_sphere->header.material_index = material_index;
			collision_set_capsule_point(&lower_sphere->center, position->x, position->y, lower_z);
			lower_sphere->radius = radius;
		}

		// The cylinder can fit even when both caps were omitted.
		if (list->cylinder_count < k_maximum_collision_shapes)
		{
			s_cylinder_shape *cylinder = &list->cylinders[list->cylinder_count++];

			cylinder->header.object_index = object_index;
			cylinder->header.bsp_key = bsp_key;
			cylinder->header.surface_index = surface_index;
			cylinder->header.surface_flags = surface_flags;
			cylinder->header.breakable_index = breakable_index;
			cylinder->header.material_index = material_index;
			collision_set_capsule_point(&cylinder->origin, position->x, position->y, lower_z);
			cylinder->vector.i = 0.0f;
			cylinder->vector.j = 0.0f;
			cylinder->vector.k = height;
			cylinder->radius = radius;
		}
	}
}
