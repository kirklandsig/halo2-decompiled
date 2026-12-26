// @flags /O2 /Ob1 /GL-
// These setters keep a body's transform and world centre of mass in sync.
// Keyframed bodies supply velocities to the solver and advance independently of its results.

#include "havok_motion_accessors.h"
#include "havok_components.h"
#include "havok_motion_integration.h"
#include <float.h>
#include <string.h>

struct c_transformed_point
{
	__m128 value;
	void transform(const void *matrix, const __m128 *point);
};
struct c_component_rotation
{
	hkVector4 value;
	void set(hkRotation const &);
};
inline __m128 havok_broadcast(float value)
{
	__m128 single = _mm_set_ss(value);
	return _mm_shuffle_ps(single,single,0);
}

// @retail 0x319740
void c_motion_dispatch::havok_motion_set_inverse_mass(float new_inverse_mass)
{
	local_centre_inverse_mass.m128_f32[3] = new_inverse_mass;
}

// @retail 0x319890
void c_motion_dispatch::store_linear_velocity(__m128 const *new_velocity)
{
	world_linear_velocity = *new_velocity;
}

// @retail 0x3198a0
void c_motion_dispatch::store_angular_velocity(__m128 const *new_velocity)
{
	world_angular_velocity = *new_velocity;
}

// A mass of zero also gives zero inverse mass.
// @retail 0x319700
void c_motion_dispatch::set_mass(float mass)
{
	float inverse;
	if (mass == 0.0f)
		inverse = 0.0f;
	else
		inverse = 1.0f / mass;
	havok_motion_set_inverse_mass(inverse);
}

// Solver kind 2 is shared with fixed bodies. Keyframed bodies supply their prescribed velocities,
// zero inverse mass and inertia, and identity axes. The solver record occupies 0x80 bytes.
// @retail 0x319430
void *c_havok_keyframed_motion::write_state(s_havok_motion_step const *step, __m128 const *gravity, s_havok_motion_output *out)
{
	__m128 zero = _mm_setzero_ps();
	out->kind = k_havok_solver_body_kind;
	out->rows[2] = zero;
	out->rows[3] = world_centre_and_fraction;
	out->rows[1] = world_angular_velocity;
	out->rows[0] = world_linear_velocity;
	out->rows[4] = zero;
	out->rows[5] = zero;
	out->rows[6] = zero;
	out->component(4, 0) = 1.0f;
	out->component(5, 1) = 1.0f;
	out->component(6, 2) = 1.0f;
	out->axes_already_local_byte = 1;
	return (char *)out + (long)sizeof(s_havok_motion_output);
}

// Moving the local centre preserves the inverse mass and the current sweep fraction.
// It also adds one million to the angular sweep distance stored with the previous centre.
// @retail 0x319750
void c_motion_dispatch::set_local_centre(__m128 const *local_centre)
{
	float &angular_sweep_distance = previous_centre_and_sweep.m128_f32[3];
	angular_sweep_distance += k_havok_direct_sweep_increment;
	float inverse_mass = local_centre_inverse_mass.m128_f32[3];
	local_centre_inverse_mass = *local_centre;
	local_centre_inverse_mass.m128_f32[3] = inverse_mass;
	float saved_sweep_fraction = world_centre_and_fraction.m128_f32[3];
	((c_transformed_point *)&world_centre_and_fraction)->transform(&transform_rotation, &local_centre_inverse_mass);
	world_centre_and_fraction.m128_f32[3] = saved_sweep_fraction;
}

// Moving the body directly resets both ends of the sweep to the new centre and clears the fraction.
// The angular sweep distance starts at the transformed centre's fourth component plus one million.
// @retail 0x3197a0
void c_motion_dispatch::store_position(__m128 const *new_position)
{
	transform_translation = *new_position;
	((c_transformed_point *)&world_centre_and_fraction)->transform(&transform_rotation, &local_centre_inverse_mass);
	previous_centre_and_sweep = world_centre_and_fraction;
	float &angular_sweep_distance = previous_centre_and_sweep.m128_f32[3];
	angular_sweep_distance += k_havok_direct_sweep_increment;
	world_centre_and_fraction.m128_f32[3] = 0.0f;
}

