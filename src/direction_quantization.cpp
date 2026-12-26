// @flags /O2 /Ob1 /arch:SSE /Gr
/* Packs a unit vector into a 17 bit index: one of the 20 faces of an icosahedron and a point of a 64 by 64
   grid in its plane. src/direction_dequantization.cpp turns the index back into a vector. */

#include "base_definitions.h"
#include "bitstream_vectors.h"
#include "icosahedron_faces.h"

enum
{
	k_icosahedron_face_count = 20
};

#define k_direction_coordinate_bits 6
#define k_direction_coordinate_mask 0x3f
#define k_direction_grid_max 63.f
#define k_direction_face_inverse_edge_length 0.5f

/* The planes of the faces, in the order of g_icosahedron_face_frames_table. */
extern plane3f g_icosahedron_face_planes_table[k_icosahedron_face_count];

/* Measures the point from the face origin along two perpendicular axes in the face and its normal.
   A face of scale 0 gives zeros. */
PRIVATE __forceinline void direction_face_inverse(s_direction_face const *face, vector3f const *point, vector3f *out)
{
	if (face->scale != 0.f)
	{
		real x = point->i - face->origin.i;
		real y = point->j - face->origin.j;
		real z = point->k - face->origin.k;
		if (face->scale != 1.f)
		{
			real inverse = 1.f / face->scale;
			x = inverse * x;
			y = inverse * y;
			z = inverse * z;
		}
		out->i = face->axes[0].k * z + face->axes[0].j * y + face->axes[0].i * x;
		out->j = face->axes[1].k * z + face->axes[1].j * y + face->axes[1].i * x;
		out->k = face->axes[2].k * z + face->axes[2].j * y + face->axes[2].i * x;
	}
	else
	{
		out->i = 0.f;
		out->j = 0.f;
		out->k = 0.f;
	}
}

PRIVATE __forceinline void direction_scale(vector3f const *vector, real scale, vector3f *out)
{
	out->i = vector->i * scale;
	out->j = vector->j * scale;
	out->k = vector->k * scale;
}

/* Returns the index of a unit direction: the face in the bits from 12 up, then 6 bits for the second and
   6 bits for the first coordinate on it. The direction is stretched to meet the plane of the face, where
   the coordinates run from 0 to 2. Each is scaled to 0 to 63 and truncated to an integer. */
// @retail 0x24f590
long __fastcall direction_pack_unit_vector(vector3f const *direction)
{
	real cosine;
	long face_index = icosahedron_nearest_face(direction, &cosine);
	vector3f point;
	real scale = g_icosahedron_face_planes_table[face_index].d / cosine;
	direction_scale(direction, scale, &point);
	direction_face_inverse(&g_icosahedron_face_frames_table[face_index], &point, &point);
	direction_scale(&point, k_direction_face_inverse_edge_length, &point);
	return (((face_index << k_direction_coordinate_bits) |
		((long)(point.j * k_direction_grid_max) & k_direction_coordinate_mask)) << k_direction_coordinate_bits) |
		((long)(point.i * k_direction_grid_max) & k_direction_coordinate_mask);
}
