// @flags /O2 /GL-
// The physics library converts a unit quaternion in x, y, z, w order to three padded rotation matrix columns.
#include "physlib_motion_base.h"
#include "float_rounding.h"

// Writes the rotation of the quaternion into the three columns of the matrix, with zero in the fourth lane of each.
// Volatile stores keep the matrix entries and padding in the order used by the original code.
// @retail 0x372500
void s_physlib_motion_rotation_matrix::physlib_rotation_from_quaternion(__m128 const *quaternion)
{
	volatile __m128 *output = column;
	float const *q = quaternion->m128_f32;
	float x2 = q[0] + q[0];
	float y2 = q[1] + q[1];
	float z2 = q[2] + q[2];
	// The original keeps the last two of these nine products on its float unit and stores the others.
	float xx = PORT_ROUNDED(x2 * q[0]);
	float xy = PORT_ROUNDED(y2 * q[0]);
	float xz = PORT_ROUNDED(z2 * q[0]);
	float yy = PORT_ROUNDED(y2 * q[1]);
	float yz = PORT_ROUNDED(z2 * q[1]);
	float zz = PORT_ROUNDED(z2 * q[2]);
	float wx = PORT_ROUNDED(x2 * q[3]);
	float wy = y2 * q[3];
	float wz = z2 * q[3];
	output[0].m128_f32[0] = 1.0f - (zz + yy);
	output[0].m128_f32[1] = xy + wz;
	output[0].m128_f32[2] = xz - wy;
	output[0].m128_f32[3] = 0.0f;
	output[1].m128_f32[0] = xy - wz;
	output[1].m128_f32[1] = 1.0f - (zz + xx);
	output[1].m128_f32[2] = wx + yz;
	output[1].m128_f32[3] = 0.0f;
	output[2].m128_f32[0] = wy + xz;
	output[2].m128_f32[1] = yz - wx;
	output[2].m128_f32[2] = 1.0f - (yy + xx);
	output[2].m128_f32[3] = 0.0f;
}
