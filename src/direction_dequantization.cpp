#include "base_definitions.h"
#include "bitstream_vectors.h"

// @flags /O2 /Ob1 /arch:SSE /Gr

PRIVATE __forceinline void direction_face_point(s_direction_face const *face, vector3f const *point, vector3f *out)
{
	real x = point->i;
	real y = point->j;
	real z = point->k;
	if (face->scale != 1.f)
	{
		x = face->scale * x;
		y = face->scale * y;
		z = face->scale * z;
	}
	out->i = face->axes[2].i * z + face->axes[1].i * y + face->axes[0].i * x + face->origin.i;
	out->j = face->axes[2].j * z + face->axes[1].j * y + face->axes[0].j * x + face->origin.j;
	out->k = face->axes[2].k * z + face->axes[1].k * y + face->axes[0].k * x + face->origin.k;
}

/* Expands a face index and two six-bit coordinates to a unit direction. */
// @retail 0x24f6b0
real __fastcall direction_unpack_unit_vector(dword index, vector3f *direction)
{
	int value = (int)index;
	long x_coordinate = value & 0x3f;
	long y_coordinate = (value >> 6) & 0x3f;
	direction->i = (2.f / 63.f) * (real)x_coordinate;
	direction->j = (2.f / 63.f) * (real)y_coordinate;
	direction->k = 0.f;
	direction_face_point(&g_icosahedron_face_frames_table[value >> 12], direction, direction);
	return vector3f_normalize_get_length(direction);
}
