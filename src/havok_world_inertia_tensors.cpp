// @flags /O2 /GL-
#include "havok_diagonal_motion.h"
// Havok (third-party physics library): an object's rotated diagonal matrix,
// R * D * R^T, and the same with the diagonal's reciprocals.
#include <xmmintrin.h>

static inline __m128 havok_inertia_broadcast_diagonal(float value)
{
	__m128 v = _mm_set_ss(value);
	return _mm_shuffle_ps(v, v, 0);
}

// the declarations the called rotation functions use (src/havok_rotation_product_transposed.cpp)
struct hkVector4
{
	__m128 value;
};

struct hkRotation
{
	hkVector4 m_col0;
	hkVector4 m_col1;
	hkVector4 m_col2;
};

struct s_havok_rotation_matrix
{
	hkRotation columns;

	void havok_rotation_multiply_by_transpose(hkRotation const *arg_0, hkRotation const *arg_1);
	void havok_tensor_turn_by_rotation(hkRotation const *arg_0);
};

struct s_havok_principal_inverse_inertia
{
	__m128 value;
	float &operator[](int i) { return value.m128_f32[i]; }
	float const &operator[](int i) const { return value.m128_f32[i]; }
};
class c_havok_world_inertia_view
{
public:
	char unknown0[0x2c];
	float inverse_mass;
	char unknown30[0x40];
	__m128 balance_point;
	hkRotation rotation;
	char unknownb0[0x30];
	s_havok_principal_inverse_inertia diagonal;
	__m128 force;
	__m128 torque;

	void havok_motion_get_world_inverse_inertia(s_havok_rotation_matrix *out) const;
	void havok_motion_get_world_inertia(s_havok_rotation_matrix *out) const;
};

// Turns the inverse inertia of a body from its own axes to world axes.
// @retail 0x31ab80
void c_havok_world_inertia_view::havok_motion_get_world_inverse_inertia(s_havok_rotation_matrix *out) const
{
	hkRotation scaled;
	scaled.m_col0.value = _mm_mul_ps(havok_inertia_broadcast_diagonal(diagonal[0]), rotation.m_col0.value);
	scaled.m_col1.value = _mm_mul_ps(havok_inertia_broadcast_diagonal(diagonal[1]), rotation.m_col1.value);
	scaled.m_col2.value = _mm_mul_ps(havok_inertia_broadcast_diagonal(diagonal[2]), rotation.m_col2.value);
	out->havok_rotation_multiply_by_transpose(&scaled, &rotation);
}

// Rebuilds the inertia of a body from its inverse and turns it from its own axes to world axes.
// @retail 0x31ac20
// the diagonal's reciprocals, written into the three rows of the matrix: the
// elements are written through float pointers, so the compiler keeps retail's
// order of the two stores at the end
void c_havok_world_inertia_view::havok_motion_get_world_inertia(s_havok_rotation_matrix *out) const
{
	hkRotation *rows = &out->columns;
	float x = 1.0f / diagonal[0];
	float y = 1.0f / diagonal[1];
	float z = 1.0f / diagonal[2];
	rows->m_col0.value = _mm_setzero_ps();
	rows->m_col1.value = _mm_setzero_ps();
	rows->m_col2.value = _mm_setzero_ps();
	float *first_row = (float *)&rows->m_col0.value;
	float *second_row = (float *)&rows->m_col1.value;
	float *r2 = (float *)&rows->m_col2.value;
	first_row[0] = x;
	second_row[1] = y;
	r2[2] = z;
	out->havok_tensor_turn_by_rotation(&rotation);
}

// Store inverse mass both in the motion prefix and the diagonal vector.
// @retail 0x31ac80
void c_havok_diagonal_inertia_motion::havok_motion_set_inverse_mass(float value)
{
	inverse_mass = value;
	diagonal[3] = value;
}
// @retail 0x31aca0
void c_havok_diagonal_inertia_motion::add_force(__m128 const &value)
{
	force = _mm_add_ps(force, value);
}
// @retail 0x31ad50
void c_havok_diagonal_inertia_motion::add_torque(__m128 const &value)
{
	torque = _mm_add_ps(torque,value);
	torque.m128_f32[3] = 1.0f;
}
// @retail 0x31adf0
void c_havok_diagonal_inertia_motion::set_inertia_diagonal(hkRotation const &value)
{
	float x = 1.0f / value.m_col0.value.m128_f32[0];
	float y = 1.0f / value.m_col1.value.m128_f32[1];
	float z = 1.0f / value.m_col2.value.m128_f32[2];
	float mass = diagonal[3];
	diagonal[0]=x;
	diagonal[1]=y;
	diagonal[2]=z;
	diagonal[3]=mass;
}
// @retail 0x31ae40
void c_havok_diagonal_inertia_motion::set_inverse_diagonal(hkRotation const &value)
{
	float mass=diagonal[3];
	float z=value.m_col2.value.m128_f32[2];
	float y=value.m_col1.value.m128_f32[1];
	float x=value.m_col0.value.m128_f32[0];
	diagonal[0]=x;
	diagonal[1]=y;
	diagonal[2]=z;
	diagonal[3]=mass;
}

void c_havok_diagonal_inertia_motion::get_inverse_inertia(__m128 *out) const
{
	((c_havok_world_inertia_view const *)this)->havok_motion_get_world_inertia((s_havok_rotation_matrix *)out);
}


void c_havok_diagonal_inertia_motion::inverse_inertia_world(__m128 *out) const
{
	((c_havok_world_inertia_view const *)this)->havok_motion_get_world_inverse_inertia((s_havok_rotation_matrix *)out);
}
