// @flags /O2 /Gr /arch:SSE
/* The game combines rotations and scaled transforms to place objects and their parts.
   matrix4x3_concatenate is the one behind every attached part: it combines a parent's transform with that of the
   part. The functions for plain rotations come first, and others move groups of points and surface planes between
   coordinate systems. matrix4x3.cpp builds and inverts the transforms. */

#include "base_definitions.h"
#include "matrix_products.h"
#include <math.h>

// Transposes a matrix, which reverses a rotation. The result can replace the input.
// @retail 0x142b80
matrix3x3 *matrix3x3_swap_rows_and_columns(
	matrix3x3 const *in,
	matrix3x3 *out)
{
	if (in == out)
	{
		real saved;
		saved = in->forward.j;
		out->forward.j = in->left.i;
		out->left.i = saved;
		saved = in->forward.k;
		out->forward.k = in->up.i;
		out->up.i = saved;
		saved = in->left.k;
		out->left.k = in->up.j;
		out->up.j = saved;
	}
	else
	{
		out->forward.i = in->forward.i;
		out->forward.j = in->left.i;
		out->forward.k = in->up.i;
		out->left.i = in->forward.j;
		out->left.j = in->left.j;
		out->left.k = in->up.j;
		out->up.i = in->forward.k;
		out->up.j = in->left.k;
		out->up.k = in->up.k;
	}
	return out;
}

// Builds a rotation from its forward and up axes. The caller supplies perpendicular unit vectors.
// The cross product of up and forward gives left.
// @retail 0x142d10
matrix3x3 *matrix3x3_from_axes(
	matrix3x3 *out,
	vector3f const *forward,
	vector3f const *up)
{
	out->forward = *forward;
	vector3f left;
	left.k = up->i * forward->j;
	left.k -= up->j * forward->i;
	left.j = up->k * forward->i - up->i * forward->k;
	left.i = up->j * forward->k;
	left.i -= up->k * forward->j;
	out->left.j = left.j;
	out->left.k = left.k;
	out->left.i = left.i;
	out->up = *up;
	return out;
}

/* Combines two rotations into one that applies left first and right second. Either input can hold the result.
   left and right are the two factors and have nothing to do with the left axis of a matrix.
   The right argument comes first to match the original's code. */
// @retail 0x142eb0
matrix3x3 *matrix3x3_concatenate(
	matrix3x3 const *right,
	matrix3x3 const *left,
	matrix3x3 *out)
{
	matrix3x3 input_copy;
	if (right == out)
	{
		input_copy = *right;
		right = &input_copy;
	}
	if (left == out)
	{
		input_copy = *left;
		left = &input_copy;
	}
	out->forward.i = right->forward.i * left->forward.i + right->left.i * left->forward.j + right->up.i * left->forward.k;
	out->forward.j = right->forward.j * left->forward.i + right->left.j * left->forward.j + right->up.j * left->forward.k;
	out->forward.k = right->forward.k * left->forward.i + right->left.k * left->forward.j + right->up.k * left->forward.k;
	out->left.i = right->forward.i * left->left.i + right->left.i * left->left.j + right->up.i * left->left.k;
	out->left.j = right->forward.j * left->left.i + right->left.j * left->left.j + right->up.j * left->left.k;
	out->left.k = right->forward.k * left->left.i + right->left.k * left->left.j + right->up.k * left->left.k;
	out->up.i = right->forward.i * left->up.i + right->left.i * left->up.j + right->up.i * left->up.k;
	out->up.j = right->forward.j * left->up.i + right->left.j * left->up.j + right->up.j * left->up.k;
	out->up.k = right->forward.k * left->up.i + right->left.k * left->up.j + right->up.k * left->up.k;
	return out;
}

// Rotates a vector by the supplied matrix.
// Keep the vector transform out of line for the original compiler.
__declspec(noinline) vector3f *matrix3x3_apply_to_vector(
	matrix3x3 const *matrix, vector3f const *vector, vector3f *out);

