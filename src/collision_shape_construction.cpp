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
	long field_00;
	long field_04;
	long field_08;
	byte field_0c;
	byte field_0d;
	short field_0e;
	plane3f field_10;
	real field_20;
	short field_24;
	byte field_26;
	byte field_27;
	long field_28;
	point2f field_2c[8];
};

struct s_collision_shape_buffer
{
	short field_00;
	short field_02;
	short field_04;
	byte field_06[0x4c08 - 6];
	s_collision_face_prism field_4c08[256];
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
	if (collection->field_04 < 256)
	{
		s_collision_face_prism *prism = &collection->field_4c08[collection->field_04++];
		prism->field_00 = field_00;
		prism->field_04 = field_04;
		prism->field_08 = field_08;
		prism->field_0c = field_0c;
		prism->field_0d = field_0d;
		prism->field_0e = field_0e;
		prism->field_10 = *plane;
		prism->field_20 = thickness;
		prism->field_24 = vector3f_get_dominant_axis(&prism->field_10.n);
		prism->field_26 = prism->field_10.n.n[prism->field_24] > 0.f ? 1 : 0;
		prism->field_28 = count;
		for (short i = 0; i < prism->field_28; ++i)
		{
			collision_project_prism_vertex(&(*local_points)[i], prism->field_24, prism->field_26, &prism->field_2c[i]);
		}
		if (height > 0.f && plane->k < 0.f)
		{
			prism->field_10.d -= prism->field_10.k * height;
			if (prism->field_24 != 2)
			{
				short axis = g_projection_axis_order_table[prism->field_24 * 2 + prism->field_26][1] == 2;
				for (short i = 0; i < prism->field_28; ++i)
					((real *)&prism->field_2c[i])[axis] -= height;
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
	long field_00;
	long field_04;
	long field_08;
	byte field_0c;
	byte field_0d;
	short field_0e;
	point3f field_10;
	vector3f field_1c;
	real field_28;
};

PRIVATE __forceinline void collision_add_edge_prism(real thickness, short count, point3f const *points, real arg_0, real arg_1, real arg_2, real arg_3,
	real height, long field_00, long field_04, long field_08, byte field_0c,
	byte field_0d, short field_0e, s_collision_shape_buffer *collection)
{
	if (collection->field_04 < 256)
	{
		s_collision_face_prism *prism = &collection->field_4c08[collection->field_04++];
		prism->field_00 = field_00;
		prism->field_04 = field_04;
		prism->field_08 = field_08;
		prism->field_0c = field_0c;
		prism->field_0d = field_0d;
		prism->field_0e = field_0e;
		vector3f *normal = &prism->field_10.n;
		normal->i = arg_0;
		normal->j = arg_1;
		normal->k = arg_2;
		prism->field_10.d = arg_3;
		prism->field_20 = thickness;
		prism->field_24 = vector3f_get_dominant_axis(&prism->field_10.n);
		prism->field_26 = prism->field_10.n.n[prism->field_24] > 0.f ? 1 : 0;
		prism->field_28 = count;
		for (short i = 0; i < prism->field_28; ++i)
		{
			collision_project_prism_vertex(&points[i], prism->field_24, prism->field_26, &prism->field_2c[i]);
		}
		if (height > 0.f && arg_2 < 0.f)
		{
			prism->field_10.d -= prism->field_10.k * height;
			if (prism->field_24 != 2)
			{
				short axis = g_projection_axis_order_table[prism->field_24 * 2 + prism->field_26][1] == 2;
				for (short i = 0; i < prism->field_28; ++i)
					((real *)&prism->field_2c[i])[axis] -= height;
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
	if (arg_10->field_02 < 256)
	{
		s_collision_edge_cylinder *local_0 = &((s_collision_edge_cylinder *)((byte *)arg_10 + 0x2008))[arg_10->field_02++];
		local_0->field_00 = arg_4;
		local_0->field_04 = arg_5;
		local_0->field_08 = arg_6;
		local_0->field_0c = arg_7;
		local_0->field_0d = arg_8;
		local_0->field_0e = arg_9;
		local_0->field_10 = *arg_0;
		local_0->field_1c = *arg_1;
		local_0->field_28 = arg_3;
	}
	if (arg_2 > 0.f)
	{
		if (arg_10->field_02 < 256)
		{
			s_collision_edge_cylinder *local_0 = &((s_collision_edge_cylinder *)((byte *)arg_10 + 0x2008))[arg_10->field_02++];
			local_0->field_00 = arg_4;
			local_0->field_04 = arg_5;
			local_0->field_08 = arg_6;
			local_0->field_0c = arg_7;
			local_0->field_0d = arg_8;
			local_0->field_0e = arg_9;
			real_point3d_set(&local_0->field_10, arg_0->x, arg_0->y, arg_0->z - arg_2);
			local_0->field_1c = *arg_1;
			local_0->field_28 = arg_3;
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
	short field_00;
	short field_02;
	byte field_04;
	byte field_05;
	short field_06;
};

struct s_collision_bsp_edge
{
	word field_00;
	word field_02;
	byte field_04[4];
	short field_08;
	short field_0a;
};

struct s_collision_bsp_vertex
{
	point3f field_00;
	word field_0c;
	word field_0e;
};

struct s_collision_bsp_geometry
{
	byte field_00[0xc];
	plane3f *field_0c;
	byte field_10[0x1c];
	s_collision_bsp_face *field_2c;
	long field_30;
	s_collision_bsp_edge *field_34;
	long field_38;
	s_collision_bsp_vertex *field_3c;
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
	s_collision_bsp_vertex const *vertex = &source->field_3c[index];
	s_collision_bsp_edge const *surface = &source->field_34[vertex->field_0c];
	s_collision_bsp_face const *material = &source->field_2c[surface->field_08];
	point3f transformed;
	point3f const *point = matrix ?
		collision_transform_vertex(matrix, &vertex->field_00, &transformed) : &vertex->field_00;
	collision_add_vertical_capsule(height, radius, list, field_00, field_04, surface->field_08,
		material->field_04, material->field_05, point, material->field_06);
}

// Checks the planes on both sides of a BSP edge and adds the transformed edge if their angle permits it.
// @retail 0x245540
void collision_bsp_add_edge(s_collision_bsp_geometry const *arg_1, long arg_0,
	transform4x3f const *arg_2, real arg_3, real arg_4,
	long arg_5, long arg_6, s_collision_shape_buffer *arg_7)
{
	s_collision_bsp_edge const *local_0 = &arg_1->field_34[arg_0];
	s_collision_bsp_face const *materials = arg_1->field_2c;
	s_collision_bsp_face const *second_mat = &materials[local_0->field_0a];
	short second_material = second_mat->field_00;
	long local_1 = local_0->field_08;
	s_collision_bsp_face const *first_mat = &materials[local_1];
	short first_material = first_mat->field_00;
	if (first_material != second_material)
	{
		s_collision_bsp_vertex const *vertices = arg_1->field_3c;
		s_collision_bsp_vertex const *v0 = &vertices[local_0->field_00];
		point3f const *local_4 = &v0->field_00;
		point3f const *local_5 = &vertices[local_0->field_02].field_00;
		long local_2 = first_material;
		long idx0 = local_2 & 0x7fff;
		long local_3 = second_mat->field_00;
		long idx1 = local_3 & 0x7fff;
		plane3f const *local_7 = arg_1->field_0c;
		plane3f const *local_8 = &local_7[idx0];
		plane3f const *local_9 = &local_7[idx1];
		bool local_10 = ((dword)local_2 >> 15) & 1;
		bool local_11 = ((dword)local_3 >> 15) & 1;
		vector3f local_6;
		vector3d_from_points3d(&v0->field_00, local_5, &local_6);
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
			first_mat->field_04, first_mat->field_05,
			first_mat->field_06, arg_7);
	}
}
