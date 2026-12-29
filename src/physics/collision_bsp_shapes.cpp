// @flags /O2 /arch:SSE /Gr /Ob1
/* Turns the surfaces, edges and vertices of a collision BSP that a sphere touches into the prisms, cylinders
   and spheres of a shape collection, against which points and lines are then tested. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "collision_bsp_shapes.h"
#include "collision_bsp_queries.h"
#include "structure_cluster_portals.h"
#include "collision_shape_construction.h"

#include "collision_shape_tests.h"
#include "structure_geometry.h"

// Keep the calls in the face prism builder out of line as in the original build.
#pragma inline_depth(0)

// Adds a prism for a BSP face if the collection has room. It extends along the face normal by thickness.
// The matrix places the face in world space. A NULL matrix means the face is already there.
// height separates the end centers of the upright capsule. For positive height, a downward-facing face
// moves down by height so the lower center tests contact at the upper end.
// The edge walk must close within k_prism_vertex_limit vertices. The packed BSP key identifies
// the node, BSP, permutation and region of an object.
// @retail 0x245850
void collision_bsp_build_face_prism(long surface_index, s_collision_bsp_geometry const *source,
	transform4x3f const *matrix, real height, real thickness,
	long object_index, long bsp_key, s_collision_shape_collection *collection)
{
	s_collision_bsp_surface_view const *surface = &source->surfaces[surface_index];
	point3f points[k_prism_vertex_limit];
	// The vertex and plane queries take the level view of the same BSP.
	short point_count = collision_bsp_get_surface_vertices((s_bsp3d const *)source, surface_index, points);
	plane3f plane;
	bsp3d_get_plane((s_bsp3d const *)source, surface->plane_index, &plane);
	if (matrix)
	{
		for (short point_index = 0; point_index < point_count; ++point_index)
		{
			point3f const *point = &points[point_index];
			point3f *out = &points[point_index];
			real source_x = point->x;
			real source_y = point->y;
			real source_z = point->z;
			if (matrix->scale != 1.f)
			{
				source_x = matrix->scale * source_x;
				source_y = matrix->scale * source_y;
				source_z = matrix->scale * source_z;
			}
			out->x = matrix->up.i * source_z + matrix->left.i * source_y + source_x * matrix->forward.i + matrix->position.x;
			out->y = matrix->forward.j * source_x + matrix->up.j * source_z + matrix->left.j * source_y + matrix->position.y;
			out->z = matrix->forward.k * source_x + matrix->up.k * source_z + matrix->left.k * source_y + matrix->position.z;
		}
		// The normal rotates with the face. Translation and scale also affect the plane distance.
		real source_x = plane.i;
		real source_y = plane.j;
		real source_z = plane.k;
		plane.i = matrix->forward.i * source_x;
		plane.i += matrix->up.i * source_z;
		plane.i += matrix->left.i * source_y;
		plane.j = matrix->forward.j * source_x;
		plane.j += matrix->up.j * source_z;
		plane.j += matrix->left.j * source_y;
		plane.k = matrix->left.k * source_y;
		plane.k += matrix->forward.k * source_x;
		plane.k += matrix->up.k * source_z;
		plane.d = matrix->position.z * plane.k + matrix->position.y * plane.j +
			matrix->position.x * plane.i + matrix->scale * plane.d;
	}
	collision_add_polygon_prism(thickness, point_count, points, &plane, height, object_index, bsp_key, surface_index,
		surface->flags, surface->breakable_index, surface->material_index, collection);
}
#pragma inline_depth(255)

// Expands the sphere hits so the game can test just the center of an upright capsule's lower end.
// height separates the end centers and thickness is the radius. The edge builder skips flat
// and concave joins. Both object_index and the packed BSP key are NONE for level geometry,
// including geometry instances.
// @retail 0x245aa0
void collision_bsp_expand_sphere_hits(s_bsp_sphere_hits const *hits, s_collision_bsp_geometry const *source,
	transform4x3f const *matrix, real height, real thickness,
	long object_index, long bsp_key, s_collision_shape_collection *collection)
{
	for (long vertex_hit_index = 0; vertex_hit_index < hits->vertices.count; ++vertex_hit_index)
		collision_bsp_build_vertex_capsule(source, hits->vertices.indices[vertex_hit_index], matrix, height, thickness,
			object_index, bsp_key, collection);
	for (long edge_hit_index = 0; edge_hit_index < hits->edges.count; ++edge_hit_index)
		collision_bsp_add_edge(source, hits->edges.indices[edge_hit_index], matrix, height, thickness,
			object_index, bsp_key, collection);
	for (long surface_hit_index = 0; surface_hit_index < hits->surfaces.count; ++surface_hit_index)
		collision_bsp_build_face_prism(hits->surfaces.indices[surface_hit_index], source, matrix, height, thickness,
			object_index, bsp_key, collection);
}