// Rotates a vector. Its components are the weights of the forward, left and up axes in the sum.
// The output can replace the input vector. The order of the sums matches the original's code.
// @retail 0x143070
vector3f *matrix3x3_apply_to_vector(
	matrix3x3 const *matrix,
	vector3f const *vector,
	vector3f *out)
{
	vector3f input_copy;
	if (vector == out)
	{
		input_copy = *vector;
		vector = &input_copy;
	}
	real i = matrix->up.i * vector->k;
	i += matrix->left.i * vector->j;
	i += matrix->forward.i * vector->i;
	out->i = i;
	real j = matrix->up.j * vector->k;
	j += matrix->forward.j * vector->i;
	j += matrix->left.j * vector->j;
	out->j = j;
	real k = matrix->up.k * vector->k;
	k += matrix->forward.k * vector->i;
	k += matrix->left.k * vector->j;
	out->k = k;
	return out;
}

// Builds a rotation from yaw, pitch and roll in radians. Yaw gives the horizontal direction of forward and pitch
// its elevation. Roll turns the left and up axes around that forward direction.
// @retail 0x142da0
matrix3x3 *matrix3x3_from_euler_angles(
	real yaw,
	real pitch,
	real roll,
	matrix3x3 *out)
{
	real cos_roll = (real)cos(roll);
	real sin_roll = (real)sin(roll);
	real cos_pitch = (real)cos(pitch);
	real sin_pitch = (real)sin(pitch);
	real cos_yaw = (real)cos(yaw);
	real sin_yaw = (real)sin(yaw);
	real cos_yaw_cos_roll = cos_yaw * cos_roll;
	real sin_yaw_cos_roll = sin_yaw * cos_roll;
	real cos_yaw_sin_roll = cos_yaw * sin_roll;
	real sin_yaw_sin_roll = sin_yaw * sin_roll;
	out->forward.i = cos_yaw * cos_pitch;
	out->forward.j = sin_yaw * cos_pitch;
	out->forward.k = sin_pitch;
	out->left.i = 0.f - cos_yaw_sin_roll * sin_pitch - sin_yaw_cos_roll;
	out->left.j = cos_yaw_cos_roll - sin_yaw_sin_roll * sin_pitch;
	out->left.k = cos_pitch * sin_roll;
	out->up.i = sin_yaw_sin_roll - cos_yaw_cos_roll * sin_pitch;
	out->up.j = 0.f - sin_yaw_cos_roll * sin_pitch - cos_yaw_sin_roll;
	out->up.k = cos_pitch * cos_roll;
	return out;
}

// Inverts a matrix using the nonzero determinant supplied by the caller. The inverse can replace the input matrix.
// @retail 0x142bf0
matrix3x3 *matrix3x3_adjugate_over_determinant(
	matrix3x3 const *in,
	real determinant,
	matrix3x3 *out)
{
	matrix3x3 input_copy;
	real inverse_determinant;
	real const *source;
	real *result = (real *)out;
	short column;
	short row;
	if (in == out)
	{
		input_copy = *in;
		in = &input_copy;
	}
	source = (real const *)in;
	inverse_determinant = 1.f / determinant;
	// Each entry of the inverse takes the determinant of the four entries that remain without one row and one column,
	// divided by the determinant of the whole. Going around through the other two indices gives that small determinant
	// the right sign. source and result use rows and columns the other way around, as the inverse needs.
	for (column = 0; column < 3; column++)
	{
		for (row = 0; row < 3; row++)
		{
			short next_column = column < 2 ? column + 1 : 0;
			short previous_column = column > 0 ? column - 1 : 2;
			short next_row = row < 2 ? row + 1 : 0;
			short previous_row = row > 0 ? row - 1 : 2;
			result[row * 3 + column] =
				(source[next_column * 3 + next_row] * source[previous_column * 3 + previous_row] -
				source[next_column * 3 + previous_row] * source[previous_column * 3 + next_row]) * inverse_determinant;
		}
	}
	return out;
}

