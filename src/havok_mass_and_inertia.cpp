// @flags /O2 /GL-
// Havok combines the volume, mass, centre of mass and inertia of parts in a common frame.
#include <xmmintrin.h>
#include "havok_mass_and_inertia.h"

enum e_havok_mass_result
{
	_havok_mass_result_ok = 0,
	_havok_mass_result_failure = 1
};

// The point is an offset from the origin of the 3x3 tensor. Each column occupies four floats.
// @retail 0x2db9e0
void __cdecl havok_inertia_add_point_mass(float const *point, float mass, float *inertia)
{
	inertia[0] += (point[1] * point[1] + point[2] * point[2]) * mass;
	inertia[5] += (point[0] * point[0] + point[2] * point[2]) * mass;
	inertia[10] += (point[0] * point[0] + point[1] * point[1]) * mass;
	inertia[1] -= mass * point[0] * point[1];
	inertia[4] = inertia[1];
	inertia[6] -= mass * point[2] * point[1];
	inertia[9] = inertia[6];
	inertia[8] -= mass * point[0] * point[2];
	inertia[2] = inertia[8];
}

struct hkRotation;

struct c_transformed_point
{
	__m128 value;
	void transform(const void *matrix, const __m128 *point);
};

struct s_havok_rotation_matrix
{
	__m128 columns[3];
	// Express the tensor in the new frame by computing R * M * R^T.
	void havok_tensor_turn_by_rotation(hkRotation const *rotation);
};

class c_havok_matrix_sum
{
public:
	__m128 rows[3];

	void add(const c_havok_matrix_sum &other);
};

struct s_physics_mass
{
	float volume;
	float mass;
	char unknown08[8];
	__m128 center;
	__m128 inertia[3];
};

struct s_physics_mass_entry
{
	s_physics_mass mass;
	// Passing rotation to transform also supplies the translation in the fourth column.
	__m128 rotation[3];
	__m128 translation;
};

struct s_physics_mass_array
{
	s_physics_mass_entry *data;
	long size;
	long capacity;
};

static inline __m128 havok_vector_repeat_mass(float value)
{
	__m128 single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

// Find the mass-weighted centre, then rotate each tensor and shift it to that centre.
// Return failure without writing the result if total mass is zero or negative.
// The point mass helper comes first to match the original's code.
// @retail 0x2dba80
long __cdecl havok_parts_sum_mass_and_inertia(s_physics_mass_array const *array, s_physics_mass *result)
{
	__m128 center = _mm_setzero_ps();
	float total_mass = 0.0f;
	float total_volume = 0.0f;
	for (int index = 0; index < array->size; index++)
	{
		c_transformed_point centre_in_common_frame;
		centre_in_common_frame.transform(array->data[index].rotation, &array->data[index].mass.center);
		center = _mm_add_ps(center, _mm_mul_ps(havok_vector_repeat_mass(array->data[index].mass.mass), centre_in_common_frame.value));
		total_mass += array->data[index].mass.mass;
		total_volume += array->data[index].mass.volume;
	}
	if (total_mass <= 0.0f)
	{
		return _havok_mass_result_failure;
	}
	center = _mm_mul_ps(havok_vector_repeat_mass(1.0f / total_mass), center);
	result->center = center;
	result->mass = total_mass;
	result->volume = total_volume;

	c_havok_matrix_sum *sum = (c_havok_matrix_sum *)result->inertia;
	sum->rows[0] = _mm_setzero_ps();
	sum->rows[1] = _mm_setzero_ps();
	sum->rows[2] = _mm_setzero_ps();
	for (int part = 0; part < array->size; part++)
	{
		s_havok_rotation_matrix inertia;
		inertia.columns[0] = array->data[part].mass.inertia[0];
		inertia.columns[1] = array->data[part].mass.inertia[1];
		inertia.columns[2] = array->data[part].mass.inertia[2];
		inertia.havok_tensor_turn_by_rotation((hkRotation const *)array->data[part].rotation);

		// Shift the rotated tensor from this part's centre to the combined centre of mass.
		c_transformed_point offset;
		offset.transform(array->data[part].rotation, &array->data[part].mass.center);
		offset.value = _mm_sub_ps(offset.value, center);
		havok_inertia_add_point_mass((float const *)&offset, array->data[part].mass.mass, (float *)&inertia);
		sum->add(*(c_havok_matrix_sum const *)&inertia);
	}
	return _havok_mass_result_ok;
}
