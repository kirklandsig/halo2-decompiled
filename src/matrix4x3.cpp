// @flags /O2 /Ob1 /Gr /arch:SSE
/* A transform places a local frame in the world with a uniform scale, three axes and a position.
   transform4x3f_apply_point shows how it works: it takes a local point into the world. Before it come the inverse
   and the functions that build a transform from axes, angles, a quaternion or a plane, after it the ways back into
   local coordinates. The game converts between axes and quaternions for animation and camera movement.
   The second half belongs to the renderer, which rotates the lighting stored in spherical harmonics.
   spherical_harmonics_rotate is its only entry. Products of transforms are in matrix_products.cpp. */

#include "scratch_pose.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "vector_products.h"
#include "normalize3d.h"
#include <math.h>
#include <string.h>
#include "matrix4x3.h"
#include "quaternion_and_segment_math.h"
#include "vector_angle_and_perpendicular.h"
#include "vector_magnitudes.h"
#include "character_physics_walking.h"
#include "matrix_products.h"
#include "vector_basis_and_quaternion.h"
#include "sound_level_constants.h"
#include "estimate_instructions.h"

enum
{
	k_matrix3x3_diagonal_stride = k_matrix3x3_axis_count + 1,
	k_sh_band1_count = 3,
	k_sh_band2_count = 5,
	k_sh_band3_count = 7,
	k_sh_max_band_matrix_size = k_sh_band3_count * k_sh_band3_count,
	k_sh_order_band1 = 2,
	k_sh_order_band2 = 3
};

#define k_quaternion_norm_squared_epsilon 0.0001f
#define k_real_sign_bit_mask 0x80000000
#define k_sh_band1_offset 1
#define k_sh_band2_offset 4
#define k_sh_band3_offset 9

// Inverts a transform with perpendicular unit axes. The result can replace the input. Zero scale gives all zeros.
// @retail 0x141590
void matrix4x3_invert(
	transform4x3f const *in,
	transform4x3f *out)
{
	if (in->scale != 0.f)
	{
		real z, y, x;
		real swap_value;
		x = 0.f - in->position.x;
		y = 0.f - in->position.y;
		z = 0.f - in->position.z;
		if (in->scale != 1.f)
		{
			// All three coordinates use the same single-precision reciprocal to match the original's code.
			real const &inverse = 1.f / in->scale;
			out->scale = inverse;
			x = (real)(x * inverse);
			y = (real)(y * inverse);
			z = (real)(z * inverse);
		}
		else
		{
			out->scale = 1.f;
		}

		// Transpose the axes before turning the translation back into local space.
		out->forward.i = in->forward.i;
		out->left.j = in->left.j;
		out->up.k = in->up.k;
		swap_value = in->left.i;
		out->left.i = in->forward.j;
		out->forward.j = swap_value;
		swap_value = in->up.i;
		out->up.i = in->forward.k;
		out->forward.k = swap_value;
		swap_value = in->up.j;
		out->up.j = in->left.k;
		out->left.k = swap_value;
		out->position.x = out->up.i * z + out->forward.i * x + out->left.i * y;
		out->position.y = out->forward.j * x + out->up.j * z + out->left.j * y;
		out->position.z = out->forward.k * x + out->up.k * z + out->left.k * y;
	}
	else
	{
		memset(out, 0, sizeof(transform4x3f));
	}
}

// Builds a translation transform with unit scale and identity axes.
// @retail 0x1416c0
void matrix4x3_from_position(
	point3f const *position,
	transform4x3f *out)
{
	out->scale = 1.f;
	out->forward.i = 1.f;
	out->forward.j = 0.f;
	out->forward.k = 0.f;
	out->left.i = 0.f;
	out->left.j = 1.f;
	out->left.k = 0.f;
	out->up.i = 0.f;
	out->up.j = 0.f;
	out->up.k = 1.f;
	out->position = *position;
}

// Builds a frame at the origin with unit scale. The caller supplies perpendicular unit vectors.
// The cross product of up and forward gives left.
// @retail 0x141710
void matrix4x3_from_forward_and_up(
	transform4x3f *out,
	vector3f const *forward,
	vector3f const *up)
{
	out->scale = 1.f;
	out->forward = *forward;
	vector3f left;
	left.k = forward->j * up->i;
	left.k -= forward->i * up->j;
	left.j = up->k * forward->i - forward->k * up->i;
	left.i = forward->k * up->j;
	left.i -= up->k * forward->j;
	out->left.k = left.k;
	out->left.j = left.j;
	out->left.i = left.i;
	out->up = *up;
	real_point3d_set(&out->position, 0.f, 0.f, 0.f);
}

bool vector3f_axes_are_orthonormal(vector3f const *forward, vector3f const *left, vector3f const *up);

// Points to the quaternion of no rotation. The pointer type lacks const, but its users only read through it.
quaternionf *g_real_math_identity_quaternion = (quaternionf *)&g_real_math_identity_orientation.rotation;

/* Rotates a vector by a unit quaternion. This is the vector form of quaternion_rotate_point.
   The order of the products matches the original's code. */
static inline void quaternion_transform_vector(
	quaternionf const *quaternion,
	vector3f const *vector,
	vector3f *out)
{
	real w_squared = quaternion->w * quaternion->w;
	real vector_scale = w_squared * 2.f - 1.f;
	real dot_twice = (quaternion->j * vector->j + vector->i * quaternion->i + vector->k * quaternion->k) * 2.f;
	real w_twice = quaternion->w * 2.f;
	real cross_i = quaternion->j * vector->k - vector->j * quaternion->k;
	real cross_j = vector->i * quaternion->k - quaternion->i * vector->k;
	real cross_k = quaternion->i * vector->j - quaternion->j * vector->i;

	out->i = cross_i * w_twice + vector->i * vector_scale + quaternion->i * dot_twice;
	out->j = quaternion->j * dot_twice + cross_j * w_twice + vector_scale * vector->j;
	out->k = vector->k * vector_scale + cross_k * w_twice + dot_twice * quaternion->k;
}

/* Builds a rotation that turns one unit direction toward another. For opposite directions the half turn
   can miss the target because the perpendicular axis need not have unit length. */
// @retail 0x1417b0
void matrix4x3_rotation_between_vectors(
	transform4x3f *matrix,
	vector3f const *source_direction,
	vector3f const *target_direction)
{
	quaternionf rotation;
	real dot = dot3f(source_direction, target_direction);
	real cosine = dot;

	if (dot < -1.f)
	{
		cosine = -1.f;
	}
	else if (dot > 1.f)
	{
		cosine = 1.f;
	}

	// The quaternion uses half the angle between the two directions.
	real cosine_half = (real)sqrt((cosine + 1.f) * 0.5f);
	real sine_half = (real)sqrt((1.f - cosine) * 0.5f);
	real sine = sine_half * cosine_half * 2.f;

	// The casts give the quaternion's vector part (quaternionf::vector), which comes first in it. They stand in
	// place of the member because this form matches the original's code.
	if (sine != 0.f)
	{
		cross3f_staged(source_direction, target_direction, (vector3f *)&rotation);
		real scale = sine_half / sine;
		vector3f_scale((vector3f *)&rotation, scale, (vector3f *)&rotation);
		rotation.w = cosine_half;
	}
	else if (cosine < 0.f)
	{
		vector3f_get_any_perpendicular(source_direction, (vector3f *)&rotation);
		rotation.w = 0.f;
	}
	else
	{
		rotation = *g_real_math_identity_quaternion;
	}

	// Rotate the identity axes and correct deviations from orthonormality outside tolerance.
	*matrix = *g_real_math_identity_matrix4x3;
	quaternion_transform_vector(&rotation, &matrix->forward, &matrix->forward);
	quaternion_transform_vector(&rotation, &matrix->up, &matrix->up);
	quaternion_transform_vector(&rotation, &matrix->left, &matrix->left);
	if (!vector3f_axes_are_orthonormal(&matrix->forward, &matrix->left, &matrix->up))
	{
		vector3f_normalize_get_length(&matrix->up);
		cross3f_staged(&matrix->up, &matrix->forward, &matrix->left);
		vector3f_normalize_get_length(&matrix->left);
		cross3f_staged(&matrix->left, &matrix->up, &matrix->forward);
	}
}

