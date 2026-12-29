// @flags /O2 /GL-
// Fixed bodies supply zero velocities and inverse inertia to the physics solver.
// Keyframed bodies, which follow prescribed velocities and ignore forces, supply the same zero inertia.
// Both can save the dynamic motion they replace so the body can resume it later.
// set_source copies its sweep but keeps inverse mass at zero. The sweep records the center's
// path, the distance swept by rotation and the fraction of the step completed.
#include "physlib_motion_accessors.h"
#include "layout_checks.h"

inline void physlib_fixed_motion_clear_rows(__m128 *rows, __m128 zero)
{
	rows[0] = zero;
	rows[1] = zero;
	rows[2] = zero;
}

// Writes three zero rows for the body's local inertia matrix.
// Keyframed and fixed bodies use the same zero matrix for inertia and inverse inertia
// in both local and world space.
// @retail 0x31a750
__forceinline void c_physlib_keyframed_motion::inertia(__m128 *rows) const
{
	__m128 zero = _mm_setzero_ps();
	_mm_store_ps(rows[0].m128_f32, zero);
	_mm_store_ps(rows[1].m128_f32, zero);
	_mm_store_ps(rows[2].m128_f32, zero);
}

// Writes a fixed body's record for the solver and returns the address of the next record.
// All motions use k_physlib_solver_body_kind to distinguish a body record from the end of the list.
// A fixed body clears all seven rows. Clearing the third row first matches the original code.
// @retail 0x31a770
void *c_physlib_fixed_motion::write_state(s_physlib_motion_step const *step, __m128 const *gravity, s_physlib_motion_output *out)
{
	__m128 zero = _mm_setzero_ps();
	out->kind = k_physlib_solver_body_kind;
	out->rows[2] = zero;
	out->rows[0] = zero;
	out->rows[1] = zero;
	physlib_fixed_motion_clear_rows(&out->rows[3], zero);
	out->rows[6] = zero;
	return (char *)out + (long)sizeof(s_physlib_motion_output);
}

// Reading and writing must advance by the same 128 bytes even though no velocity is applied.
CHECK_SIZE(s_physlib_motion_output, 0x80);

// Skips the result without moving the body and returns the next record.
void const *c_physlib_fixed_motion::read_state(s_physlib_motion_step const *step, float scale, s_physlib_solver_motion_result const *result)
{
	return next_result(step, scale, (char const *)result);
}

// Saves the body's dynamic motion and copies its centers and sweep radius into the keyframed motion.
// The body owns the saved motion. Clearing the source leaves the copied values in place.
// @retail 0x31a7b0
void c_physlib_keyframed_motion::set_source(c_motion_dispatch *new_source)
{
	saved_dynamic_motion = new_source;
	if (new_source)
	{
		sweep_radius = new_source->sweep_radius;
		local_centre_inverse_mass = new_source->local_centre_inverse_mass;
		inverse_mass = 0.0f;
		world_centre_and_fraction = new_source->world_centre_and_fraction;
		previous_centre_and_sweep = new_source->previous_centre_and_sweep;
	}
}

void c_physlib_keyframed_motion::inertia_in_world_space(__m128 *rows) const
{
	c_physlib_keyframed_motion::inertia(rows);
}

void c_physlib_keyframed_motion::inverse_inertia_local(__m128 *rows) const
{
	c_physlib_keyframed_motion::inertia(rows);
}

void c_physlib_keyframed_motion::inverse_inertia_world(__m128 *rows) const
{
	c_physlib_keyframed_motion::inertia(rows);
}
