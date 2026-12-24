// @flags /O2 /GL-
// Havok (third-party physics library): cleared matrices and copying a
// source's state.
#include "havok_motion_accessors.h"

inline void havok_fixed_motion_clear_rows(__m128 *rows, __m128 zero)
{
	rows[0] = zero;
	rows[1] = zero;
	rows[2] = zero;
}

// @retail 0x31a750
__forceinline void c_havok_keyframed_motion::inertia(__m128 *rows) const
{
	__m128 zero = _mm_setzero_ps();
	_mm_store_ps((float *)&rows[0], zero);
	_mm_store_ps((float *)&rows[1], zero);
	_mm_store_ps((float *)&rows[2], zero);
}

// clears the state: the kind, then the seven rows of zeros, the third row
// first, as retail has them
// @retail 0x31a770
void *c_havok_fixed_motion::write_state(s_havok_motion_step const *, __m128 const *, s_havok_motion_output *out)
{
	__m128 zero = _mm_setzero_ps();
	out->kind = 2;
	out->rows[2] = zero;
	out->rows[0] = zero;
	out->rows[1] = zero;
	havok_fixed_motion_clear_rows(&out->rows[3], zero);
	out->rows[6] = zero;
	return (char *)out + 0x80;
}

// The fixed motion writes one 0x80-byte result and advances past that
// same record when reading it. The reader has no velocity to apply.
typedef char assert_fixed_motion_result_size[(sizeof(s_havok_motion_output) == 0x80) ? 1 : -1];

void const *c_havok_fixed_motion::read_state(s_havok_motion_step const *step, float scale, s_havok_sphere_solver_result const *result)
{
	return next_result(step, scale, (char const *)result);
}

// @retail 0x31a7b0
void c_havok_keyframed_motion::set_source(c_havok_keyframed_motion *new_source)
{
	source = new_source;
	if (new_source)
	{
		sweep_radius = new_source->sweep_radius;
		local_centre_inverse_mass = new_source->local_centre_inverse_mass;
		local_centre_inverse_mass.m128_f32[3] = 0.0f;
		world_centre_and_fraction = new_source->world_centre_and_fraction;
		previous_centre_and_sweep = new_source->previous_centre_and_sweep;
	}
}

void c_havok_keyframed_motion::get_inverse_inertia(__m128 *rows) const
{
	c_havok_keyframed_motion::inertia(rows);
}

void c_havok_keyframed_motion::inertia_world(__m128 *rows) const
{
	c_havok_keyframed_motion::inertia(rows);
}

void c_havok_keyframed_motion::inverse_inertia_world(__m128 *rows) const
{
	c_havok_keyframed_motion::inertia(rows);
}
