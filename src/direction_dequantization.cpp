// @flags /O2 /Ob1 /arch:SSE /Gr
/* Turns the 17-bit index from direction_quantization.cpp back into a unit vector. The index selects
   an icosahedron face and a grid point in its plane. The packing rounds both coordinates down, which can put
   the point outside the triangle. */

#include "base_definitions.h"
#include "bitstream_vectors.h"
#include "vector_magnitudes.h"
#include "port_differences.h"

#define k_direction_coordinate_bits 6
#define k_direction_coordinate_mask 0x3f
#define k_direction_face_shift 12
#define k_direction_face_edge_length 2.f
#define k_direction_grid_max 63.f

// Takes a point from the coordinates of an icosahedron's face to space. out may be the point itself.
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

/* Unpacks a direction index into a unit vector and returns its length before normalization.
   The low bits give two coordinates on an icosahedron face. The remaining bits select the face.
   The caller must supply a face from 0 to 19. Only the PC version accepts any other face. It uses the last
   valid index instead. */
// @retail 0x24f6b0
real __fastcall direction_unpack_unit_vector(dword index, vector3f *direction)
{
	// The 17 bits can name 32 faces. On PC, invalid faces select the last grid point on face 19.
	PORT_SET_IF(index >> k_direction_face_shift >= k_direction_face_count, index,
		(k_direction_face_count << k_direction_face_shift) - 1);
	int signed_index = (int)index;
	long x_coordinate = signed_index & k_direction_coordinate_mask;
	long y_coordinate = (signed_index >> k_direction_coordinate_bits) & k_direction_coordinate_mask;
	direction->i = (k_direction_face_edge_length / k_direction_grid_max) * (real)x_coordinate;
	direction->j = (k_direction_face_edge_length / k_direction_grid_max) * (real)y_coordinate;
	direction->k = 0.f;
	direction_face_point(&g_icosahedron_face_frames_table[signed_index >> k_direction_face_shift], direction, direction);
	return vector3f_normalize_get_length(direction);
}
