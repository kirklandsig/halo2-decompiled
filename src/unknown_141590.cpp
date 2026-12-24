// @flags /O2 /Ob1 /Gr /arch:SSE
#include "orientations_storage.h"
/* UNKNOWN_141590.CPP: transform4x3f and quaternion math */

#include "unknown_11c920.h"
#include "unknown_0259d0.h"
#include "vector_products.h"
#include "normalize3d.h"
#include <math.h>
#include <string.h>



vector3f *function_11d000(vector3f const *v, vector3f *out);

// @retail 0x141590
void function_141590(
	transform4x3f const *in,
	transform4x3f *out)
{
	if (in->scale != 0.f)
	{
		real z, y, x;
		real t;
		x = 0.f - in->position.x;
		y = 0.f - in->position.y;
		z = 0.f - in->position.z;
		if (in->scale != 1.f)
		{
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
		out->forward.i = in->forward.i;
		out->left.j = in->left.j;
		out->up.k = in->up.k;
		t = in->left.i; out->left.i = in->forward.j; out->forward.j = t;
		t = in->up.i; out->up.i = in->forward.k; out->forward.k = t;
		t = in->up.j; out->up.j = in->left.k; out->left.k = t;
		out->position.x = out->up.i * z + out->forward.i * x + out->left.i * y;
		out->position.y = out->forward.j * x + out->up.j * z + out->left.j * y;
		out->position.z = out->forward.k * x + out->up.k * z + out->left.k * y;
	}
	else
	{
		memset(out, 0, sizeof(transform4x3f));
	}
}

// @retail 0x1416c0
void function_1416c0(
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

real function_30bf0(vector3f *v);
bool function_143120(vector3f const *forward, vector3f const *left, vector3f const *up);

quaternionf *g_4687cc = (quaternionf *)&g_440b0c;
extern transform4x3f *g_4687d0;

/* rotates a vector by a unit quaternion: the vector form of quaternion_rotate_point
   (src/unknown_11cb00.cpp), with the same terms; here w squared is named and the doubled
   w comes after the dot, the order retail computes them in (w2 from a fresh 2.0) */
static inline void quaternion_transform_vector(
	quaternionf const *q,
	vector3f const *v,
	vector3f *out)
{
	real square = q->w * q->w;
	real m = square * 2.f - 1.f;
	real d = (q->j * v->j + v->i * q->i + v->k * q->k) * 2.f;
	real w2 = q->w * 2.f;
	real cx = q->j * v->k - v->j * q->k;
	real cy = v->i * q->k - q->i * v->k;
	real cz = q->i * v->j - q->j * v->i;

	out->i = cx * w2 + v->i * m + q->i * d;
	out->j = q->j * d + cy * w2 + m * v->j;
	out->k = v->k * m + cz * w2 + d * q->k;
}

/* the rotation that takes one unit vector to another */
// @retail 0x1417b0
void matrix4x3_rotation_between_vectors(
	transform4x3f *matrix,
	vector3f const *arg_5f338b,
	vector3f const *arg_bc44c6)
{
	quaternionf rotation;
	real dot = dot3f(arg_5f338b, arg_bc44c6);
	real cosine = dot;

	if (dot < -1.f)
	{
		cosine = -1.f;
	}
	else if (dot > 1.f)
	{
		cosine = 1.f;
	}

	real cosine_half = (real)sqrt((cosine + 1.f) * 0.5f);
	real sine_half = (real)sqrt((1.f - cosine) * 0.5f);
	real sine = sine_half * cosine_half * 2.f;

	if (sine != 0.f)
	{
		cross3f_staged(arg_5f338b, arg_bc44c6, (vector3f *)&rotation);
		real scale = sine_half / sine;
		vector3f_scale((vector3f *)&rotation, scale, (vector3f *)&rotation);
		rotation.w = cosine_half;
	}
	else if (cosine < 0.f)
	{
		function_11d000(arg_5f338b, (vector3f *)&rotation);
		rotation.w = 0.f;
	}
	else
	{
		rotation = *g_4687cc;
	}

	*matrix = *g_4687d0;
	quaternion_transform_vector(&rotation, &matrix->forward, &matrix->forward);
	quaternion_transform_vector(&rotation, &matrix->up, &matrix->up);
	quaternion_transform_vector(&rotation, &matrix->left, &matrix->left);
	if (!function_143120(&matrix->forward, &matrix->left, &matrix->up))
	{
		function_30bf0(&matrix->up);
		cross3f_staged(&matrix->up, &matrix->forward, &matrix->left);
		function_30bf0(&matrix->left);
		cross3f_staged(&matrix->left, &matrix->up, &matrix->forward);
	}
}

// @retail 0x141ce0
void function_141ce0(
	real a,
	real b,
	real c,
	transform4x3f *out)
{
	point2f angle_c;
	real cos_b, sin_b, cos_a, sin_a, sin_b_sin_c, sin_b_cos_c;
	angle_c.x = (real)cos(c);
	angle_c.y = (real)sin(c);
	cos_b = (real)cos(b);
	sin_b = (real)sin(b);
	cos_a = (real)cos(a);
	sin_a = (real)sin(a);
	sin_b_cos_c = sin_b * angle_c.x;
	sin_b_sin_c = sin_b * angle_c.y;
	out->scale = 1.f;
	out->forward.j = sin_a * angle_c.x - sin_b_sin_c * cos_a;
	out->forward.i = cos_a * cos_b;
	out->forward.k = sin_b_cos_c * cos_a + sin_a * angle_c.y;
	out->left.i = 0.f - sin_a * cos_b;
	out->left.j = sin_b_sin_c * sin_a + cos_a * angle_c.x;
	out->left.k = cos_a * angle_c.y - sin_b_cos_c * sin_a;
	out->up.i = 0.f - sin_b;
	out->up.j = 0.f - cos_b * angle_c.y;
	out->up.k = cos_b * angle_c.x;
	out->position.x = 0.f;
	out->position.y = 0.f;
	out->position.z = 0.f;
}

// @retail 0x141e10
matrix3x3 *function_141e10(
	matrix3x3 *out,
	quaternionf const *q)
{
	real norm = q->i * q->i + q->j * q->j + q->k * q->k + q->w * q->w;
	real s = norm > 0.0001f ? 2.f / norm : 0.f;
	real xs = q->i * s;
	real ys = q->j * s;
	real zs = q->k * s;
	real wx = q->w * xs;
	real wy = q->w * ys;
	real wz = q->w * zs;
	real xx = q->i * xs;
	real xy = q->i * ys;
	real xz = q->i * zs;
	real yy = q->j * ys;
	real yz = q->j * zs;
	real zz = q->k * zs;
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

// @retail 0x141f60
quaternionf *function_141f60(
	matrix3x3 const *matrix,
	quaternionf *out)
{
	real const *m = (real const *)matrix;
	real trace = matrix->left.j + matrix->forward.i + matrix->up.k;
	if (trace > 0.f)
	{
		real root = (real)(sqrt(trace + 1.f) * 0.5f);
		real inverse = 0.25f / root;
		out->w = root;
		out->i = (m[5] - m[7]) * inverse;
		out->j = (m[6] - m[2]) * inverse;
		out->k = (m[1] - m[3]) * inverse;
	}
	else
	{
		long i = 0, j, k;
		real root, inverse;
		if (m[4] > m[0])
			i = 1;
		if (m[8] > m[i * 4])
			i = 2;
		j = (i + 1) % 3;
		k = (i + 2) % 3;
		root = (real)(sqrt(m[i * 4] - m[j * 4] - m[k * 4] + 1.f) * 0.5f);
		inverse = 0.25f / root;
		out->n[i] = root;
		out->w = (m[j * 3 + k] - m[k * 3 + j]) * inverse;
		out->n[j] = (m[i * 3 + j] + m[j * 3 + i]) * inverse;
		out->n[k] = (m[i * 3 + k] + m[k * 3 + i]) * inverse;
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

void function_1420f0(transform4x3f *out, point3f const *position, vector3f const *forward, vector3f const *up);

// @retail 0x1420f0
void function_1420f0(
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

// @retail 0x1421b0
void function_1421b0(
	transform4x3f *out,
	point3f const *position,
	quaternionf const *rotation)
{
	function_141e10(&out->rotation, rotation);
	out->position.x = 0.f;
	out->position.y = 0.f;
	out->position.z = 0.f;
	out->scale = 1.f;
	out->position = *position;
}

static real const g_45dbdc = 0.0001f;
extern const real g_45dbc0;
__declspec(align(16)) static const unsigned long g_453750[4] = {0x80000000, 0, 0, 0x80000000};

// @retail 0x1421f0
void __stdcall function_1421f0(
	transform4x3f *out,
	rigid_transform_scaled const *orientation)
{
	static real epsilon = g_45dbdc;
	__asm
	{
		mov eax, orientation
		mov ecx, out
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
		movss xmm0, g_45dbc0
		movlps qword ptr [ecx + 4], xmm0
		movhps qword ptr [ecx + 0xc], xmm0
		movlps qword ptr [ecx + 0x14], xmm0
		movhps qword ptr [ecx + 0x1c], xmm0
		movss dword ptr [ecx + 0x24], xmm0
		jmp done
	big:
#if GAME_BUILD && defined(PORT_RCPSS_XMM1_XMM0) /* the port's own routine: port/README.md, "Host differences" */
		PORT_RCPSS_XMM1_XMM0
#else
		rcpss xmm1, xmm0
#endif
		mulss xmm0, xmm1
		mulss xmm0, xmm1
		addss xmm1, xmm1
		subss xmm1, xmm0
		addss xmm1, xmm1
		shufps xmm1, xmm1, 0
		mulps xmm7, xmm1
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
		movaps xmm0, xmm4
		shufps xmm0, xmm0, 0x99
		movaps xmm1, xmm5
		shufps xmm1, xmm1, 0x66
		xorps xmm1, xmmword ptr g_453750
		addps xmm0, xmm1
		movhps qword ptr [ecx + 8], xmm0
		movss dword ptr [ecx + 0x10], xmm0
		movlps qword ptr [ecx + 0x18], xmm0
		movhlps xmm2, xmm6
		shufps xmm6, xmm6, 0x55
		movss xmm0, g_45dbc0
		subss xmm0, xmm7
		movss xmm1, xmm0
		subss xmm0, xmm6
		movss dword ptr [ecx + 4], xmm0
		subss xmm1, xmm4
		movss dword ptr [ecx + 0x14], xmm1
		movss xmm3, g_45dbc0
		subss xmm3, xmm4
		subss xmm3, xmm6
		movss dword ptr [ecx + 0x24], xmm3
		movss xmm7, xmm2
		subss xmm7, xmm5
		movss dword ptr [ecx + 0x20], xmm7
		addss xmm2, xmm5
		movss dword ptr [ecx + 0x18], xmm2
	done:
		movss xmm0, dword ptr [eax + 0x1c]
		movss dword ptr [ecx], xmm0
		movlps xmm0, qword ptr [eax + 0x10]
		movlps qword ptr [ecx + 0x28], xmm0
		movss xmm0, dword ptr [eax + 0x18]
		movss dword ptr [ecx + 0x30], xmm0
	}
}

// @retail 0x142360
void orientation_from_matrix4x3(
	transform4x3f const *matrix,
	rigid_transform_scaled *out)
{
	function_141f60(&matrix->rotation, &out->rotation);
	out->position = matrix->position;
	out->scale = matrix->scale;
}

void function_142390(
	plane3f const *plane,
	transform4x3f *out);

static __forceinline void matrix4x3_basis_store(transform4x3f *out, point3f const *position, vector3f const *forward, vector3f const *up)
{
	out->scale = 1.f;
	out->forward = *forward;
	cross3f_staged(up, forward, &out->left);
	out->up = *up;
	real_point3d_set(&out->position, 0.f, 0.f, 0.f);
	out->position = *position;
}

static __forceinline void function_x7a3668(plane3f const *plane, transform4x3f *out)
{
	vector3f w;
	point3f position;
	function_11d000(&plane->n, &w);
	normalize3d(&w);
	position.x = plane->d * plane->n.i;
	position.y = plane->n.j * plane->d;
	position.z = plane->n.k * plane->d;
	matrix4x3_basis_store(out, &position, &w, &plane->n);
}

// score 51 (was 51): frame 0x1c and sum grouping agree; the extra early first-component
// load changes normalization-join registers and subsequent cross-product allocation.
// The first difference is an extra early load of the first component (retail
// loads only the second before the magnitude test). Second component scaled first
// 52; first scaled as component * inverse 51; third stored first 53; first and
// third read into locals 51; third scaled as k * inverse 51 (fast).
// Round 406: direct nonnegative magnitude guard, length return and shared setter
// 76/76/76/76; original magnitude expression at the caller boundary with the same
// return/setter choices 89/89/89/89. All restored.
// Round 22 (one-file harness, base 52 for the build's 51): the scale operand order of
// each component, all 8 orders, makes no difference (with the third read through out-> 89
// for every order and for sums i-j-k and j-i-k, 105 for j + (i + k)); component locals in
// every subset and declaration order 52 when k is declared before j, 57 otherwise, 89 for
// i alone; magnitude returned (early or else-zero) 52; `>=` guard 80; i/j scaled with *=
// 52; the normalize written on w directly 91; cross3f_staged/cross3f (up, forward) into
// out->left 77/82, through a local 105/105 (371 bytes).
// Round 27 (fast): the file's own unused normalize3d 88; the shared normalize3d.h normalize (dot3f and
// vector3f_scale) in place of it and the local normalize 68 at 353 bytes: the first component is then
// scaled as retail (a copy of the inverse times the component in memory, only the second loaded before
// the test), but the join keeps the first in xmm2 and moves the third to xmm4 (retail xmm4/xmm0) and the
// cross products run in the other order; that with the position products before the normalize 83; the
// local normalize without the third-component local 88; with dot3f for the magnitude 88.
// Round 18 (lane 14): normalize helper plain `inline` 51 (same code); basis store plain `inline` 51;
// magnitude through the existing length_sq3f 98 (332 bytes); normalize applied to the returned pointer
// of 0x11d000 94 (354 bytes); position declared before the vector 51. Compile-only screens (which
// reproduce the early first-component load): every subset of component locals x operand orders x
// scale-statement orders (384 forms) at best the second-component local; the shared normalize3d.h
// scale and the cross3f/cross3f_staged forms on it leave the position temporaries in xmm0 (retail
// xmm2), the third component in xmm4 (retail xmm0) and the first in xmm2 (retail xmm4).
// @retail 0x142390
void function_142390(
	plane3f const *plane,
	transform4x3f *out)
{
	function_x7a3668(plane, out);
}

int __fastcall function_142a60(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);
void function_11d790(quaternionf const *q, real *angle, vector3f *axis);

// @retail 0x1424f0
vector3f *matrix4x3_rotation_between(
	transform4x3f const *a,
	transform4x3f const *b,
	vector3f *out)
{
	transform4x3f inverse;
	transform4x3f relative;
	quaternionf rotation;
	real angle;

	function_141590(a, &inverse);
	function_142a60(b, &inverse, &relative);
	function_141f60(&relative.rotation, &rotation);
	function_11d790(&rotation, &angle, out);
	out->i *= angle;
	out->j *= angle;
	out->k *= angle;
	return out;
}

// @retail 0x142570
point3f *transform4x3f_apply_point(
	transform4x3f const *matrix,
	point3f const *point,
	point3f *out)
{
	/* retail passes the matrix on the stack (ret 4) while 0x142640, with the
	   same body, takes it in ecx: the parameter's address is taken here, and
	   the optimizer removes the indirection only after LTCG has chosen the
	   convention. Its callers' conventions (0x2104b0 ...) follow from it. */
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

// @retail 0x142640
vector3f *function_142640(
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

// @retail 0x142700
point3f *function_142700(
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

// @retail 0x1427f0
vector3f *function_1427f0(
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

inline bool function_a0190(vector3f const *vector);
__declspec(noinline) bool function_a0200(real a, real b);

static __forceinline real basis_dot_xzy_vertical(vector3f const *a, vector3f const *b)
{
	real result = a->i * b->i;
	real vertical = b->k;
	vertical *= a->k;
	result += vertical;
	real side = a->j;
	side *= b->j;
	result += side;
	return result;
}

static __forceinline real basis_dot_xyz(vector3f const *a, vector3f const *b)
{
	real result = a->i * b->i;
	real side = a->j;
	side *= b->j;
	result += side;
	result += a->k * b->k;
	return result;
}

// @retail 0x143120
bool function_143120(
	vector3f const *forward,
	vector3f const *left,
	vector3f const *up)
{
	return function_a0190(forward) &&
		function_a0190(left) &&
		function_a0190(up) &&
		function_a0200(basis_dot_xzy(forward, left), 0.f) &&
		function_a0200(basis_dot_xyz(left, up), 0.f) &&
		function_a0200(basis_dot_xzy_vertical(forward, up), 0.f);
}

inline void function_143250(unsigned long n, real const *a, real const *b, real *out);

/* out = the n x n matrix a times the vector b. The output comes last: at all three of retail's calls its address is
   set up before n, and a and b sit at [esp+4] and [esp+8] */
// @retail 0x143250
void function_143250(
	unsigned long n,
	real const *a,
	real const *b,
	real *out)
{
	unsigned long i, j;
	for (i = 0; i < n; i++)
	{
		out[i] = b[0] * a[i * n];
		for (j = 1; j < n; j++)
			out[i] = b[j] * a[i * n + j] + out[i];
	}
}

// Rotates the coefficients band by band: band 1 through the rotation's own 3x3 entries, then (order above 2) band 2
// and (order above 3) band 3 through 5x5 and 7x7 matrices built from products of those entries; 0x143250 applies
// each matrix. The r4 cube starts from its square ahead of the r3 cube and is scaled by r0 after it: retail
// multiplies the r3 cube first and still sums matrix[34]'s r3 term ahead of the r4 term, which only this order of
// first use gives.
// @retail 0x143600
real *function_143600(real *result, real const *rotation, real const *coefficients, unsigned long order)
{
	real matrix[49];
	real r0 = rotation[0];
	real r1 = rotation[1];
	real r2 = rotation[2];
	real r3 = rotation[3];
	real r4 = rotation[4];
	real r5 = rotation[5];
	real r6 = rotation[6];
	real r7 = rotation[7];
	real r8 = rotation[8];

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
	function_143250(3, matrix, coefficients + 1, result + 1);
	if (order <= 2)
		return result;
	{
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
		matrix[0] = r4 * r0 + r3 * r1;
		matrix[1] = 0.0f - r7 * r3 - r6 * r4;
		matrix[2] = s5_s15 * r7 * r6 * 0.2f;
		matrix[3] = 0.0f - r7 * r0 - r6 * r1;
		matrix[4] = r1 * r0 - r4 * r3;
		matrix[5] = 0.0f - r4 * r2 - r5 * r1;
		matrix[6] = r7 * r5 + r8 * r4;
		matrix[7] = s5_s15 * r8 * r7 * -0.2f;
		matrix[8] = r7 * r2 + r8 * r1;
		matrix[9] = r5 * r4 - r2 * r1;
		matrix[10] = (r5 * r2 * 0.13333334f - r3_r0 * 0.06666667f) * s5_s15 - r4_r1 * s5_s15 * 0.06666667f;
		matrix[11] = r6_r3 * s5_s15 * 0.06666667f - s5_s15 * r8 * r5 * 0.13333334f
			+ r7_r4 * s5_s15 * 0.06666667f;
		matrix[12] = r8 * r8 - r6_r6 * 0.5f - r7_r7 * 0.5f;
		matrix[13] = r6_r0 * s5_s15 * 0.06666667f - s5_s15 * r8 * r2 * 0.13333334f
			+ r7_r1 * s5_s15 * 0.06666667f;
		matrix[14] = s5_s15 * (r2 * r2) * 0.06666667f - (r5 * r5 * 0.06666667f + r0_r0 * 0.033333335f) * s5_s15
			- r1_r1 * s5_s15 * 0.033333335f + (r4_r4 + r3_r3) * s5_s15 * 0.033333335f;
		matrix[15] = 0.0f - r5 * r0 - r3 * r2;
		matrix[16] = r8 * r3 + r6 * r5;
		matrix[17] = s5_s15 * r8 * r6 * -0.2f;
		matrix[18] = r8 * r0 + r6 * r2;
		matrix[19] = r5 * r3 - r2 * r0;
		matrix[20] = r3_r0 - r4_r1;
		matrix[21] = r7_r4 - r6_r3;
		matrix[22] = r6_r6 * s5_s15 * 0.1f - r7_r7 * s5_s15 * 0.1f;
		matrix[23] = r7_r1 - r6_r0;
		matrix[24] = (r4_r4 + r0_r0) * 0.5f - r1_r1 * 0.5f - r3_r3 * 0.5f;
		function_143250(5, matrix, coefficients + 4, result + 4);
	}
	if (order <= 3)
		return result;
	{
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
		real r4_r4_r0 = r4_r4;
		real r3_r3_r0 = r3_r3 * r0;
		r4_r4_r0 *= r0;
		real r1_r1_r0 = r1_r1 * r0;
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
		function_143250(7, matrix, coefficients + 9, result + 9);
	}
	return result;
}
