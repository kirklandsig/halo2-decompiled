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

/* A surface as a slab that rises by thickness from its plane, with its polygon flattened onto two axes. The
   first fields, which all shapes share, tell what the shape comes from: the object, the packed key of the BSP
   in its collision model, the surface, the surface's flags, its breakable surface number and its material. */
struct s_collision_face_prism
{
	long object_index;
	long bsp_key;
	long surface_index;
	byte surface_flags;
	byte breakable_index;
	short material_index;
	plane3f plane;
	real thickness;
	short dominant_axis;
	byte faces_positive_axis;
	byte field_27;
	long point_count;
	point2f projected_vertices[8];
};

/* field_00 counts the spheres added by collision_add_vertical_capsule. The storage in field_06 holds
   256 spheres and, from offset 0x2008 of the collection, 256 cylinders. */
struct s_collision_shape_buffer
{
	short field_00;
	short cylinder_count;
	short prism_count;
	byte field_06[0x4c08 - 6];
	s_collision_face_prism prisms[256];
};

short vector3f_get_dominant_axis(vector3f const *v);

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
	real height, long field_00, long bsp_key, long surface_index, byte surface_flags,
	byte breakable_index, short material_index, s_collision_shape_buffer *collection)
{
	point3f const *const *local_points = &points;
	if (collection->prism_count < 256)
	{
		s_collision_face_prism *prism = &collection->prisms[collection->prism_count++];
		prism->object_index = field_00;
		prism->bsp_key = bsp_key;
		prism->surface_index = surface_index;
		prism->surface_flags = surface_flags;
		prism->breakable_index = breakable_index;
		prism->material_index = material_index;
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

// Adds a polygon to the collection as a prism. The fields 00 to 0e are the object, the packed key of the BSP,
// the surface, its flags, its breakable surface number and its material.
// @retail 0x245270
void collision_add_polygon_prism(real thickness, short count, point3f const *points, plane3f const *plane,
	real height, long field_00, long bsp_key, long surface_index, byte surface_flags,
	byte breakable_index, short material_index, s_collision_shape_buffer *collection)
{
	collision_store_projected_face(thickness, count, points, plane, height, field_00, bsp_key,
		surface_index, surface_flags, breakable_index, material_index, collection);
}

/* an edge as a cylinder: a start, the way to the end, and a radius */
struct s_collision_edge_cylinder
{
	long object_index;
	long bsp_key;
	long surface_index;
	byte surface_flags;
	byte breakable_index;
	short material_index;
	point3f origin;
	vector3f axis_vector;
	real radius;
};

/* The same as collision_store_projected_face, with the plane given as four numbers. */
PRIVATE __forceinline void collision_add_edge_prism(real thickness, short count, point3f const *points, real normal_i, real normal_j, real normal_k, real plane_distance,
	real height, long field_00, long bsp_key, long surface_index, byte surface_flags,
	byte breakable_index, short material_index, s_collision_shape_buffer *collection)
{
	if (collection->prism_count < 256)
	{
		s_collision_face_prism *prism = &collection->prisms[collection->prism_count++];
		prism->object_index = field_00;
		prism->bsp_key = bsp_key;
		prism->surface_index = surface_index;
		prism->surface_flags = surface_flags;
		prism->breakable_index = breakable_index;
		prism->material_index = material_index;
		vector3f *normal = &prism->plane.n;
		normal->i = normal_i;
		normal->j = normal_j;
		normal->k = normal_k;
		prism->plane.d = plane_distance;
		prism->thickness = thickness;
		prism->dominant_axis = vector3f_get_dominant_axis(&prism->plane.n);
		prism->faces_positive_axis = prism->plane.n.n[prism->dominant_axis] > 0.f ? 1 : 0;
		prism->point_count = count;
		for (short i = 0; i < prism->point_count; ++i)
		{
			collision_project_prism_vertex(&points[i], prism->dominant_axis, prism->faces_positive_axis, &prism->projected_vertices[i]);
		}
		if (height > 0.f && normal_k < 0.f)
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
	byte breakable_index, short material_index, s_collision_shape_buffer *collection)
{
	if (collection->cylinder_count < 256)
	{
		s_collision_edge_cylinder *cylinder = &((s_collision_edge_cylinder *)((byte *)collection + 0x2008))[collection->cylinder_count++];
		cylinder->object_index = owner_object_index;
		cylinder->bsp_key = bsp_position;
		cylinder->surface_index = surface_index;
		cylinder->surface_flags = surface_flags;
		cylinder->breakable_index = breakable_index;
		cylinder->material_index = material_index;
		cylinder->origin = *start;
		cylinder->axis_vector = *edge_vector;
		cylinder->radius = edge_radius;
	}
	if (height > 0.f)
	{
		if (collection->cylinder_count < 256)
		{
			s_collision_edge_cylinder *cylinder = &((s_collision_edge_cylinder *)((byte *)collection + 0x2008))[collection->cylinder_count++];
			cylinder->object_index = owner_object_index;
			cylinder->bsp_key = bsp_position;
			cylinder->surface_index = surface_index;
			cylinder->surface_flags = surface_flags;
			cylinder->breakable_index = breakable_index;
			cylinder->material_index = material_index;
			real_point3d_set(&cylinder->origin, start->x, start->y, start->z - height);
			cylinder->axis_vector = *edge_vector;
			cylinder->radius = edge_radius;
		}
		vector2f side_normal;
		collision_edge_horizontal_normal(edge_vector, &side_normal);
		if (normalize2d_fast(&side_normal) != 0.f)
		{
			real plane_distance = start->y * side_normal.j + start->x * side_normal.i;
			point3f corners[4];
			corners[0] = *start;
			corners[1].x = start->x + edge_vector->i;
			corners[1].y = start->y + edge_vector->j;
			corners[1].z = start->z + edge_vector->k;
			corners[2] = corners[1];
			corners[2].z -= height;
			corners[3] = *start;
			corners[3].z -= height;
			collision_add_edge_prism(edge_radius, 4, corners, side_normal.i, side_normal.j, 0.f, plane_distance, 0.f, owner_object_index, bsp_position, surface_index, surface_flags, breakable_index, material_index, collection);
			point3f swapped_corner = corners[1];
			corners[1] = corners[3];
			corners[3] = swapped_corner;
			collision_add_edge_prism(edge_radius, 4, corners, 0.f - side_normal.i, 0.f - side_normal.j, 0.f, 0.f - plane_distance, 0.f, owner_object_index, bsp_position, surface_index, surface_flags, breakable_index, material_index, collection);
		}
	}
}

/* A surface of the BSP. In plane_index the bit 0x8000 tells that the surface faces against its plane. */
struct s_collision_bsp_face
{
	short plane_index;
	short field_02;
	byte flags;
	byte breakable_number;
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

// Adds a vertex of the BSP as a sphere or, with a height, as an upright capsule that reaches down from it.
// matrix places the BSP in the world, or is null if it is there already. The surface properties are those of
// the first edge's forward surface. field_00 is the object and bsp_key the packed key of the BSP.
// @retail 0x245400
void collision_bsp_build_vertex_capsule(s_collision_bsp_geometry const *source, long index,
	transform4x3f const *matrix, real height, real radius, long field_00,
	long bsp_key, s_line_list *list)
{
	s_collision_bsp_vertex const *vertex = &source->vertices[index];
	s_collision_bsp_edge const *surface = &source->edges[vertex->first_edge_index];
	s_collision_bsp_face const *material = &source->surfaces[surface->forward_surface_index];
	point3f transformed;
	point3f const *point = matrix ?
		collision_transform_vertex(matrix, &vertex->point, &transformed) : &vertex->point;
	collision_add_vertical_capsule(height, radius, list, field_00, bsp_key, surface->forward_surface_index,
		material->flags, material->breakable_number, point, material->material_index);
}

// Skips edges between faces with identical oriented plane indices (first_material and second_material).
// For distinct planes, the triple product rejects concave corners with a tolerance of 0.0001.
// The edge uses the forward surface's properties and the same world transform as a vertex.
// @retail 0x245540
void collision_bsp_add_edge(s_collision_bsp_geometry const *source, long edge_index,
	transform4x3f const *matrix, real height, real radius,
	long object_index, long bsp_position, s_collision_shape_buffer *collection)
{
	s_collision_bsp_edge const *edge = &source->edges[edge_index];
	s_collision_bsp_face const *materials = source->surfaces;
	s_collision_bsp_face const *second_mat = &materials[edge->reverse_surface_index];
	short second_material = second_mat->plane_index;
	long first_surface_index = edge->forward_surface_index;
	s_collision_bsp_face const *first_mat = &materials[first_surface_index];
	short first_material = first_mat->plane_index;
	if (first_material != second_material)
	{
		s_collision_bsp_vertex const *vertices = source->vertices;
		s_collision_bsp_vertex const *tail_vertex = &vertices[edge->tail_vertex_index];
		point3f const *start = &tail_vertex->point;
		point3f const *end = &vertices[edge->head_vertex_index].point;
		long first_plane_reference = first_material;
		long idx0 = first_plane_reference & 0x7fff;
		long second_plane_reference = second_mat->plane_index;
		long idx1 = second_plane_reference & 0x7fff;
		plane3f const *plane_table = source->planes;
		plane3f const *first_plane = &plane_table[idx0];
		plane3f const *second_plane = &plane_table[idx1];
		bool first_is_flipped = ((dword)first_plane_reference >> 15) & 1;
		bool second_is_flipped = ((dword)second_plane_reference >> 15) & 1;
		vector3f edge_vector;
		vector3d_from_points3d(&tail_vertex->point, end, &edge_vector);
		if (idx0 != idx1)
		{
			if (!((first_is_flipped == second_is_flipped && triple_product3f(&first_plane->n, &second_plane->n, &edge_vector) > -0.0001f) ||
			      (first_is_flipped != second_is_flipped && triple_product3f(&first_plane->n, &second_plane->n, &edge_vector) < 0.0001f)))
				return;
		}
		point3f transformed_start;
		if (matrix)
		{
			real vx = edge_vector.i;
			real vy = edge_vector.j;
			real vz = edge_vector.k;
			if (matrix->scale != 1.f)
			{
				vx = matrix->scale * vx;
				vy = matrix->scale * vy;
				vz = matrix->scale * vz;
			}
			real ui = matrix->up.i * vz;
			real li = matrix->left.i * vy;
			real fi = matrix->forward.i * vx;
			edge_vector.i = (fi + li) + ui;
			real uj = matrix->up.j * vz;
			real lj = matrix->left.j * vy;
			real fj = matrix->forward.j * vx;
			edge_vector.j = (uj + fj) + lj;
			real uk = matrix->up.k * vz;
			real lk = matrix->left.k * vy;
			real fk = matrix->forward.k * vx;
			edge_vector.k = (fk + lk) + uk;
			real px = start->x;
			real py = start->y;
			real pz = start->z;
			if (matrix->scale != 1.f)
			{
				px = matrix->scale * px;
				py = matrix->scale * py;
				pz = matrix->scale * pz;
			}
			real rx = matrix->forward.i * px;
			rx += matrix->up.i * pz;
			rx += matrix->left.i * py;
			transformed_start.x = rx + matrix->position.x;
			real ry = matrix->forward.j * px;
			ry += matrix->up.j * pz;
			ry += matrix->left.j * py;
			transformed_start.y = ry + matrix->position.y;
			real rz = matrix->forward.k * px;
			rz += matrix->up.k * pz;
			rz += matrix->left.k * py;
			transformed_start.z = rz + matrix->position.z;
			start = &transformed_start;
		}
		collision_add_extruded_edge(start, &edge_vector, height, radius, object_index, bsp_position, first_surface_index,
			first_mat->flags, first_mat->breakable_number,
			first_mat->material_index, collection);
	}
}
