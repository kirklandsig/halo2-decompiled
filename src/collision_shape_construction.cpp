#include "base_definitions.h"
#include "matrix_transform.h"
#include "normalize3d.h"
#include "real_math_types.h"
#include <math.h>
#include "vector_products.h"
#include "vector_magnitudes.h"

// @flags /O2 /arch:SSE /Gr

struct s_collision_face_prism
{
	long object_index;
	long field_04;
	long field_08;
	byte field_0c;
	byte field_0d;
	short field_0e;
	plane3f plane;
	real thickness;
	short dominant_axis;
	byte faces_positive_axis;
	byte field_27;
	long point_count;
	point2f projected_vertices[8];
};

struct s_collision_shape_buffer
{
	short field_00;
	short cylinder_count;
	short prism_count;
	byte field_06[0x4c08 - 6];
	s_collision_face_prism prisms[256];
};

short vector3f_get_dominant_axis(vector3f const *v);

PRIVATE inline void collision_project_prism_vertex(point3f const *point, short axis,
	byte side, point2f *out)
{
	real x = point->n[g_projection_axis_order_table[axis * 2 + side][0]];
	real y = point->n[g_projection_axis_order_table[axis * 2 + side][1]];
	out->x = x;
	out->y = y;
}

PRIVATE __forceinline void collision_store_projected_face(real thickness, short count, point3f const *points, plane3f const *plane,
	real height, long field_00, long field_04, long field_08, byte field_0c,
	byte field_0d, short field_0e, s_collision_shape_buffer *collection)
{
	point3f const *const *local_points = &points;
	if (collection->prism_count < 256)
	{
		s_collision_face_prism *prism = &collection->prisms[collection->prism_count++];
		prism->object_index = field_00;
		prism->field_04 = field_04;
		prism->field_08 = field_08;
		prism->field_0c = field_0c;
		prism->field_0d = field_0d;
		prism->field_0e = field_0e;
		prism->plane = *plane;
		prism->thickness = thickness;
		prism->dominant_axis = vector3f_get_dominant_axis(&prism->plane.n);
		prism->faces_positive_axis = prism->plane.n.n[prism->dominant_axis] > 0.f ? 1 : 0;
		prism->point_count = count;
		for (short i = 0; i < prism->point_count; ++i)
		{
			collision_project_prism_vertex(&(*local_points)[i], prism->dominant_axis, prism->faces_positive_axis, &prism->projected_vertices[i]);
		}
		if (height > 0.f && plane->k < 0.f)
		{
			prism->plane.d -= prism->plane.k * height;
			if (prism->dominant_axis != 2)
			{
				short axis = g_projection_axis_order_table[prism->dominant_axis * 2 + prism->faces_positive_axis][1] == 2;
				for (short i = 0; i < prism->point_count; ++i)
					((real *)&prism->projected_vertices[i])[axis] -= height;
			}
		}
	}
}

// Adds a polygon with its plane, thickness and surface properties to the collision collection.
// @retail 0x245270
void collision_add_polygon_prism(real thickness, short count, point3f const *points, plane3f const *plane,
	real height, long field_00, long field_04, long field_08, byte field_0c,
	byte field_0d, short field_0e, s_collision_shape_buffer *collection)
{
	collision_store_projected_face(thickness, count, points, plane, height, field_00, field_04,
		field_08, field_0c, field_0d, field_0e, collection);
}

struct s_collision_edge_cylinder
{
	long object_index;
	long field_04;
	long field_08;
	byte field_0c;
	byte field_0d;
	short field_0e;
	point3f origin;
	vector3f axis_vector;
	real radius;
};

PRIVATE __forceinline void collision_add_edge_prism(real thickness, short count, point3f const *points, real arg_0, real arg_1, real arg_2, real arg_3,
	real height, long field_00, long field_04, long field_08, byte field_0c,
	byte field_0d, short field_0e, s_collision_shape_buffer *collection)
{
	if (collection->prism_count < 256)
	{
		s_collision_face_prism *prism = &collection->prisms[collection->prism_count++];
		prism->object_index = field_00;
		prism->field_04 = field_04;
		prism->field_08 = field_08;
		prism->field_0c = field_0c;
		prism->field_0d = field_0d;
		prism->field_0e = field_0e;
		vector3f *normal = &prism->plane.n;
		normal->i = arg_0;
		normal->j = arg_1;
		normal->k = arg_2;
		prism->plane.d = arg_3;
		prism->thickness = thickness;
		prism->dominant_axis = vector3f_get_dominant_axis(&prism->plane.n);
		prism->faces_positive_axis = prism->plane.n.n[prism->dominant_axis] > 0.f ? 1 : 0;
		prism->point_count = count;
		for (short i = 0; i < prism->point_count; ++i)
		{
			collision_project_prism_vertex(&points[i], prism->dominant_axis, prism->faces_positive_axis, &prism->projected_vertices[i]);
		}
		if (height > 0.f && arg_2 < 0.f)
		{
			prism->plane.d -= prism->plane.k * height;
			if (prism->dominant_axis != 2)
			{
				short axis = g_projection_axis_order_table[prism->dominant_axis * 2 + prism->faces_positive_axis][1] == 2;
				for (short i = 0; i < prism->point_count; ++i)
					((real *)&prism->projected_vertices[i])[axis] -= height;
			}
		}
	}
}

