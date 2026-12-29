// @flags /O2 /GL-
// The physics library combines the volume, mass, center of mass and inertia of parts in a common frame.
#include <xmmintrin.h>
#include "physlib_matrix_compare.h"
#include "physlib_constraint_builders.h"
#include "physlib_matrix_add.h"
#include "physlib_mass_and_inertia.h"

// The inertia tensor describes resistance to rotation. Indices name the row then the column.
// The point mass calculation skips the fourth float of each column.
enum
{
	k_physlib_inertia_xx = 0, k_physlib_inertia_yx = 1, k_physlib_inertia_zx = 2,
	k_physlib_inertia_xy = 4, k_physlib_inertia_yy = 5, k_physlib_inertia_zy = 6,
	k_physlib_inertia_xz = 8, k_physlib_inertia_yz = 9, k_physlib_inertia_zz = 10
};

enum e_physlib_mass_result
{
	_physlib_mass_result_ok = 0,
	_physlib_mass_result_failure = 1
};

// Adds the inertia of a point mass to a 3x3 tensor. Adding a part's whole mass at the offset of its center
// shifts the part's tensor from its own center to the combined one.
// The point is an offset from the origin of the tensor. Each column occupies four floats.
// @retail 0x2db9e0
void __cdecl physlib_inertia_add_point_mass(float const *point, float mass, float *inertia)
{
	inertia[k_physlib_inertia_xx] += (point[1] * point[1] + point[2] * point[2]) * mass;
	inertia[k_physlib_inertia_yy] += (point[0] * point[0] + point[2] * point[2]) * mass;
	inertia[k_physlib_inertia_zz] += (point[0] * point[0] + point[1] * point[1]) * mass;
	inertia[k_physlib_inertia_yx] -= mass * point[0] * point[1];
	inertia[k_physlib_inertia_xy] = inertia[k_physlib_inertia_yx];
	inertia[k_physlib_inertia_zy] -= mass * point[2] * point[1];
	inertia[k_physlib_inertia_yz] = inertia[k_physlib_inertia_zy];
	inertia[k_physlib_inertia_xz] -= mass * point[0] * point[2];
	inertia[k_physlib_inertia_zx] = inertia[k_physlib_inertia_xz];
}

static inline __m128 physlib_vector_repeat_mass(float value)
{
	__m128 single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_physlib_splat_x);
}

// Finds the mass-weighted center and sums the tensors after rotating and shifting each to that center.
// Returns zero on success, or one without writing the result if total mass is zero or negative.
// The point mass helper comes first to match the original's code.
// @retail 0x2dba80
long __cdecl physlib_parts_sum_mass_and_inertia(s_physics_mass_array const *array, s_physics_mass *result)
{
	__m128 center = _mm_setzero_ps();
	float total_mass = 0.0f;
	float total_volume = 0.0f;
	for (int index = 0; index < array->size; index++)
	{
		c_transformed_point centre_in_common_frame;
		centre_in_common_frame.transform(&array->data[index].transform, &array->data[index].mass.center.m_quad);
		center = _mm_add_ps(center, _mm_mul_ps(physlib_vector_repeat_mass(array->data[index].mass.mass), centre_in_common_frame.value));
		total_mass += array->data[index].mass.mass;
		total_volume += array->data[index].mass.volume;
	}
	if (total_mass <= 0.0f)
	{
		return _physlib_mass_result_failure;
	}
	center = _mm_mul_ps(physlib_vector_repeat_mass(1.0f / total_mass), center);
	result->center.m_quad = center;
	result->mass = total_mass;
	result->volume = total_volume;

	// The matrix add operation treats both tensors as three four-lane columns.
	c_physlib_matrix_sum *sum = (c_physlib_matrix_sum *)&result->inertia;
	// This form stands to match the original's code.
	sum->columns[0] = _mm_setzero_ps();
	sum->columns[1] = _mm_setzero_ps();
	sum->columns[2] = _mm_setzero_ps();
	for (int part = 0; part < array->size; part++)
	{
		s_physlib_rotation_matrix inertia;
		inertia.columns.m_col0.m_quad = array->data[part].mass.inertia.m_col0.m_quad;
		inertia.columns.m_col1.m_quad = array->data[part].mass.inertia.m_col1.m_quad;
		inertia.columns.m_col2.m_quad = array->data[part].mass.inertia.m_col2.m_quad;
		inertia.physlib_tensor_turn_by_rotation(&array->data[part].transform.m_rotation);

		// Shift the rotated tensor from this part's center to the combined center of mass.
		c_transformed_point offset;
		offset.transform(&array->data[part].transform, &array->data[part].mass.center.m_quad);
		offset.value = _mm_sub_ps(offset.value, center);
		physlib_inertia_add_point_mass(offset.value.m128_f32, array->data[part].mass.mass,
			inertia.columns.m_col0.m_quad.m128_f32);
		sum->add(*(c_physlib_matrix_sum const *)&inertia);
	}
	return _physlib_mass_result_ok;
}
