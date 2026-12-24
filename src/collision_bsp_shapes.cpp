// @flags /O2 /arch:SSE /Gr /Ob1
/* Turns the surfaces, edges and vertices of a collision BSP that a sphere touches into the prisms, cylinders
   and spheres of a shape collection, against which points and lines are then tested. */

#include "base_definitions.h"
#include "real_math_types.h"

struct s_bsp3d;
struct s_collision_bsp_geometry;
struct s_collision_shape_buffer;
struct s_line_list;
short collision_bsp_get_surface_vertices(s_bsp3d const *bsp, long surface_index, point3f *points);
plane3f *bsp3d_get_plane(s_bsp3d const *bsp, long plane_index, plane3f *plane);
void collision_add_polygon_prism(real thickness, short count, point3f const *points, plane3f const *plane,
	real height, long field_00, long field_04, long field_08, byte field_0c,
	byte field_0d, short field_0e, s_collision_shape_buffer *collection);
void collision_bsp_build_vertex_capsule(s_collision_bsp_geometry const *source, long index,
	transform4x3f const *matrix, real height, real radius, long field_00,
	long field_04, s_line_list *list);
void collision_bsp_add_edge(s_collision_bsp_geometry const *source, long edge_index,
	transform4x3f const *matrix, real height, real radius,
	long object_index, long bsp_position, s_collision_shape_buffer *collection);

/* A surface of the BSP. In plane_index the bit 0x8000 tells that the surface faces against its plane. */
struct s_collision_bsp_surface_view
{
	short plane_index;
	short field_02;
	byte flags;
	byte breakable_index;
	short material_index;
};

// Written this way to match the original's code.
#pragma inline_depth(0)

// Adds one surface to the collection as a prism that rises by thickness from the surface's plane. matrix
// places the BSP in the world, or is null if it is there already. bsp_position is the packed key of the BSP
// in its collision model, or NONE. There is room for 8 vertices.
// @retail 0x245850
void collision_bsp_build_face_prism(long surface_index, s_collision_bsp_geometry const *source,
	transform4x3f const *matrix, real height, real thickness,
	long object_index, long bsp_position, s_collision_shape_buffer *collection)
{
	s_collision_bsp_surface_view const *surface = &(*(s_collision_bsp_surface_view const *const *)((byte const *)source + 0x2c))[surface_index];
	point3f points[8];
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
		plane.d = matrix->position.z * plane.k + matrix->position.y * plane.j + matrix->position.x * plane.i + matrix->scale * plane.d;
	}
	collision_add_polygon_prism(thickness, point_count, points, &plane, height, object_index, bsp_position, surface_index,
		surface->flags, surface->breakable_index, surface->material_index, collection);
}
#pragma inline_depth(255)

/* what a sphere touches in a BSP: the indices of the surfaces, edges and vertices */
struct s_collision_bsp_feature_hits
{
	long surface_count;
	long faces[256];
	long edge_count;
	long edge_indices[256];
	long vertex_count;
	long corners[256];
};

// Adds the shapes of every vertex, edge and surface that a sphere touches. height and thickness are the
// length and the radius of the upright capsule that is to be tested; the shapes grow by them, so that a test
// of the center of its lower end is enough. object_index and position (the packed key of the BSP in its
// collision model) are kept in each shape; both are NONE for the level.
// @retail 0x245aa0
void collision_bsp_expand_sphere_hits(s_collision_bsp_feature_hits const *hits, s_collision_bsp_geometry const *source,
	transform4x3f const *matrix, real height, real thickness,
	long object_index, long position, s_collision_shape_buffer *collection)
{
	for (long vertex_hit_index = 0; vertex_hit_index < hits->vertex_count; ++vertex_hit_index)
		collision_bsp_build_vertex_capsule(source, hits->corners[vertex_hit_index], matrix, height, thickness, object_index, position, (s_line_list *)collection);
	for (long edge_hit_index = 0; edge_hit_index < hits->edge_count; ++edge_hit_index)
		collision_bsp_add_edge(source, hits->edge_indices[edge_hit_index], matrix, height, thickness, object_index, position, collection);
	for (long surface_hit_index = 0; surface_hit_index < hits->surface_count; ++surface_hit_index)
		collision_bsp_build_face_prism(hits->faces[surface_hit_index], source, matrix, height, thickness, object_index, position, collection);
}
