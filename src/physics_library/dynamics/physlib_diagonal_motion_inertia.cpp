// @flags /O2 /GL-
// These methods set inverse mass and inertia, compute both inertia matrices in world coordinates
// and accumulate force and torque separately for the next velocity update.
// A moment of inertia is the resistance to turning about an axis. The principal moments are those about the
// body's own axes. A body's diagonal stores the inverses of these three moments and the inverse mass.
// An inertia tensor is the 3x3 matrix that holds the moments. In body coordinates it is a diagonal matrix D.
// In world coordinates it is R * D * R^T, where R is the body's rotation.
// Forces and torques add up here until the next update. A force beside the center of mass also gives a torque.
#include "physlib_diagonal_motion.h"
#include "physlib_shuffle_orders.h"
#include "physlib_constraint_builders.h"
#include "physlib_motion_force_view.h"

// Repeats one diagonal entry across the four lanes that scale a rotation column.
static inline __m128 physlib_inertia_broadcast_diagonal(float value)
{
	__m128 single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_physlib_splat_x);
}

struct s_physlib_principal_inverse_inertia
{
	__m128 value;
	float &operator[](int index)
	{
		return value.m128_f32[index];
	}
	float const &operator[](int index) const
	{
		return value.m128_f32[index];
	}
};

// This view of c_physlib_diagonal_inertia_motion reads the rotation as three columns.
class c_physlib_world_inertia_view
{
public:
	char header_and_local_centre_xyz[0x2c];
	float inverse_mass;
	char orientation_velocities_and_sweep[0x40];
	__m128 world_centre_and_fraction;
	s_physlib_rotation rotation;
	char translation_and_saved_velocities[0x30];
	s_physlib_principal_inverse_inertia diagonal;
	__m128 force;
	__m128 torque;

	void physlib_motion_get_world_inverse_inertia(s_physlib_rotation_matrix *out) const;
	void physlib_motion_get_world_inertia(s_physlib_rotation_matrix *out) const;
};

// Writes the inverse inertia matrix in world coordinates.
// Scaling the rotation columns by the inverse moments forms R * D^-1 without building a diagonal matrix.
// @retail 0x31ab80
void c_physlib_world_inertia_view::physlib_motion_get_world_inverse_inertia(s_physlib_rotation_matrix *out) const
{
	s_physlib_rotation scaled;
	scaled.m_col0.m_quad = _mm_mul_ps(physlib_inertia_broadcast_diagonal(diagonal[0]), rotation.m_col0.m_quad);
	scaled.m_col1.m_quad = _mm_mul_ps(physlib_inertia_broadcast_diagonal(diagonal[1]), rotation.m_col1.m_quad);
	scaled.m_col2.m_quad = _mm_mul_ps(physlib_inertia_broadcast_diagonal(diagonal[2]), rotation.m_col2.m_quad);
	out->physlib_rotation_multiply_by_transpose(&scaled, &rotation);
}

// Writes the inertia matrix in world coordinates.
// The reciprocals recover the principal moments before the tensor rotates into world space.
// @retail 0x31ac20
void c_physlib_world_inertia_view::physlib_motion_get_world_inertia(s_physlib_rotation_matrix *out) const
{
	s_physlib_rotation *columns = &out->columns;
	float x = 1.0f / diagonal[0];
	float y = 1.0f / diagonal[1];
	float z = 1.0f / diagonal[2];
	columns->m_col0.m_quad = _mm_setzero_ps();
	columns->m_col1.m_quad = _mm_setzero_ps();
	columns->m_col2.m_quad = _mm_setzero_ps();
	// The float pointers keep the last two stores in the same order as the original's code.
	float *first_column = (float *)&columns->m_col0.m_quad;
	float *second_column = (float *)&columns->m_col1.m_quad;
	float *third_column = (float *)&columns->m_col2.m_quad;
	first_column[0] = x;
	second_column[1] = y;
	third_column[2] = z;
	out->physlib_tensor_turn_by_rotation(&rotation);
}

// Store inverse mass in both places that use it. The integrator reads it from the motion.
// The solver gets it in the fourth component of the inverse inertia vector.
// @retail 0x31ac80
void c_physlib_diagonal_inertia_motion::physlib_motion_set_inverse_mass(float new_inverse_mass)
{
	inverse_mass = new_inverse_mass;
	diagonal[k_physlib_inverse_mass_lane] = new_inverse_mass;
}