// @retail 0x3197f0
void c_motion_dispatch::set_rotation(__m128 const *orientation)
{
	previous_centre_and_sweep.m128_f32[3] += k_havok_direct_sweep_increment;
	rotation = *orientation;
	s_havok_query_transform *transform = (s_havok_query_transform *)&transform_rotation;
	((s_havok_motion_rotation_matrix *)&transform->rotation)->havok_rotation_from_quaternion(&rotation);
	// Both names refer to the same translation in the motion's transform.
	// The translation is stored back in place to match the original's code.
	_mm_store_ps(transform->translation.m128_f32, transform_translation);
	((c_transformed_point *)&world_centre_and_fraction)->transform(transform, &local_centre_inverse_mass);
	world_centre_and_fraction.m128_f32[3] = 0.0f;
}

// @retail 0x319840
void c_motion_dispatch::set_position_rotation(__m128 const *position, __m128 const *orientation)
{
	s_havok_query_transform *transform = (s_havok_query_transform *)&transform_rotation;
	previous_centre_and_sweep.m128_f32[3] += k_havok_direct_sweep_increment;
	rotation = *orientation;
	((s_havok_motion_rotation_matrix *)&transform->rotation)->havok_rotation_from_quaternion(&rotation);
	transform->translation = *position;
	((c_transformed_point *)&world_centre_and_fraction)->transform(transform, &local_centre_inverse_mass);
	world_centre_and_fraction.m128_f32[3] = 0.0f;
}

// Both entry points advance the pose from the prescribed velocities. Only read_state
// advances the solver cursor. The calculation expands in both places to match the original's code.
#define HAVOK_KEYFRAMED_INTEGRATE_POSE \
	previous_centre_and_sweep = world_centre_and_fraction; \
	havok_motion_as_vector(world_centre_and_fraction).add_mul( \
		havok_motion_broadcast_scalar(step->delta_time), world_linear_velocity); \
	havok_motion_as_vector(previous_centre_and_sweep)(3) = MOTION_UNROUNDED sweep_radius * step->delta_time \
		* havok_motion_as_vector(world_angular_velocity).xyz_length(); \
	{ \
		c_havok_rotation_quaternion omega, product; \
		havok_motion_as_vector(omega.vector).set_mul(havok_motion_broadcast_scalar(0.5f), world_angular_velocity); \
		omega.vector = _mm_and_ps(omega.vector, *(__m128 const *)g_havok_motion_xyz_mask); \
		product.havok_quaternion_multiply(omega, *(c_havok_rotation_quaternion const *)&rotation); \
		rotation = _mm_add_ps(rotation, _mm_mul_ps(havok_motion_broadcast_scalar(step->delta_time), product.vector)); \
		((s_havok_rotation_quaternion *)&rotation)->havok_quaternion_normalize(); \
	} \
	transform_rotation.havok_rotation_from_quaternion(&rotation); \
	{ \
		s_havok_quaternion_rotated_vector rotated; \
		rotated.havok_quaternion_rotate_vector(*(s_havok_quaternion const *)&rotation, \
			*(s_havok_quaternion_rotated_vector const *)&local_centre_inverse_mass); \
		transform_translation = _mm_sub_ps(world_centre_and_fraction, rotated.v); \
	} \
	havok_motion_as_vector(world_centre_and_fraction)(3) = 1.0f;

// @retail 0x3195d0
void c_havok_keyframed_motion::integrate(s_havok_motion_step const *step)
{
	HAVOK_KEYFRAMED_INTEGRATE_POSE
}

// @retail 0x319490
void const *c_havok_keyframed_motion::read_state(s_havok_motion_step const *step, float scale, s_havok_solver_motion_result const *result)
{
	HAVOK_KEYFRAMED_INTEGRATE_POSE
	return (char *)result + (long)sizeof(s_havok_motion_output);
}
#undef HAVOK_KEYFRAMED_INTEGRATE_POSE
