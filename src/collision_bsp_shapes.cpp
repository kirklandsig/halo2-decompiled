#include "base_definitions.h"
#include "real_math_types.h"

// @flags /O2 /arch:SSE /Gr /Ob1

struct s_bsp3d;
struct s_collision_bsp_geometry;
struct s_collision_shape_buffer;
struct s_line_list;
short collision_bsp_get_surface_vertices(s_bsp3d const *arg_0, long arg_1, point3f *arg_2);
plane3f *bsp3d_get_plane(s_bsp3d const *bsp, long plane_index, plane3f *plane);
void collision_add_polygon_prism(real thickness, short count, point3f const *points, plane3f const *plane,
	real height, long field_00, long field_04, long field_08, byte field_0c,
	byte field_0d, short field_0e, s_collision_shape_buffer *collection);
void collision_bsp_build_vertex_capsule(s_collision_bsp_geometry const *source, long index,
	transform4x3f const *matrix, real height, real radius, long field_00,
	long field_04, s_line_list *list);
void collision_bsp_add_edge(s_collision_bsp_geometry const *arg_1, long arg_0,
	transform4x3f const *arg_2, real arg_3, real arg_4,
	long arg_5, long arg_6, s_collision_shape_buffer *arg_7);

struct s_collision_bsp_surface_view
{
	short plane_index;
	short field_02;
	byte flags;
	byte breakable_index;
	short material_index;
};

#pragma inline_depth(0)
// Gathers a BSP surface polygon, transforms its vertices and plane if needed and adds it as a prism.
// @retail 0x245850
void collision_bsp_build_face_prism(long arg_0, s_collision_bsp_geometry const *arg_1,
	transform4x3f const *arg_2, real arg_3, real arg_4,
	long arg_5, long arg_6, s_collision_shape_buffer *arg_7)
{
	s_collision_bsp_surface_view const *local_0 = &(*(s_collision_bsp_surface_view const *const *)((byte const *)arg_1 + 0x2c))[arg_0];
	point3f local_1[8];
	short local_2 = collision_bsp_get_surface_vertices((s_bsp3d const *)arg_1, arg_0, local_1);
	plane3f local_3;
	bsp3d_get_plane((s_bsp3d const *)arg_1, local_0->plane_index, &local_3);
	if (arg_2)
	{
		for (short local_4 = 0; local_4 < local_2; ++local_4)
		{
			point3f const *point = &local_1[local_4];
			point3f *out = &local_1[local_4];
			real local_5 = point->x;
			real local_6 = point->y;
			real local_7 = point->z;
			if (arg_2->scale != 1.f)
			{
				local_5 = arg_2->scale * local_5;
				local_6 = arg_2->scale * local_6;
				local_7 = arg_2->scale * local_7;
			}
			out->x = arg_2->up.i * local_7 + arg_2->left.i * local_6 + local_5 * arg_2->forward.i + arg_2->position.x;
			out->y = arg_2->forward.j * local_5 + arg_2->up.j * local_7 + arg_2->left.j * local_6 + arg_2->position.y;
			out->z = arg_2->forward.k * local_5 + arg_2->up.k * local_7 + arg_2->left.k * local_6 + arg_2->position.z;
		}
		real local_5 = local_3.i;
		real local_6 = local_3.j;
		real local_7 = local_3.k;
		local_3.i = arg_2->forward.i * local_5;
		local_3.i += arg_2->up.i * local_7;
		local_3.i += arg_2->left.i * local_6;
		local_3.j = arg_2->forward.j * local_5;
		local_3.j += arg_2->up.j * local_7;
		local_3.j += arg_2->left.j * local_6;
		local_3.k = arg_2->left.k * local_6;
		local_3.k += arg_2->forward.k * local_5;
		local_3.k += arg_2->up.k * local_7;
		local_3.d = arg_2->position.z * local_3.k + arg_2->position.y * local_3.j + arg_2->position.x * local_3.i + arg_2->scale * local_3.d;
	}
	collision_add_polygon_prism(arg_4, local_2, local_1, &local_3, arg_3, arg_5, arg_6, arg_0,
		local_0->flags, local_0->breakable_index, local_0->material_index, arg_7);
}
#pragma inline_depth(255)

struct s_collision_bsp_feature_hits
{
	long surface_count;
	long faces[256];
	long edge_count;
	long edge_indices[256];
	long vertex_count;
	long corners[256];
};

// Adds shapes for every vertex, edge and surface in the BSP sphere test results.
// @retail 0x245aa0
void collision_bsp_expand_sphere_hits(s_collision_bsp_feature_hits const *arg_0, s_collision_bsp_geometry const *arg_1,
	transform4x3f const *arg_2, real arg_3, real arg_4,
	long arg_5, long arg_6, s_collision_shape_buffer *arg_7)
{
	for (long local_0 = 0; local_0 < arg_0->vertex_count; ++local_0)
		collision_bsp_build_vertex_capsule(arg_1, arg_0->corners[local_0], arg_2, arg_3, arg_4, arg_5, arg_6, (s_line_list *)arg_7);
	for (long local_1 = 0; local_1 < arg_0->edge_count; ++local_1)
		collision_bsp_add_edge(arg_1, arg_0->edge_indices[local_1], arg_2, arg_3, arg_4, arg_5, arg_6, arg_7);
	for (long local_2 = 0; local_2 < arg_0->surface_count; ++local_2)
		collision_bsp_build_face_prism(arg_0->faces[local_2], arg_1, arg_2, arg_3, arg_4, arg_5, arg_6, arg_7);
}