/* the direction turned a quarter turn in the horizontal plane */
PRIVATE __forceinline void collision_edge_horizontal_normal(vector3f const *direction, vector2f *perpendicular)
{
	perpendicular->i = -direction->j;
	perpendicular->j = direction->i;
}

/* records an edge and, given a height, the edge lowered by it and a prism for each side of
   the strip between the two */
// @retail 0x244de0
void collision_add_extruded_edge(point3f const *arg_0, vector3f const *arg_1, real arg_2,
	real arg_3, long arg_4, long arg_5, long arg_6, byte arg_7,
	byte arg_8, short arg_9, s_collision_shape_buffer *arg_10)
{
	if (arg_10->cylinder_count < 256)
	{
		s_collision_edge_cylinder *local_0 = &((s_collision_edge_cylinder *)((byte *)arg_10 + 0x2008))[arg_10->cylinder_count++];
		local_0->object_index = arg_4;
		local_0->field_04 = arg_5;
		local_0->field_08 = arg_6;
		local_0->field_0c = arg_7;
		local_0->field_0d = arg_8;
		local_0->field_0e = arg_9;
		local_0->origin = *arg_0;
		local_0->axis_vector = *arg_1;
		local_0->radius = arg_3;
	}
	if (arg_2 > 0.f)
	{
		if (arg_10->cylinder_count < 256)
		{
			s_collision_edge_cylinder *local_0 = &((s_collision_edge_cylinder *)((byte *)arg_10 + 0x2008))[arg_10->cylinder_count++];
			local_0->object_index = arg_4;
			local_0->field_04 = arg_5;
			local_0->field_08 = arg_6;
			local_0->field_0c = arg_7;
			local_0->field_0d = arg_8;
			local_0->field_0e = arg_9;
			real_point3d_set(&local_0->origin, arg_0->x, arg_0->y, arg_0->z - arg_2);
			local_0->axis_vector = *arg_1;
			local_0->radius = arg_3;
		}
		vector2f local_1;
		collision_edge_horizontal_normal(arg_1, &local_1);
		if (normalize2d_fast(&local_1) != 0.f)
		{
			real local_4 = arg_0->y * local_1.j + arg_0->x * local_1.i;
			point3f local_5[4];
			local_5[0] = *arg_0;
			local_5[1].x = arg_0->x + arg_1->i;
			local_5[1].y = arg_0->y + arg_1->j;
			local_5[1].z = arg_0->z + arg_1->k;
			local_5[2] = local_5[1];
			local_5[2].z -= arg_2;
			local_5[3] = *arg_0;
			local_5[3].z -= arg_2;
			collision_add_edge_prism(arg_3, 4, local_5, local_1.i, local_1.j, 0.f, local_4, 0.f, arg_4, arg_5, arg_6, arg_7, arg_8, arg_9, arg_10);
			point3f local_6 = local_5[1];
			local_5[1] = local_5[3];
			local_5[3] = local_6;
			collision_add_edge_prism(arg_3, 4, local_5, 0.f - local_1.i, 0.f - local_1.j, 0.f, 0.f - local_4, 0.f, arg_4, arg_5, arg_6, arg_7, arg_8, arg_9, arg_10);
		}
	}
}

struct s_collision_bsp_face
{
	short plane_index;
	short field_02;
	byte flags;
	byte breakable_number;
	short material_index;
};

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

struct s_line_list;
void collision_add_vertical_capsule(real height, real radius, s_line_list *list, long a, long b, long c,
	byte d, byte e, point3f const *position, short f);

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