// Builds a rotation from yaw, pitch and roll in radians, applied in that order about the fixed axes
// Z, negative Y and X.
// Because roll comes last, it can change forward too, unlike in matrix3x3_from_euler_angles.
// @retail 0x141ce0
void matrix4x3_from_euler_angles(
	real yaw,
	real pitch,
	real roll,
	transform4x3f *out)
{
	point2f roll_cos_sin;
	real cos_pitch, sin_pitch, cos_yaw, sin_yaw, sin_pitch_sin_roll, sin_pitch_cos_roll;
	roll_cos_sin.x = (real)cos(roll);
	roll_cos_sin.y = (real)sin(roll);
	cos_pitch = (real)cos(pitch);
	sin_pitch = (real)sin(pitch);
	cos_yaw = (real)cos(yaw);
	sin_yaw = (real)sin(yaw);
	sin_pitch_cos_roll = sin_pitch * roll_cos_sin.x;
	sin_pitch_sin_roll = sin_pitch * roll_cos_sin.y;
	out->scale = 1.f;
	out->forward.j = sin_yaw * roll_cos_sin.x - sin_pitch_sin_roll * cos_yaw;
	out->forward.i = cos_yaw * cos_pitch;
	out->forward.k = sin_pitch_cos_roll * cos_yaw + sin_yaw * roll_cos_sin.y;
	out->left.i = 0.f - sin_yaw * cos_pitch;
	out->left.j = sin_pitch_sin_roll * sin_yaw + cos_yaw * roll_cos_sin.x;
	out->left.k = cos_yaw * roll_cos_sin.y - sin_pitch_cos_roll * sin_yaw;
	out->up.i = 0.f - sin_pitch;
	out->up.j = 0.f - cos_pitch * roll_cos_sin.y;
	out->up.k = cos_pitch * roll_cos_sin.x;
	out->position.x = 0.f;
	out->position.y = 0.f;
	out->position.z = 0.f;
}

// Converts a quaternion to a rotation matrix. The quaternion need not have unit length.
// A squared length of 0.0001 or less gives the identity.
// @retail 0x141e10
matrix3x3 *matrix3x3_from_quaternion(
	matrix3x3 *out,
	quaternionf const *quaternion)
{
	real norm_squared = quaternion->i * quaternion->i + quaternion->j * quaternion->j +
		quaternion->k * quaternion->k + quaternion->w * quaternion->w;
	real scale = norm_squared > k_quaternion_norm_squared_epsilon ? 2.f / norm_squared : 0.f;
	real xs = quaternion->i * scale;
	real ys = quaternion->j * scale;
	real zs = quaternion->k * scale;
	real wx = quaternion->w * xs;
	real wy = quaternion->w * ys;
	real wz = quaternion->w * zs;
	real xx = quaternion->i * xs;
	real xy = quaternion->i * ys;
	real xz = quaternion->i * zs;
	real yy = quaternion->j * ys;
	real yz = quaternion->j * zs;
	real zz = quaternion->k * zs;
	out->forward.i = 1.f - (yy + zz);
	out->left.i = xy - wz;
	out->up.i = xz + wy;
	out->forward.j = xy + wz;
	out->left.j = 1.f - (xx + zz);
	out->up.j = yz - wx;
	out->forward.k = xz - wy;
	out->left.k = yz + wx;
	out->up.k = 1.f - (xx + yy);
	return out;
}

// Converts a rotation matrix to a quaternion. Two opposite quaternions give the same rotation.
// This conversion chooses the one whose w is not negative.
// @retail 0x141f60
quaternionf *quaternion_from_matrix3x3(
	matrix3x3 const *matrix,
	quaternionf *out)
{
	// Read the nine components as three consecutive axes, forward, left and up.
	// Each axis has three components, so the diagonal entries are four components apart.
	real const *elements = (real const *)matrix;
	real trace = matrix->left.j + matrix->forward.i + matrix->up.k;
	if (trace > 0.f)
	{
		real root = (real)(sqrt(trace + 1.f) * 0.5f);
		real inverse = 0.25f / root;
		out->w = root;
		out->i = (matrix->left.k - matrix->up.j) * inverse;
		out->j = (matrix->up.i - matrix->forward.k) * inverse;
		out->k = (matrix->forward.j - matrix->left.i) * inverse;
	}
	else
	{
		// Near a half turn, use the largest diagonal entry to avoid dividing by a small w.
		long major_axis = _matrix_axis_forward, next_axis, third_axis;
		real root, inverse;
		if (matrix->left.j > matrix->forward.i)
		{
			major_axis = _matrix_axis_left;
		}
		if (matrix->up.k > elements[major_axis * (long)k_matrix3x3_diagonal_stride])
		{
			major_axis = _matrix_axis_up;
		}
		next_axis = (major_axis + 1) % (long)k_matrix3x3_axis_count;
		third_axis = (major_axis + 2) % (long)k_matrix3x3_axis_count;
		root = (real)(sqrt(elements[major_axis * (long)k_matrix3x3_diagonal_stride] -
			elements[next_axis * (long)k_matrix3x3_diagonal_stride] -
			elements[third_axis * (long)k_matrix3x3_diagonal_stride] + 1.f) * 0.5f);
		inverse = 0.25f / root;
		out->n[major_axis] = root;
		out->w = (elements[next_axis * (long)k_matrix3x3_axis_count + third_axis] -
			elements[third_axis * (long)k_matrix3x3_axis_count + next_axis]) * inverse;
		out->n[next_axis] = (elements[major_axis * (long)k_matrix3x3_axis_count + next_axis] +
			elements[next_axis * (long)k_matrix3x3_axis_count + major_axis]) * inverse;
		out->n[third_axis] = (elements[major_axis * (long)k_matrix3x3_axis_count + third_axis] +
			elements[third_axis * (long)k_matrix3x3_axis_count + major_axis]) * inverse;
	}
	if (out->w < 0.f)
	{
		out->w = 0.f - out->w;
		out->i = 0.f - out->i;
		out->j = 0.f - out->j;
		out->k = 0.f - out->k;
	}
	return out;
}

// Places a frame with unit scale at a position. The caller supplies perpendicular unit vectors.
// Up crossed with forward gives left. The position is cleared before the copy to match the original's
// code, here and in the next function.
// @retail 0x1420f0
void matrix4x3_from_position_and_axes(
	transform4x3f *out,
	point3f const *position,
	vector3f const *forward,
	vector3f const *up)
{
	out->scale = 1.f;
	out->forward = *forward;
	vector3f left;
	left.k = forward->j * up->i;
	left.k -= forward->i * up->j;
	left.j = up->k * forward->i - forward->k * up->i;
	left.i = forward->k * up->j;
	left.i -= up->k * forward->j;
	out->left.k = left.k;
	out->left.j = left.j;
	out->left.i = left.i;
	out->up = *up;
	real_point3d_set(&out->position, 0.f, 0.f, 0.f);
	out->position = *position;
}