// Adds to the force waiting for the next velocity update.
// @retail 0x31aca0
void c_physlib_diagonal_inertia_motion::add_force(__m128 const &added_force)
{
	force = _mm_add_ps(force, added_force);
}

// Add torque for the next velocity update and mark it as pending.
// The integrator tests the fourth component to see whether it has torque to apply.
// @retail 0x31ad50
void c_physlib_diagonal_inertia_motion::add_torque(__m128 const &added_torque)
{
	torque = _mm_add_ps(torque, added_torque);
	torque.m128_f32[k_physlib_pending_torque_lane] = 1.0f;
}

// Store the reciprocals of the three diagonal entries of the body's inertia matrix.
// Both diagonal setters ignore off-diagonal terms and preserve inverse mass.
// @retail 0x31adf0
void c_physlib_diagonal_inertia_motion::set_inertia_diagonal(s_physlib_rotation const &inertia_tensor)
{
	float inverse_x = 1.0f / inertia_tensor.m_col0.m_quad.m128_f32[0];
	float inverse_y = 1.0f / inertia_tensor.m_col1.m_quad.m128_f32[1];
	float inverse_z = 1.0f / inertia_tensor.m_col2.m_quad.m128_f32[2];
	float saved_inverse_mass = diagonal[k_physlib_inverse_mass_lane];
	diagonal[0] = inverse_x;
	diagonal[1] = inverse_y;
	diagonal[2] = inverse_z;
	diagonal[k_physlib_inverse_mass_lane] = saved_inverse_mass;
}

// Copies the three inverse moments from the local matrix without changing inverse mass.
// @retail 0x31ae40
void c_physlib_diagonal_inertia_motion::set_inverse_diagonal(s_physlib_rotation const &inverse_inertia_tensor)
{
	float saved_inverse_mass = diagonal[k_physlib_inverse_mass_lane];
	float inverse_z = inverse_inertia_tensor.m_col2.m_quad.m128_f32[2];
	float inverse_y = inverse_inertia_tensor.m_col1.m_quad.m128_f32[1];
	float inverse_x = inverse_inertia_tensor.m_col0.m_quad.m128_f32[0];
	diagonal[0] = inverse_x;
	diagonal[1] = inverse_y;
	diagonal[2] = inverse_z;
	diagonal[k_physlib_inverse_mass_lane] = saved_inverse_mass;
}

// Writes the world inertia matrix into three vectors, one per column.
void c_physlib_diagonal_inertia_motion::inertia_in_world_space(__m128 *out) const
{
	((c_physlib_world_inertia_view const *)this)->physlib_motion_get_world_inertia((s_physlib_rotation_matrix *)out);
}

// Writes the inverse world inertia matrix in the same column layout.
void c_physlib_diagonal_inertia_motion::inverse_inertia_world(__m128 *out) const
{
	((c_physlib_world_inertia_view const *)this)->physlib_motion_get_world_inverse_inertia((s_physlib_rotation_matrix *)out);
}

// Accumulate a force at a world point and its torque about the center of mass.
// The torque is the cross product of the arm from the center to the point and the force.
// The fourth component tells the next velocity update to apply the accumulated torque.
// @retail 0x31acd0
void c_physlib_motion_force_view::add_force_at(__m128 const &added_force, __m128 const &point)
{
	force = _mm_add_ps(force, added_force);
	__m128 const arm = _mm_sub_ps(point, world_centre_and_fraction);
	__m128 const applied = added_force;
	__m128 const moment = _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(arm, arm, k_shuffle_yzx), _mm_shuffle_ps(applied, applied, k_shuffle_zxy)),
		_mm_mul_ps(_mm_shuffle_ps(arm, arm, k_shuffle_zxy), _mm_shuffle_ps(applied, applied, k_shuffle_yzx)));
	torque = _mm_add_ps(torque, moment);
	physlib_motion_as_vector(torque)(k_physlib_pending_torque_lane) = 1.0f;
}

// Adds a force at a world point through the view that holds both force and torque.
void c_physlib_diagonal_inertia_motion::add_force_at(__m128 const &added_force, __m128 const &point)
{
	((c_physlib_motion_force_view *)this)->add_force_at(added_force, point);
}