// Adds a sphere or vertical capsule at a transformed BSP vertex with material from an adjacent face.
// @retail 0x245400
void collision_bsp_build_vertex_capsule(s_collision_bsp_geometry const *source, long index,
	transform4x3f const *matrix, real height, real radius, long field_00,
	long field_04, s_line_list *list)
{
	s_collision_bsp_vertex const *vertex = &source->vertices[index];
	s_collision_bsp_edge const *surface = &source->edges[vertex->first_edge_index];
	s_collision_bsp_face const *material = &source->surfaces[surface->forward_surface_index];
	point3f transformed;
	point3f const *point = matrix ?
		collision_transform_vertex(matrix, &vertex->point, &transformed) : &vertex->point;
	collision_add_vertical_capsule(height, radius, list, field_00, field_04, surface->forward_surface_index,
		material->flags, material->breakable_number, point, material->material_index);
}

// Checks the planes on both sides of a BSP edge and adds the transformed edge if their angle permits it.
// @retail 0x245540
void collision_bsp_add_edge(s_collision_bsp_geometry const *arg_1, long arg_0,
	transform4x3f const *arg_2, real arg_3, real arg_4,
	long arg_5, long arg_6, s_collision_shape_buffer *arg_7)
{
	s_collision_bsp_edge const *local_0 = &arg_1->edges[arg_0];
	s_collision_bsp_face const *materials = arg_1->surfaces;
	s_collision_bsp_face const *second_mat = &materials[local_0->reverse_surface_index];
	short second_material = second_mat->plane_index;
	long local_1 = local_0->forward_surface_index;
	s_collision_bsp_face const *first_mat = &materials[local_1];
	short first_material = first_mat->plane_index;
	if (first_material != second_material)
	{
		s_collision_bsp_vertex const *vertices = arg_1->vertices;
		s_collision_bsp_vertex const *v0 = &vertices[local_0->tail_vertex_index];
		point3f const *local_4 = &v0->point;
		point3f const *local_5 = &vertices[local_0->head_vertex_index].point;
		long local_2 = first_material;
		long idx0 = local_2 & 0x7fff;
		long local_3 = second_mat->plane_index;
		long idx1 = local_3 & 0x7fff;
		plane3f const *local_7 = arg_1->planes;
		plane3f const *local_8 = &local_7[idx0];
		plane3f const *local_9 = &local_7[idx1];
		bool local_10 = ((dword)local_2 >> 15) & 1;
		bool local_11 = ((dword)local_3 >> 15) & 1;
		vector3f local_6;
		vector3d_from_points3d(&v0->point, local_5, &local_6);
		if (idx0 != idx1)
		{
			if (!((local_10 == local_11 && triple_product3f(&local_8->n, &local_9->n, &local_6) > -0.0001f) ||
			      (local_10 != local_11 && triple_product3f(&local_8->n, &local_9->n, &local_6) < 0.0001f)))
				return;
		}
		point3f local_14;
		if (arg_2)
		{
			real vx = local_6.i;
			real vy = local_6.j;
			real vz = local_6.k;
			if (arg_2->scale != 1.f)
			{
				vx = arg_2->scale * vx;
				vy = arg_2->scale * vy;
				vz = arg_2->scale * vz;
			}
			real ui = arg_2->up.i * vz;
			real li = arg_2->left.i * vy;
			real fi = arg_2->forward.i * vx;
			local_6.i = (fi + li) + ui;
			real uj = arg_2->up.j * vz;
			real lj = arg_2->left.j * vy;
			real fj = arg_2->forward.j * vx;
			local_6.j = (uj + fj) + lj;
			real uk = arg_2->up.k * vz;
			real lk = arg_2->left.k * vy;
			real fk = arg_2->forward.k * vx;
			local_6.k = (fk + lk) + uk;
			real px = local_4->x;
			real py = local_4->y;
			real pz = local_4->z;
			if (arg_2->scale != 1.f)
			{
				px = arg_2->scale * px;
				py = arg_2->scale * py;
				pz = arg_2->scale * pz;
			}
			real rx = arg_2->forward.i * px;
			rx += arg_2->up.i * pz;
			rx += arg_2->left.i * py;
			local_14.x = rx + arg_2->position.x;
			real ry = arg_2->forward.j * px;
			ry += arg_2->up.j * pz;
			ry += arg_2->left.j * py;
			local_14.y = ry + arg_2->position.y;
			real rz = arg_2->forward.k * px;
			rz += arg_2->up.k * pz;
			rz += arg_2->left.k * py;
			local_14.z = rz + arg_2->position.z;
			local_4 = &local_14;
		}
		collision_add_extruded_edge(local_4, &local_6, arg_3, arg_4, arg_5, arg_6, local_1,
			first_mat->flags, first_mat->breakable_number,
			first_mat->material_index, arg_7);
	}
}