// Transforms an array of points. The source and destination can be the same array, as when transforming the
// four corners of a decal. Callers ignore the integer result.
// The transform holds scale at offset 0, forward at 4, left at 0x10, up at 0x1c and position at 0x28.
// Each register holds x in its lowest slot and y and z in the upper two. xmm0 to xmm2 are the forward, left and up
// axes, scaled once before the loop, and xmm3 is the translation. A shuffle control of 0 copies the lowest
// component into all four slots. A point's coordinates weight the three axes.
// eax is the distance from source to destination, so advancing edx by 0xc bytes moves both the read
// and the write by one point.
// @retail 0x1429d0
int __stdcall matrix4x3_apply_to_point_array(
	transform4x3f const *matrix,
	long count,
	point3f const *source,
	point3f *destination)
{
	__asm
	{
		mov ecx, matrix
		movss xmm0, dword ptr [ecx + 4]
		movss xmm1, dword ptr [ecx + 0x10]
		movss xmm2, dword ptr [ecx + 0x1c]
		movss xmm3, dword ptr [ecx + 0x28]
		movhps xmm0, qword ptr [ecx + 8]
		movhps xmm1, qword ptr [ecx + 0x14]
		movhps xmm2, qword ptr [ecx + 0x20]
		movhps xmm3, qword ptr [ecx + 0x2c]
		movss xmm4, dword ptr [ecx]
		shufps xmm4, xmm4, 0
		mulps xmm0, xmm4
		mulps xmm1, xmm4
		mulps xmm2, xmm4
		mov ecx, count
		cmp ecx, 0
		jle done
		mov edx, source
		mov eax, destination
		sub eax, edx
	again:
		movss xmm4, dword ptr [edx]
		movss xmm5, dword ptr [edx + 4]
		movss xmm6, dword ptr [edx + 8]
		shufps xmm4, xmm4, 0
		shufps xmm5, xmm5, 0
		shufps xmm6, xmm6, 0
		mulps xmm4, xmm0
		mulps xmm5, xmm1
		mulps xmm6, xmm2
		addps xmm4, xmm5
		addps xmm6, xmm3
		addps xmm4, xmm6
		movss dword ptr [edx + eax], xmm4
		movhps qword ptr [edx + eax + 4], xmm4
		add edx, 0xc
		dec ecx
		jne again
	done:
	}
}

/* Combines two transforms into one that applies inner first, then outer. For a model node, outer is the
   parent's transform and inner is the node's local transform. Either input can hold the result.
   Callers use the output transform and ignore the integer result.
   The assembly definition preserves the order of stores in callers to match the original's code. */
// @retail 0x142a60
int __fastcall matrix4x3_concatenate(
	transform4x3f const *outer,
	transform4x3f const *inner,
	transform4x3f *result);