// Places the rotation of a quaternion at a position with unit scale.
// @retail 0x1421b0
void matrix4x3_from_position_and_quaternion(
	transform4x3f *out,
	point3f const *position,
	quaternionf const *rotation)
{
	matrix3x3_from_quaternion(&out->rotation, rotation);
	out->position.x = 0.f;
	out->position.y = 0.f;
	out->position.z = 0.f;
	out->scale = 1.f;
	out->position = *position;
}

static real const g_matrix4x3_quaternion_norm_squared_epsilon = k_quaternion_norm_squared_epsilon;
__declspec(align(16)) static const unsigned long g_matrix4x3_quaternion_sign_mask[] =
{
	k_real_sign_bit_mask, 0, 0, k_real_sign_bit_mask
};

// Expands the pose of an animation node into a transform. Animation stores each node's rotation as a quaternion,
// which becomes three axes here. The position and scale carry over unchanged.
// @retail 0x1421f0
void __stdcall matrix4x3_from_rigid_transform(
	transform4x3f *out,
	rigid_transform_scaled const *orientation)
{
	static real epsilon = g_matrix4x3_quaternion_norm_squared_epsilon;
	__asm
	{
		mov eax, orientation
		mov ecx, out
		/* Load the quaternion in i, j, k, w order and compute its squared length.
		   A shuffle control of 0 copies the lowest component into all four slots.
		   A control of 0x55 copies the second component into all four slots. */
		movlps xmm0, qword ptr [eax]
		movhps xmm0, qword ptr [eax + 8]
		movaps xmm7, xmm0
		mulps xmm0, xmm7
		movhlps xmm1, xmm0
		addps xmm0, xmm1
		movaps xmm1, xmm0
		shufps xmm1, xmm1, 0x55
		addss xmm0, xmm1
		comiss xmm0, epsilon
		ja big
		/* Fall back to the identity 3x3 rotation for a near-zero quaternion.
		   Forward starts at 4, left at 0x10 and up at 0x1c in the transform.
		   The register holds 1, 0, 0, 0. Two copies and a final 1 fill the nine components. */
		movss xmm0, g_math_real_one
		movlps qword ptr [ecx + 4], xmm0
		movhps qword ptr [ecx + 0xc], xmm0
		movlps qword ptr [ecx + 0x14], xmm0
		movhps qword ptr [ecx + 0x1c], xmm0
		movss dword ptr [ecx + 0x24], xmm0
		jmp done
	big:
		ESTIMATE_INVERSE_XMM1_XMM0
		/* Refine the reciprocal with one Newton-Raphson step and double it to 2 / norm_squared. */
		mulss xmm0, xmm1
		mulss xmm0, xmm1
		addss xmm1, xmm1
		subss xmm1, xmm0
		addss xmm1, xmm1
		shufps xmm1, xmm1, 0
		mulps xmm7, xmm1
		/* Compute the scaled quaternion products for the rotation matrix entries. */
		movss xmm4, dword ptr [eax]
		shufps xmm4, xmm4, 0
		mulps xmm4, xmm7
		movss xmm5, dword ptr [eax + 0xc]
		shufps xmm5, xmm5, 0
		mulps xmm5, xmm7
		movss xmm6, dword ptr [eax + 4]
		shufps xmm6, xmm6, 0
		mulps xmm6, xmm7
		movhlps xmm7, xmm7
		mulss xmm7, dword ptr [eax + 8]
		/* Combine the off-diagonal products. From low to high, 0x99 selects xy, xz, xy, xz
		   and 0x66 selects wz, wy, wz, wy. The mask negates the first and last slots
		   of the second group. The sums are xy - wz, xz + wy, xy + wz and xz - wy.
		   The last store here also puts xy - wz into left.k at 0x18. The store of yz + wx below replaces it. */
		movaps xmm0, xmm4
		shufps xmm0, xmm0, 0x99
		movaps xmm1, xmm5
		shufps xmm1, xmm1, 0x66
		xorps xmm1, xmmword ptr g_matrix4x3_quaternion_sign_mask
		addps xmm0, xmm1
		movhps qword ptr [ecx + 8], xmm0
		movss dword ptr [ecx + 0x10], xmm0
		movlps qword ptr [ecx + 0x18], xmm0
		/* Store the diagonal entries and the remaining yz +/- wx entries. */
		movhlps xmm2, xmm6
		shufps xmm6, xmm6, 0x55
		movss xmm0, g_math_real_one
		subss xmm0, xmm7
		movss xmm1, xmm0
		subss xmm0, xmm6
		movss dword ptr [ecx + 4], xmm0
		subss xmm1, xmm4
		movss dword ptr [ecx + 0x14], xmm1
		movss xmm3, g_math_real_one
		subss xmm3, xmm4
		subss xmm3, xmm6
		movss dword ptr [ecx + 0x24], xmm3
		movss xmm7, xmm2
		subss xmm7, xmm5
		movss dword ptr [ecx + 0x20], xmm7
		addss xmm2, xmm5
		movss dword ptr [ecx + 0x18], xmm2
	done:
		/* Copy the scale from offset 0x1c in the orientation to offset 0 in the transform.
		   The three position coordinates start at 0x10 in the orientation and 0x28 in the transform. */
		movss xmm0, dword ptr [eax + 0x1c]
		movss dword ptr [ecx], xmm0
		movlps xmm0, qword ptr [eax + 0x10]
		movlps qword ptr [ecx + 0x28], xmm0
		movss xmm0, dword ptr [eax + 0x18]
		movss dword ptr [ecx + 0x30], xmm0
	}
}

// Turns a transform into the pose of an animation node: the axes become a quaternion, and the position and scale
// carry over unchanged.
// @retail 0x142360
void orientation_from_matrix4x3(
	transform4x3f const *matrix,
	rigid_transform_scaled *out)
{
	quaternion_from_matrix3x3(&matrix->rotation, &out->rotation);
	out->position = matrix->position;
	out->scale = matrix->scale;
}

// Writes a frame with unit scale from its position, forward and up.
// This form for planes computes all three components of the cross product of up and forward
// before storing any of them in left. It clears the position before copying it.
static __forceinline void matrix4x3_basis_store(
	transform4x3f *out, point3f const *position, vector3f const *forward, vector3f const *up)
{
	out->scale = 1.f;
	out->forward = *forward;
	cross3f_staged(up, forward, &out->left);
	out->up = *up;
	real_point3d_set(&out->position, 0.f, 0.f, 0.f);
	out->position = *position;
}

// Builds the frame of matrix4x3_on_plane. Its forward axis is any direction within the plane.
static __forceinline void matrix4x3_get_frame(plane3f const *plane, transform4x3f *out)
{
	vector3f forward;
	point3f position;
	vector3f_get_any_perpendicular(&plane->n, &forward);
	normalize3d(&forward);
	position.x = plane->d * plane->n.i;
	position.y = plane->n.j * plane->d;
	position.z = plane->n.k * plane->d;
	matrix4x3_basis_store(out, &position, &forward, &plane->n);
}

// Builds a frame on a plane with its up axis along the normal. The caller must supply a unit normal.
// Forward is any direction within the plane. The frame's origin is the point on the plane nearest the world origin.
// @retail 0x142390
void matrix4x3_on_plane(
	plane3f const *plane,
	transform4x3f *out)
{
	matrix4x3_get_frame(plane, out);
}

