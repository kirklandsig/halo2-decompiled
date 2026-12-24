// @flags /O2 /Ob1 /arch:SSE /Gr
/* Packs a unit vector into a 17 bit index: one of the 20 faces of an icosahedron and a point of a 64 by 64
   grid on it. src/direction_dequantization.cpp turns the index back into a vector. */

#include "base_definitions.h"
#include "bitstream_vectors.h"

long icosahedron_nearest_face(vector3f const *direction, real *cosine);

/* The planes of the faces, in the order of g_icosahedron_face_frames_table. */
extern plane3f g_icosahedron_face_planes_table[20];

/* Turns a point into the coordinates of a face: along its two sides and its normal, from the corner at
   origin. A face of scale 0 gives zeros. */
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
   the coordinates run from 0 to 2. They are cut off to the grid and not rounded. */
// @retail 0x24f590
long __fastcall direction_pack_unit_vector(vector3f const *direction)
{
	real cosine;
	long index = icosahedron_nearest_face(direction, &cosine);
	vector3f point;
	real scale = g_icosahedron_face_planes_table[index].d / cosine;
	direction_scale(direction, scale, &point);
	direction_face_inverse(&g_icosahedron_face_frames_table[index], &point, &point);
	direction_scale(&point, 0.5f, &point);
	return (((index << 6) | ((long)(point.j * 63.f) & 0x3f)) << 6) |
		((long)(point.i * 63.f) & 0x3f);
}