__declspec(naked) int __fastcall matrix4x3_concatenate(
	transform4x3f const *outer,
	transform4x3f const *inner,
	transform4x3f *result)
{
	__asm
	{
		// Combine the scales and transform inner's position into outer's space.
		// ecx points to outer, edx to inner and the argument at esp + 4 to the result.
		// Each transform holds scale at 0, forward at 4, left at 0x10, up at 0x1c and position at 0x28.
		// A shuffle control of 0 copies one coordinate into all four slots to weight an entire axis.
		mov eax, [esp + 4]
		movss xmm7, dword ptr [ecx]
		shufps xmm7, xmm7, 0
		movss xmm3, dword ptr [edx]
		movss xmm0, dword ptr [edx + 0x28]
		movss xmm1, dword ptr [edx + 0x2c]
		movss xmm2, dword ptr [edx + 0x30]
		shufps xmm0, xmm0, 0
		shufps xmm1, xmm1, 0
		shufps xmm2, xmm2, 0
		mulss xmm3, xmm7
		movss xmm4, dword ptr [ecx + 4]
		movhps xmm4, qword ptr [ecx + 8]
		movss xmm5, dword ptr [ecx + 0x10]
		movhps xmm5, qword ptr [ecx + 0x14]
		movss xmm6, dword ptr [ecx + 0x1c]
		movhps xmm6, qword ptr [ecx + 0x20]
		mulps xmm0, xmm4
		mulps xmm1, xmm5
		mulps xmm2, xmm6
		addps xmm0, xmm1
		addps xmm0, xmm2
		mulps xmm0, xmm7
		movss xmm1, dword ptr [ecx + 0x28]
		movhps xmm1, qword ptr [ecx + 0x2c]
		addps xmm0, xmm1
		movss xmm2, dword ptr [edx + 0x24]
		movss dword ptr [eax + 0x28], xmm0
		movhps qword ptr [eax + 0x2c], xmm0
		// Rotate inner's up axis by outer's rotation (up.k was loaded above).
		movss xmm1, dword ptr [edx + 0x20]
		movss xmm0, dword ptr [edx + 0x1c]
		shufps xmm2, xmm2, 0
		shufps xmm1, xmm1, 0
		shufps xmm0, xmm0, 0
		mulps xmm2, xmm6
		mulps xmm1, xmm5
		mulps xmm0, xmm4
		addps xmm1, xmm2
		addps xmm0, xmm1
		movss xmm2, dword ptr [edx + 0x18]
		movss dword ptr [eax + 0x1c], xmm0
		movhps qword ptr [eax + 0x20], xmm0
		// Rotate inner's left axis by outer's rotation (left.k was loaded above).
		movss xmm1, dword ptr [edx + 0x14]
		movss xmm0, dword ptr [edx + 0x10]
		shufps xmm2, xmm2, 0
		shufps xmm1, xmm1, 0
		shufps xmm0, xmm0, 0
		mulps xmm2, xmm6
		mulps xmm1, xmm5
		mulps xmm0, xmm4
		addps xmm1, xmm2
		addps xmm0, xmm1
		movss xmm2, dword ptr [edx + 0xc]
		movss dword ptr [eax + 0x10], xmm0
		movhps qword ptr [eax + 0x14], xmm0
		// Rotate inner's forward axis by outer's rotation (forward.k was loaded above), then store scale.
		movss xmm1, dword ptr [edx + 8]
		movss xmm0, dword ptr [edx + 4]
		shufps xmm2, xmm2, 0
		shufps xmm1, xmm1, 0
		shufps xmm0, xmm0, 0
		mulps xmm2, xmm6
		mulps xmm1, xmm5
		mulps xmm0, xmm4
		addps xmm1, xmm2
		addps xmm0, xmm1
		movss dword ptr [eax + 4], xmm0
		movhps qword ptr [eax + 8], xmm0
		movss dword ptr [eax], xmm3
		ret 4
	}
}

// Converts a world plane to the local coordinates of the transform. Decals and visibility tests use it.
// Both callers do this in place. Supply a nonzero scale.
// The function divides both the rotated normal and the translated distance by the scale.
// At scales other than 1 this does not undo matrix_transform_plane, which scales only the distance.
// @retail 0x1428b0
plane3f *matrix4x3_unapply_plane(
	transform4x3f const *matrix,
	plane3f const *plane,
	plane3f *out)
{
	real normal_i;
	real normal_j;
	real normal_k;
	if (matrix->scale == 0.f)
	{
		out->d = 0.f;
	}
	else
	{
		out->d = plane->d - (matrix->position.z * plane->n.k + matrix->position.y * plane->n.j +
			matrix->position.x * plane->n.i);
		if (matrix->scale != 1.f)
		{
			out->d = out->d / matrix->scale;
		}
	}
	normal_i = plane->n.i;
	normal_j = plane->n.j;
	normal_k = plane->n.k;
	// At zero scale the distance is cleared, but the normal still divides by zero, as in the original.
	if (matrix->scale != 1.f)
	{
		real inverse_scale = 1.f / matrix->scale;
		normal_i = inverse_scale * normal_i;
		normal_j = inverse_scale * normal_j;
		normal_k = inverse_scale * normal_k;
	}
	/* The stepped writes make decal_place_at_point reload its point as in the original's code. */
	real *component = &out->n.i;
	*component++ = matrix->rotation.forward.k * normal_k + matrix->rotation.forward.j * normal_j +
		matrix->rotation.forward.i * normal_i;
	*component++ = matrix->rotation.left.k * normal_k + matrix->rotation.left.j * normal_j +
		matrix->rotation.left.i * normal_i;
	*component = matrix->rotation.up.k * normal_k + matrix->rotation.up.j * normal_j +
		matrix->rotation.up.i * normal_i;
	return out;
}