// Computes the shortest rotation from the first frame to the second. The result points along
// the rotation axis and its length is the angle in radians, at most half a turn.
// Very small rotations give a zero vector.
// @retail 0x1424f0
vector3f *matrix4x3_rotation_between(
	transform4x3f const *from,
	transform4x3f const *to,
	vector3f *out)
{
	transform4x3f inverse;
	transform4x3f relative;
	quaternionf rotation;
	real angle;

	matrix4x3_invert(from, &inverse);
	matrix4x3_concatenate(to, &inverse, &relative);
	quaternion_from_matrix3x3(&relative.rotation, &rotation);
	quaternion_get_angle_and_axis(&rotation, &angle, out);
	out->i *= angle;
	out->j *= angle;
	out->k *= angle;
	return out;
}

// Takes a local point into the world: the point is scaled, turned onto the three axes and moved by the position.
// The result can replace the input.
// @retail 0x142570
point3f *transform4x3f_apply_point(
	transform4x3f const *matrix,
	point3f const *point,
	point3f *out)
{
	/* Taking the address keeps the matrix argument on the stack to match the original's code. */
	transform4x3f const *const *matrix_reference = &matrix;
	real x = point->x;
	real y = point->y;
	real z = point->z;
	if ((*matrix_reference)->scale != 1.f)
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

// Takes a local displacement into the world. It takes the scale and rotation only. The result may replace the input.
// @retail 0x142640
vector3f *matrix4x3_turn_and_scale_vector(
	transform4x3f const *matrix,
	vector3f const *vector,
	vector3f *out)
{
	real x = vector->i;
	real y = vector->j;
	real z = vector->k;
	if (matrix->scale != 1.f)
	{
		x = matrix->scale * x;
		y = matrix->scale * y;
		z = matrix->scale * z;
	}
	out->i = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x;
	out->j = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x;
	out->k = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x;
	return out;
}

// Takes a world point into the local frame. Zero scale maps every point to the local origin.
// @retail 0x142700
point3f *matrix4x3_unapply_point(
	transform4x3f const *matrix,
	point3f const *point,
	point3f *out)
{
	if (matrix->scale != 0.f)
	{
		real x = point->x - matrix->position.x;
		real y = point->y - matrix->position.y;
		real z = point->z - matrix->position.z;
		if (matrix->scale != 1.f)
		{
			real inverse = 1.f / matrix->scale;
			x = inverse * x;
			y = inverse * y;
			z = inverse * z;
		}
		out->x = matrix->forward.k * z + matrix->forward.j * y + matrix->forward.i * x;
		out->y = matrix->left.k * z + matrix->left.j * y + matrix->left.i * x;
		out->z = matrix->up.k * z + matrix->up.j * y + matrix->up.i * x;
	}
	else
	{
		out->x = 0.f;
		out->y = 0.f;
		out->z = 0.f;
	}
	return out;
}

// Takes a world displacement into the local frame. The caller must supply a nonzero scale.
// @retail 0x1427f0
vector3f *matrix4x3_unapply_vector(
	transform4x3f const *matrix,
	vector3f const *vector,
	vector3f *out)
{
	real x = vector->i;
	real y = vector->j;
	real z = vector->k;
	if (matrix->scale != 1.f)
	{
		real inverse = 1.f / matrix->scale;
		x = inverse * x;
		y = inverse * y;
		z = inverse * z;
	}
	out->i = matrix->forward.k * z + matrix->forward.j * y + matrix->forward.i * x;
	out->j = matrix->left.k * z + matrix->left.j * y + matrix->left.i * x;
	out->k = matrix->up.k * z + matrix->up.j * y + matrix->up.i * x;
	return out;
}

// vector3f_is_unit_length returns true if the squared length differs from 1 by less than 0.001.
// real_is_nearly_equal returns true if the two values differ by less than 0.001.
// Both reject nonfinite differences. They are defined in real_math_validity.cpp.
// These declarations let the original compiler inline the first but keep the second out of line.
inline bool vector3f_is_unit_length(vector3f const *vector);
__declspec(noinline) bool real_is_nearly_equal(real first, real second);

// The next two helpers return the dot product of two axes for the perpendicularity test.
// They use temporary variables and sum in x, z, y or x, y, z order to match the original's code.
// basis_dot_xzy_vertical gives the same sum as basis_dot_xzy in vector_products.h. It only forms the z product
// in a variable of its own.
static __forceinline real basis_dot_xzy_vertical(vector3f const *first, vector3f const *second)
{
	real result = first->i * second->i;
	real vertical = second->k;
	vertical *= first->k;
	result += vertical;
	real side = first->j;
	side *= second->j;
	result += side;
	return result;
}

static __forceinline real basis_dot_xyz(vector3f const *first, vector3f const *second)
{
	real result = first->i * second->i;
	real side = first->j;
	side *= second->j;
	result += side;
	result += first->k * second->k;
	return result;
}

// Tells whether three axes are perpendicular unit vectors within tolerance. Either handedness passes.
// @retail 0x143120
bool vector3f_axes_are_orthonormal(
	vector3f const *forward,
	vector3f const *left,
	vector3f const *up)
{
	return vector3f_is_unit_length(forward) &&
		vector3f_is_unit_length(left) &&
		vector3f_is_unit_length(up) &&
		real_is_nearly_equal(basis_dot_xzy(forward, left), 0.f) &&
		real_is_nearly_equal(basis_dot_xyz(left, up), 0.f) &&
		real_is_nearly_equal(basis_dot_xzy_vertical(forward, up), 0.f);
}

// Multiplies a square matrix by a vector.
// This declaration lets the original compiler inline the product for each band.
inline void square_matrix_multiply_vector(unsigned long size, real const *matrix, real const *vector, real *out);

/* Multiplies a square matrix by a vector. Each output is the dot product of one matrix row with the input
   vector. The output must not alias the input vector because every row reads the entire input. */
// @retail 0x143250
void square_matrix_multiply_vector(
	unsigned long size,
	real const *matrix,
	real const *vector,
	real *out)
{
	unsigned long row, column;
	for (row = 0; row < size; row++)
	{
		out[row] = vector[0] * matrix[row * size];
		for (column = 1; column < size; column++)
		{
			out[row] = vector[column] * matrix[row * size + column] + out[row];
		}
	}
}

// Rotates the lighting at a point, for one color, and returns result. The light that arrives from each direction is
// a sum of spherical harmonics, which are fixed functions of direction, and each coefficient is the weight of one of
// them. Functions of the same degree form a band: one constant, three linear, five quadratic and seven cubic ones.
// A rotation mixes the coefficients only within their band, so each band after the constant has a matrix of its own.
// The names here number a band by its degree, so band 1 is the linear one. order counts the bands, the constant one
// included. Orders up to 2 use four coefficients, order 3 nine and higher orders sixteen.
// The input and output arrays must be separate.
// @retail 0x143600
real *spherical_harmonics_rotate(real *result, real const *rotation, real const *coefficients, unsigned long order)
{
	// Read the forward, left and up axes in order. Each band reuses the same matrix storage.
	// The r terms index rotation, the s terms are square roots and underscores join factors.
	real matrix[k_sh_max_band_matrix_size];
	real r0 = rotation[0];
	real r1 = rotation[1];
	real r2 = rotation[2];
	real r3 = rotation[3];
	real r4 = rotation[4];
	real r5 = rotation[5];
	real r6 = rotation[6];
	real r7 = rotation[7];
	real r8 = rotation[8];

	// Keep the constant term and rotate the linear terms in the order -y, z, -x.
	result[0] = coefficients[0];
	matrix[0] = r4;
	matrix[1] = 0.0f - r7;
	matrix[2] = r1;
	matrix[3] = 0.0f - r5;
	matrix[4] = r8;
	matrix[5] = 0.0f - r2;
	matrix[6] = r3;
	matrix[7] = 0.0f - r6;
	matrix[8] = r0;
	square_matrix_multiply_vector(k_sh_band1_count, matrix, coefficients + k_sh_band1_offset, result + k_sh_band1_offset);
	if (order <= k_sh_order_band1)
	{
		return result;
	}

	{
		// Precompute square roots and quadratic rotation products for band 2.
		real s15 = sqrtf(15.0f);
		real s5 = sqrtf(5.0f);
		real s5_s15 = s5 * s15;
		real r3_r0 = r3 * r0;
		real r4_r1 = r4 * r1;
		real r6_r3 = r6 * r3;
		real r7_r4 = r7 * r4;
		real r6_r6 = r6 * r6;
		real r7_r7 = r7 * r7;
		real r6_r0 = r6 * r0;
		real r7_r1 = r7 * r1;
		real r0_r0 = r0 * r0;
		real r1_r1 = r1 * r1;
		real r3_r3 = r3 * r3;
		real r4_r4 = r4 * r4;

		// Use the basis order from spherical_harmonics_evaluate_direction. Each row produces one coefficient.
		// The basis functions have different square roots in their scale factors there. An entry between two such
		// functions needs the quotient of the roots, written as their product times a decimal factor.
		// For example, s5_s15 * 0.2 is the square root of 15 divided by that of 5. Band 3 does the same.
		// xy
		matrix[0] = r4 * r0 + r3 * r1;
		matrix[1] = 0.0f - r7 * r3 - r6 * r4;
		matrix[2] = s5_s15 * r7 * r6 * 0.2f;
		matrix[3] = 0.0f - r7 * r0 - r6 * r1;
		matrix[4] = r1 * r0 - r4 * r3;

		// -yz
		matrix[5] = 0.0f - r4 * r2 - r5 * r1;
		matrix[6] = r7 * r5 + r8 * r4;
		matrix[7] = s5_s15 * r8 * r7 * -0.2f;
		matrix[8] = r7 * r2 + r8 * r1;
		matrix[9] = r5 * r4 - r2 * r1;

		// 3z^2 - 1
		matrix[10] = (r5 * r2 * 0.13333334f - r3_r0 * 0.06666667f) * s5_s15 - r4_r1 * s5_s15 * 0.06666667f;
		matrix[11] = r6_r3 * s5_s15 * 0.06666667f - s5_s15 * r8 * r5 * 0.13333334f
			+ r7_r4 * s5_s15 * 0.06666667f;
		matrix[12] = r8 * r8 - r6_r6 * 0.5f - r7_r7 * 0.5f;
		matrix[13] = r6_r0 * s5_s15 * 0.06666667f - s5_s15 * r8 * r2 * 0.13333334f
			+ r7_r1 * s5_s15 * 0.06666667f;
		matrix[14] = s5_s15 * (r2 * r2) * 0.06666667f - (r5 * r5 * 0.06666667f + r0_r0 * 0.033333335f) * s5_s15
			- r1_r1 * s5_s15 * 0.033333335f + (r4_r4 + r3_r3) * s5_s15 * 0.033333335f;

		// -xz
		matrix[15] = 0.0f - r5 * r0 - r3 * r2;
		matrix[16] = r8 * r3 + r6 * r5;
		matrix[17] = s5_s15 * r8 * r6 * -0.2f;
		matrix[18] = r8 * r0 + r6 * r2;
		matrix[19] = r5 * r3 - r2 * r0;

		// x^2 - y^2
		matrix[20] = r3_r0 - r4_r1;
		matrix[21] = r7_r4 - r6_r3;
		matrix[22] = r6_r6 * s5_s15 * 0.1f - r7_r7 * s5_s15 * 0.1f;
		matrix[23] = r7_r1 - r6_r0;
		matrix[24] = (r4_r4 + r0_r0) * 0.5f - r1_r1 * 0.5f - r3_r3 * 0.5f;

		square_matrix_multiply_vector(k_sh_band2_count, matrix, coefficients + k_sh_band2_offset, result + k_sh_band2_offset);
	}
	if (order <= k_sh_order_band2)
	{
		return result;
	}

	{
		// Precompute square roots and degree-2 and degree-3 rotation products for band 3.
		real s2 = sqrtf(2.0f);
		real r3_r3 = r3 * r3;
		real r3_r0 = r3 * r0;
		real r3_r3_r4 = r3_r3 * r4;
		real r3_r0_r1 = r3_r0 * r1;
		real r0_r0 = r0 * r0;
		real r0_r0_r4 = r0_r0 * r4;
		real r1_r1 = r1 * r1;
		real r1_r1_r4 = r1_r1 * r4;
		real r4_r4 = r4 * r4;
		real r4_r4_r4 = r4_r4 * r4;
		real s35 = sqrtf(35.0f);
		real s35_s2 = s35 * s2;
		real s105 = sqrtf(105.0f);
		real s21 = sqrtf(21.0f);
		real s21_s35 = s21 * s35;
		real s105_s35_s2 = s105 * s35_s2;
		// The first cubic row needs only the axes' horizontal components.
		real r3_r1 = r3 * r1;
		real r3_r1_r6 = r3_r1 * r6;
		real r4_r1 = r4 * r1;
		real r4_r1_r7 = r4_r1 * r7;
		real r4_r0 = r4 * r0;
		real r4_r0_r6 = r4_r0 * r6;
		real r3_r0_r7 = r3_r0 * r7;
		real r6_r6 = r6 * r6;
		real r6_r6_r4 = r6_r6 * r4;
		real r7_r7 = r7 * r7;
		real r7_r7_r4 = r7_r7 * r4;
		real r6_r3 = r6 * r3;
		real r6_r3_r7 = r6_r3 * r7;
		real s7 = sqrtf(7.0f);
		real s7_r7 = s7 * r7;
		real s7_r7_r6_r6 = s7_r7 * r6_r6;
		real s7_r7_r7_r7 = s7 * r7_r7 * r7;
		real r6_r0 = r6 * r0;
		real r6_r0_r7 = r6_r0 * r7;
		real r6_r6_r1 = r6_r6 * r1;
		real r7_r7_r1 = r7_r7 * r1;
		real r4_r3 = r4 * r3;
		real r4_r3_r6 = r4_r3 * r6;
		real s105_r3_r3 = s105 * r3_r3;
		real s105_r3_r3_r7 = s105_r3_r3 * r7;
		real s105_r1_r1 = s105 * r1_r1;
		real s105_r1_r1_r7 = s105_r1_r1 * r7;
		real r1_r0 = r1 * r0;
		real r1_r0_r6 = r1_r0 * r6;
		real s105_r0_r0 = s105 * r0_r0;
		real s105_r0_r0_r7 = s105_r0_r0 * r7;
		real s105_r4_r4 = s105 * r4_r4;
		real s105_r4_r4_r7 = s105_r4_r4 * r7;
		real r1_r1_r1 = r1_r1 * r1;
		real r3_r0_r4 = r3_r0 * r4;
		real r4_r4_r1 = r4_r4 * r1;
		real r0_r0_r1 = r0_r0 * r1;
		real r3_r3_r1 = r3_r3 * r1;
		// The xyz row brings in the vertical components.
		real r4_r2 = r4 * r2;
		real r5_r0 = r5 * r0;
		real r3_r2 = r3 * r2;
		real s105_s2 = s105 * s2;
		real r5_r1 = r5 * r1;
		real s105_s2_s21 = s105_s2 * s21;
		real r6_r4 = r6 * r4;
		real r6_r5 = r6 * r5;
		real s7_s105 = s7 * s105;
		real r6_r1 = r6 * r1;
		real r6_r2 = r6 * r2;
		real r2_r0 = r2 * r0;
		real r2_r1 = r2 * r1;
		real r5_r4 = r5 * r4;
		real r5_r3 = r5 * r3;
		real r2_r2 = r2 * r2;
		real r5_r2 = r5 * r2;
		real r8_r8 = r8 * r8;
		real s21_s2 = s21 * s2;
		real r5_r5 = r5 * r5;
		real r5_r5_s105 = r5_r5 * s105;
		real r2_r2_s105 = r2_r2 * s105;
		real s7_s2 = s7 * s2;
		// The middle row shares these products with z(x^2 - y^2).
		real s35_r5 = s35 * r5;
		real s35_r5_r1_r1 = s35_r5 * r1_r1;
		real s7_s2_s35 = s7_s2 * s35;
		real r3_r0_r2 = r3_r0 * r2;
		real r4_r1_r2 = r4_r1 * r2;
		real s35_r4_r4_r5 = s35 * r4_r4 * r5;
		real s35_r3_r3_r5 = s35 * r3_r3 * r5;
		real s35_r5_r0_r0 = s35_r5 * r0_r0;
		real r3_r0_r8 = r3_r0 * r8;
		real r3_r2_r6 = r3_r2 * r6;
		real r5_r0_r6 = r5_r0 * r6;
		real r4_r1_r8 = r4_r1 * r8;
		real r5_r1_r7 = r5_r1 * r7;
		real r4_r2_r7 = r4_r2 * r7;
		real s7_s2_s21 = s7_s2 * s21;
		real r6_r3_r8 = r6_r3 * r8;
		real s21_r5 = s21 * r5;
		real r8_r7_r4 = (r8 * r7) * r4;
		real s21_r5_r6_r6 = s21_r5 * r6_r6;
		real s21_r5_r7_r7 = s21_r5 * r7_r7;
		real r7_r7_r8 = r7_r7 * r8;
		real r6_r6_r8 = r6_r6 * r8;
		real r8_r7_r1 = (r8 * r7) * r1;
		real r6_r0_r8 = r6_r0 * r8;
		real s21_r2 = s21 * r2;
		real s21_r2_r6_r6 = s21_r2 * r6_r6;
		real s21_r2_r7_r7 = s21_r2 * r7_r7;
		real r2_r1_r7 = r2_r1 * r7;
		real r3_r3_r8 = r3_r3 * r8;
		real r5_r3_r6 = r5_r3 * r6;
		real r0_r0_r8 = r0_r0 * r8;
		real r4_r4_r8 = r4_r4 * r8;
		real r1_r1_r8 = r1_r1 * r8;
		real r2_r0_r6 = r2_r0 * r6;
		real r5_r4_r7 = r5_r4 * r7;
		real s35_r2 = s35 * r2;
		real s35_r2_r3_r3 = s35_r2 * r3_r3;
		real s35_r2_r4_r4 = s35_r2 * r4_r4;
		real r3_r0_r5 = r3_r0 * r5;
		real s35_r0_r0_r2 = s35 * r0_r0 * r2;
		real s35_r1_r1_r2 = s35 * r1_r1 * r2;
		real r4_r1_r5 = r4_r1 * r5;
		// The last cubic row also uses only horizontal components.
		real r4_r0_r1 = r4_r0 * r1;
		real r4_r4_r3 = r4_r4 * r3;
		real r0_r0_r3 = r0_r0 * r3;
		real r3_r3_r3 = r3_r3 * r3;
		real r1_r1_r3 = r1_r1 * r3;
		real r3_r0_r6 = r3_r0 * r6;
		real r4_r1_r6 = r4_r1 * r6;
		real r3_r1_r7 = r3_r1 * r7;
		real r4_r0_r7 = r4_r0 * r7;
		real r6_r6_r3 = r6_r6 * r3;
		real r6_r4_r7 = r6_r4 * r7;
		real r7_r7_r3 = r7_r7 * r3;
		real s7_r6 = s7 * r6;
		real s7_r6_r7_r7 = s7_r6 * r7_r7;
		real s7_r6_r6_r6 = s7 * r6_r6 * r6;
		real r6_r1_r7 = r6_r1 * r7;
		real r6_r6_r0 = r6_r6 * r0;
		real s105_r4_r4_r6 = s105_r4_r4 * r6;
		real s105_r3_r3_r6 = s105_r3_r3 * r6;
		real r4_r3_r7 = r4_r3 * r7;
		real r7_r7_r0 = r7_r7 * r0;
		real s105_r1_r1_r6 = s105_r1_r1 * r6;
		real s105_r0_r0_r6 = s105_r0_r0 * r6;
		real r1_r0_r7 = r1_r0 * r7;
		real r3_r1_r4 = r3_r1 * r4;
		real r0_r0_r0 = r0_r0 * r0;
		// Both matrix[34] and matrix[48] use r4_r4_r0.
		// The calculation is split in this order to match the original's code.
		real r4_r4_r0 = r4_r4;
		real r3_r3_r0 = r3_r3 * r0;
		r4_r4_r0 *= r0;
		real r1_r1_r0 = r1_r1 * r0;

		// Each row gives the weights for one cubic term.
		// -y(3x^2 - y^2)
		matrix[0] = r0_r0_r4 * 0.75f + r3_r0_r1 * 1.5f - r3_r3_r4 * 0.75f - r1_r1_r4 * 0.75f + r4_r4_r4 * 0.25f;
		matrix[1] = (r4_r1_r7 * 0.014285714f - r3_r1_r6 * 0.014285714f) * s105_s35_s2
			- r4_r0_r6 * s105_s35_s2 * 0.014285714f - r3_r0_r7 * s105_s35_s2 * 0.014285714f;
		matrix[2] = r6_r6_r4 * s21_s35 * 0.035714287f - r7_r7_r4 * s21_s35 * 0.035714287f
			+ r6_r3_r7 * s21_s35 * 0.071428575f;
		matrix[3] = (s7_r7_r7_r7 * 0.035714287f - s7_r7_r6_r6 * 0.10714286f) * s35_s2;
		matrix[4] = (r6_r6_r1 * 0.035714287f + r6_r0_r7 * 0.071428575f) * s21_s35
			- r7_r7_r1 * s21_s35 * 0.035714287f;
		matrix[5] = (s105_r1_r1_r7 + s105_r3_r3_r7) * s35_s2 * 0.007142857f
			+ r4_r3_r6 * s105_s35_s2 * 0.014285714f - r1_r0_r6 * s105_s35_s2 * 0.014285714f
			- s105_r0_r0_r7 * s35_s2 * 0.007142857f - s105_r4_r4_r7 * s35_s2 * 0.007142857f;
		matrix[6] = r0_r0_r1 * 0.75f - (r3_r0_r4 * 1.5f + r1_r1_r1 * 0.25f) + r4_r4_r1 * 0.75f
			- r3_r3_r1 * 0.75f;

		// xyz
		real r4_r0_s105_s35_s2 = r4_r0 * s105_s35_s2;
		matrix[7] = r4_r3 * s105_s35_s2 * r5 * 0.014285714f - r3_r1 * s105_s35_s2 * r2 * 0.014285714f
			- r5_r0 * s105_s35_s2 * r1 * 0.014285714f - r4_r0_s105_s35_s2 * r2 * 0.014285714f;
		real second_diagonal_sum = r3_r2 * r7;
		second_diagonal_sum += r5_r1 * r6;
		second_diagonal_sum += r5_r0 * r7;
		second_diagonal_sum += r4_r2 * r6;
		second_diagonal_sum += r4_r0 * r8;
		second_diagonal_sum += r3_r1 * r8;
		matrix[8] = second_diagonal_sum;
		matrix[9] = r6_r4 * s105_s2_s21 * r8 * -0.023809524f - s105_s2_s21 * r8 * r7 * r3 * 0.023809524f
			- r6_r5 * s105_s2_s21 * r7 * 0.023809524f;
		matrix[10] = s7_s105 * r8 * r7 * r6 * 0.14285715f;
		matrix[11] = r6_r1 * s105_s2_s21 * r8 * -0.023809524f - s105_s2_s21 * r8 * r7 * r0 * 0.023809524f
			- r6_r2 * s105_s2_s21 * r7 * 0.023809524f;
		matrix[12] = r2_r0 * r7 + r2_r1 * r6 + r1_r0 * r8 - r5_r4 * r6 - r5_r3 * r7 - r4_r3 * r8;
		matrix[13] = (r3_r2 * r4 + r3_r1 * r5) * s105_s35_s2 * 0.014285714f
			- r1_r0 * s105_s35_s2 * r2 * 0.014285714f + r4_r0_s105_s35_s2 * r5 * 0.014285714f;

		// -y(5z^2 - 1)
		real r5_r5_s21_s35 = r5_r5 * s21_s35;
		matrix[14] = (r2_r2 * r4 * 0.028571429f - r0_r0_r4 * 0.007142857f) * s21_s35
			- s21_s35 * r1_r1_r4 * 0.021428572f
			+ (r5_r1 * r2 * 0.057142857f + r3_r3_r4 * 0.007142857f) * s21_s35
			- r5_r5_s21_s35 * r4 * 0.028571429f + s21_s35 * r4_r4_r4 * 0.007142857f
			- s21_s35 * r3_r0_r1 * 0.014285714f;
		real r5_r2_s105_s2_s21 = r5_r2 * s105_s2_s21;
		matrix[15] = s105_s2_s21 * r4_r0_r6 * 0.004761905f
			- (s105_s2_s21 * r5_r1 * r8 + r5_r2_s105_s2_s21 * r7) * 0.01904762f
			- s105_s2_s21 * r4_r2 * r8 * 0.01904762f
			+ ((r3_r0_r7 + r3_r1_r6) * 0.004761905f + r4_r1_r7 * 0.014285714f) * s105_s2_s21;
		matrix[16] = r8_r8 * r4 - r7_r7_r4 * 0.75f + (r8 * r7) * r5 * 2.0f - r6_r3_r7 * 0.5f - r6_r6_r4 * 0.25f;
		matrix[17] = (s7_r7_r6_r6 * 0.035714287f + s7_r7_r7_r7 * 0.035714287f) * s21_s2
			- s21_s2 * r8_r8 * s7_r7 * 0.14285715f;
		matrix[18] = (r8 * r7) * r2 * 2.0f - r6_r6_r1 * 0.25f - r7_r7_r1 * 0.75f + r8_r8 * r1 - r6_r0_r7 * 0.5f;
		matrix[19] = r5_r4 * s105_s2_s21 * r8 * 0.01904762f + s21_s2 * s105_r1_r1_r7 * 0.007142857f
			- s21_s2 * s105_r4_r4_r7 * 0.007142857f + r5_r5_s105 * s21_s2 * r7 * 0.00952381f
			- s21_s2 * s105_r3_r3_r7 * 0.0023809525f - r2_r1 * s105_s2_s21 * r8 * 0.01904762f
			+ s105_s2_s21 * r1_r0_r6 * 0.004761905f - r7 * (r2_r2_s105 * s21_s2) * 0.00952381f
			- s105_s2_s21 * r4_r3_r6 * 0.004761905f + s21_s2 * s105_r0_r0_r7 * 0.0023809525f;
		matrix[20] = (r3_r3_r1 * 0.007142857f - r4_r2 * r5 * 0.057142857f + r3_r0_r4 * 0.014285714f) * s21_s35
			- r0_r0_r1 * s21_s35 * 0.007142857f
			+ (r2_r2 * r1 * 0.028571429f + r4_r4_r1 * 0.021428572f) * s21_s35
			- r5_r5_s21_s35 * r1 * 0.028571429f - r1_r1_r1 * s21_s35 * 0.007142857f;

		// z(5z^2 - 3)
		matrix[21] = r3_r0_r2 * s7_s2_s35 * 0.042857144f + s35_r5_r1_r1 * s7_s2 * 0.021428572f
			- s35_r5 * s7_s2 * r2_r2 * 0.042857144f + r4_r1_r2 * s7_s2_s35 * 0.042857144f
			- s35_r4_r4_r5 * s7_s2 * 0.021428572f - s35_r3_r3_r5 * s7_s2 * 0.021428572f
			+ (r5_r5 * s35 * r5 * 0.014285714f + s35_r5_r0_r0 * 0.021428572f) * s7_s2;
		matrix[22] = r5_r2 * s7_s105 * r8 * 0.057142857f - r3_r0_r8 * s7_s105 * 0.028571429f
			- r3_r2_r6 * s7_s105 * 0.028571429f - r5_r0_r6 * s7_s105 * 0.028571429f
			- r4_r1_r8 * s7_s105 * 0.028571429f - r5_r1_r7 * s7_s105 * 0.028571429f
			- r4_r2_r7 * s7_s105 * 0.028571429f;
		matrix[23] = r6_r3_r8 * s7_s2_s21 * 0.071428575f - s21_r5 * s7_s2 * r8_r8 * 0.071428575f
			+ (s21_r5_r7_r7 + s21_r5_r6_r6) * s7_s2 * 0.035714287f + r8_r7_r4 * s7_s2_s21 * 0.071428575f;
		matrix[24] = r8_r8 * r8 - (r6_r6_r8 + r7_r7_r8) * 1.5f;
		matrix[25] = ((r6_r0_r8 * s7_s2_s21 * 0.071428575f + s21_r2_r7_r7 * s7_s2 * 0.035714287f)
			+ s21_r2_r6_r6 * s7_s2 * 0.035714287f) + r8_r7_r1 * s7_s2_s21 * 0.071428575f
			- s21_r2 * s7_s2 * r8_r8 * 0.071428575f;
		matrix[26] = (r5_r3_r6 * 0.028571429f + r3_r3_r8 * 0.014285714f - r2_r1_r7 * 0.028571429f) * s7_s105
			- r0_r0_r8 * s7_s105 * 0.014285714f + r4_r4_r8 * s7_s105 * 0.014285714f
			- r1_r1_r8 * s7_s105 * 0.014285714f - r2_r0_r6 * s7_s105 * 0.028571429f
			+ (r2_r2 * r8 + r5_r4_r7) * s7_s105 * 0.028571429f - r5_r5 * s7_s105 * r8 * 0.028571429f;
		matrix[27] = s35_r2 * s7_s2 * r5_r5 * 0.042857144f
			- (r2_r2 * s35 * r2 * 0.014285714f + s35_r2_r3_r3 * 0.021428572f) * s7_s2
			- s35_r2_r4_r4 * s7_s2 * 0.021428572f - r3_r0_r5 * s7_s2_s35 * 0.042857144f
			+ (s35_r1_r1_r2 + s35_r0_r0_r2) * s7_s2 * 0.021428572f - r4_r1_r5 * s7_s2_s35 * 0.042857144f;

		// -x(5z^2 - 1)
		matrix[28] = r4_r4_r3 * s21_s35 * 0.007142857f
			- (0.028571429f * (r5_r5_s21_s35 * r3) + r4_r0_r1 * s21_s35 * 0.014285714f)
			- r0_r0_r3 * s21_s35 * 0.021428572f
			+ (r2_r2 * r3 * 0.028571429f + r5_r0 * r2 * 0.057142857f + r3_r3_r3 * 0.007142857f) * s21_s35
			- r1_r1_r3 * s21_s35 * 0.007142857f;
		matrix[29] = r3_r0_r6 * s105_s2_s21 * 0.014285714f - r5_r2_s105_s2_s21 * r6 * 0.01904762f
			- s105_s2_s21 * r5_r0 * r8 * 0.01904762f + r3_r1_r7 * s105_s2_s21 * 0.004761905f
			+ r4_r1_r6 * s105_s2_s21 * 0.004761905f - s105_s2_s21 * r3_r2 * r8 * 0.01904762f
			+ r4_r0_r7 * s105_s2_s21 * 0.004761905f;
		matrix[30] = r6_r5 * r8 * 2.0f - r6_r6_r3 * 0.75f - r6_r4_r7 * 0.5f - r7_r7_r3 * 0.25f + r8_r8 * r3;
		matrix[31] = (s7_r6_r7_r7 * 0.035714287f + s7_r6_r6_r6 * 0.035714287f) * s21_s2
			- s7_r6 * s21_s2 * r8_r8 * 0.14285715f;
		matrix[32] = r8_r8 * r0 - r6_r1_r7 * 0.5f - r6_r6_r0 * 0.75f - r7_r7_r0 * 0.25f + r6_r2 * r8 * 2.0f;
		matrix[33] = r5_r3 * s105_s2_s21 * r8 * 0.01904762f
			- (s105_r4_r4_r6 * s21_s2 * 0.0023809525f + r6 * (r2_r2_s105 * s21_s2) * 0.00952381f)
			- s105_r3_r3_r6 * s21_s2 * 0.007142857f - r4_r3_r7 * s105_s2_s21 * 0.004761905f
			+ s105_r1_r1_r6 * s21_s2 * 0.0023809525f - r2_r0 * s105_s2_s21 * r8 * 0.01904762f
			+ (r5_r5_s105 * r6 * 0.00952381f + s105_r0_r0_r6 * 0.007142857f) * s21_s2
			+ r1_r0_r7 * s105_s2_s21 * 0.004761905f;
		matrix[34] = r3_r1_r4 * s21_s35 * 0.014285714f - r5_r5_s21_s35 * r0 * 0.028571429f
			- r0_r0_r0 * s21_s35 * 0.007142857f + r2_r2 * r0 * s21_s35 * 0.028571429f
			+ r3_r3_r0 * s21_s35 * 0.021428572f + r4_r4_r0 * s21_s35 * 0.007142857f
			- r1_r1_r0 * s21_s35 * 0.007142857f - r3_r2 * s21_s35 * r5 * 0.057142857f;

		// z(x^2 - y^2)
		matrix[35] = s35_r5_r1_r1 * s105_s2 * 0.007142857f - s35_r5_r0_r0 * s105_s2 * 0.007142857f
			+ s35_r3_r3_r5 * s105_s2 * 0.007142857f + r4_r1_r2 * s105_s35_s2 * 0.014285714f
			- r3_r0_r2 * s105_s35_s2 * 0.014285714f - s35_r4_r4_r5 * s105_s2 * 0.007142857f;
		matrix[36] = r5_r0_r6 + r3_r2_r6 + r3_r0_r8 - r4_r1_r8 - r4_r2_r7 - r5_r1_r7;
		matrix[37] = s21_r5_r7_r7 * s105_s2 * 0.011904762f - s21_r5_r6_r6 * s105_s2 * 0.011904762f
			- r6_r3_r8 * s105_s2_s21 * 0.023809524f + r8_r7_r4 * s105_s2_s21 * 0.023809524f;
		matrix[38] = r6_r6_r8 * s7_s105 * 0.071428575f - r7_r7_r8 * s7_s105 * 0.071428575f;
		matrix[39] = (r8_r7_r1 * 0.023809524f - r6_r0_r8 * 0.023809524f) * s105_s2_s21
			- s21_r2_r6_r6 * s105_s2 * 0.011904762f + s21_r2_r7_r7 * s105_s2 * 0.011904762f;
		matrix[40] = r4_r4_r8 * 0.5f - r1_r1_r8 * 0.5f - r3_r3_r8 * 0.5f + r0_r0_r8 * 0.5f - r5_r3_r6 - r2_r1_r7
			+ r5_r4_r7 + r2_r0_r6;
		matrix[41] = (s35_r1_r1_r2 * 0.007142857f - s35_r0_r0_r2 * 0.007142857f + s35_r2_r3_r3 * 0.007142857f) * s105_s2
			+ r3_r0_r5 * s105_s35_s2 * 0.014285714f - s35_r2_r4_r4 * s105_s2 * 0.007142857f
			- r4_r1_r5 * s105_s35_s2 * 0.014285714f;

		// -x(x^2 - 3y^2)
		matrix[42] = r0_r0_r3 * 0.75f - r1_r1_r3 * 0.75f - r4_r0_r1 * 1.5f + r4_r4_r3 * 0.75f
			- r3_r3_r3 * 0.25f;
		matrix[43] = r3_r1_r7 * s105_s35_s2 * 0.014285714f + r4_r1_r6 * s105_s35_s2 * 0.014285714f
			- r3_r0_r6 * s105_s35_s2 * 0.014285714f + r4_r0_r7 * s105_s35_s2 * 0.014285714f;
		matrix[44] = (r6_r6_r3 * 0.035714287f - r6_r4_r7 * 0.071428575f) * s21_s35
			- r7_r7_r3 * s21_s35 * 0.035714287f;
		matrix[45] = (s7_r6_r7_r7 * 0.10714286f - s7_r6_r6_r6 * 0.035714287f) * s35_s2;
		matrix[46] = r6_r6_r0 * s21_s35 * 0.035714287f
			- (r7_r7_r0 * 0.035714287f + r6_r1_r7 * 0.071428575f) * s21_s35;
		matrix[47] = r1_r0_r7 * s105_s35_s2 * 0.014285714f + s105_r3_r3_r6 * s35_s2 * 0.007142857f
			- s105_r0_r0_r6 * s35_s2 * 0.007142857f - s105_r4_r4_r6 * s35_s2 * 0.007142857f
			+ s105_r1_r1_r6 * s35_s2 * 0.007142857f - r4_r3_r7 * s105_s35_s2 * 0.014285714f;
		matrix[48] = r4_r4_r0 * 0.75f - r1_r1_r0 * 0.75f - r3_r3_r0 * 0.75f + r0_r0_r0 * 0.25f
			+ r3_r1_r4 * 1.5f;

		square_matrix_multiply_vector(k_sh_band3_count, matrix, coefficients + k_sh_band3_offset, result + k_sh_band3_offset);
	}
	return result;
}
