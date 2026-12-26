// @flags /O2 /arch:SSE /Gr
/* Finds the face of an icosahedron that a unit vector points through.
   Direction packing uses the face index and the cosine of the angle to its normal. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "icosahedron_faces.h"

enum
{
	k_icosahedron_face_count = 20,
	k_icosahedron_octant_count = 8,
	k_icosahedron_octant_face_count = 4
};

#define k_octant_nonpositive_x_flag 1
#define k_octant_nonpositive_y_flag 2
#define k_octant_nonpositive_z_flag 4

/* The planes follow the same order as g_icosahedron_face_frames_table. */
plane3f g_icosahedron_face_planes_table[k_icosahedron_face_count] =
{
	{ 0.356822014f, 0.934171975f, 0.0f, 1.51152301f },
	{ -0.356822014f, 0.934171975f, 0.0f, 1.51152301f },
	{ 0.0f, 0.356822014f, 0.934171975f, 1.51152301f },
	{ 0.57735002f, 0.57735002f, 0.57735002f, 1.51152301f },
	{ -0.57735002f, 0.57735002f, 0.57735002f, 1.51152301f },
	{ 0.0f, 0.356822014f, -0.934171975f, 1.51152301f },
	{ 0.57735002f, 0.57735002f, -0.57735002f, 1.51152301f },
	{ -0.57735002f, 0.57735002f, -0.57735002f, 1.51152301f },
	{ 0.356822014f, -0.934171975f, 0.0f, 1.51152301f },
	{ -0.356822014f, -0.934171975f, 0.0f, 1.51152301f },
	{ 0.0f, -0.356822014f, 0.934171975f, 1.51152301f },
	{ 0.57735002f, -0.57735002f, 0.57735002f, 1.51152301f },
	{ -0.57735002f, -0.57735002f, 0.57735002f, 1.51152301f },
	{ 0.0f, -0.356822014f, -0.934171975f, 1.51152301f },
	{ 0.57735002f, -0.57735002f, -0.57735002f, 1.51152301f },
	{ -0.57735002f, -0.57735002f, -0.57735002f, 1.51152301f },
	{ 0.934171975f, 0.0f, 0.356822014f, 1.51152301f },
	{ 0.934171975f, 0.0f, -0.356822014f, 1.51152301f },
	{ -0.934171975f, 0.0f, 0.356822014f, 1.51152301f },
	{ -0.934171975f, 0.0f, -0.356822014f, 1.51152301f },
};

/* Four candidates suffice in each octant. Bits 0, 1 and 2 select the nonpositive
   side of x, y and z respectively, settling ties across octants on a coordinate plane. */
long g_icosahedron_octant_faces_table[k_icosahedron_octant_count][k_icosahedron_octant_face_count] =
{
	{ 0, 2, 3, 16 },
	{ 1, 2, 4, 18 },
	{ 8, 10, 11, 16 },
	{ 9, 10, 12, 18 },
	{ 0, 5, 6, 17 },
	{ 1, 5, 7, 19 },
	{ 8, 13, 14, 17 },
	{ 9, 13, 15, 19 },
};

/* Returns the face index and stores the cosine of the angle to its normal.
   On an edge or corner, the first face in the octant's list wins a tie. */
// @retail 0x2bb130
long icosahedron_nearest_face(vector3f const *direction, real *cosine)
{
	long octant = (direction->i > 0.0 ? 0 : k_octant_nonpositive_x_flag) |
		(direction->j > 0.0 ? 0 : k_octant_nonpositive_y_flag) |
		(direction->k > 0.0 ? 0 : k_octant_nonpositive_z_flag);
	real best = -1.0f;
	long result = NONE;

	for (long i = 0; i < k_icosahedron_octant_face_count; i++)
	{
		long face = g_icosahedron_octant_faces_table[octant][i];
		plane3f const *plane = &g_icosahedron_face_planes_table[face];
		real dot = direction->i * plane->i + plane->j * direction->j + plane->k * direction->k;

		// All face planes are equally far from the origin, so the largest dot gives the first intersection.
		if (dot > best)
		{
			best = dot;
			result = face;
		}
	}
	*cosine = best;
	return result;
}
