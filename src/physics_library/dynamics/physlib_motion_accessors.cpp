// @flags /O2 /Ob1 /GL-
// The setters that all rigid body motions inherit, for mass, velocities and pose, and the step of a
// keyframed motion. A pose change keeps the body transform and world center of mass in sync. The sweep
// tracks the center and angular travel over a step.
// Keyframed bodies follow prescribed velocities. write_state supplies them to the solver.
// integrate and read_state advance the pose independently of the solver's results.

#include "physlib_motion_accessors.h"
#include "physlib_components.h"
#include "physlib_motion_integration.h"
#include "physlib_query_transform.h"
#include "physlib_quaternions.h"
#include "float_rounding.h"
#include <float.h>
#include <string.h>

// The last three rows of a solver body record are the three axes.
enum
{
	_solver_axis_x_row = 4,
	_solver_axis_y_row = 5,
	_solver_axis_z_row = 6
};

// Copy the scalar in the first lane to all four lanes.
// No function in this file uses this helper. They use physlib_motion_broadcast_scalar instead.
inline __m128 physlib_broadcast(float value)
{
	__m128 single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_physlib_splat_x);
}

// Stores the inverse mass directly.
// @retail 0x319740
void c_motion_dispatch::physlib_motion_set_inverse_mass(float new_inverse_mass)
{
	inverse_mass = new_inverse_mass;
}

// Stores the linear velocity in world units per second.
// @retail 0x319890
void c_motion_dispatch::store_linear_velocity(__m128 const *new_velocity)
{
	world_linear_velocity = *new_velocity;
}

// Stores the angular velocity about the world axes in radians per second.
// @retail 0x3198a0
void c_motion_dispatch::store_angular_velocity(__m128 const *new_velocity)
{
	world_angular_velocity = *new_velocity;
}

// Stores the reciprocal of the mass. A mass of zero also gives zero inverse mass.
// @retail 0x319700
void c_motion_dispatch::set_mass(float mass)
{
	float inverse;
	if (mass == 0.0f)
		inverse = 0.0f;
	else
		inverse = 1.0f / mass;
	physlib_motion_set_inverse_mass(inverse);
}

// Write the keyframed body's solver record and return the address of the next record.
// Supply the prescribed velocities, center, zero inverse mass and inertia, and identity axes.
// The kind identifies a body record in the solver buffer. All motion types use it.
// @retail 0x319430
void *c_physlib_keyframed_motion::write_state(s_physlib_motion_step const *step, __m128 const *gravity, s_physlib_motion_output *out)
{
	__m128 zero = _mm_setzero_ps();
	out->kind = k_physlib_solver_body_kind;
	out->inverse_inertia = zero;
	out->centre = world_centre_and_fraction;
	out->angular_velocity = world_angular_velocity;
	out->linear_velocity = world_linear_velocity;
	out->axes.rows[0] = zero;
	out->axes.rows[1] = zero;
	out->axes.rows[2] = zero;
	// The axes are rows 4 to 6 of the record. Ones on their diagonal make them the identity.
	out->component(_solver_axis_x_row, 0) = 1.0f;
	out->component(_solver_axis_y_row, 1) = 1.0f;
	out->component(_solver_axis_z_row, 2) = 1.0f;
	out->uses_world_angular_axes_byte = 1;
	return (char *)out + (long)sizeof(s_physlib_motion_output);
}

// These setters call c_transformed_point directly on the world point's single vector.
// The inline c_motion_point wrapper is defined only in physlib_motion_state_copy.cpp.

// Set the local center of mass and recompute its world position.
// Preserve the inverse mass and the current sweep fraction.
// Add one million to the angular sweep distance stored with the previous center.
// The other pose setters do the same. A pair of convex shapes subtracts this distance from its cached gap
// and skips the search while a gap remains. The large number uses up the gap, so the pair searches again.
// See physlib_convex_query_cached_contact.
// @retail 0x319750
void c_motion_dispatch::set_local_centre(__m128 const *local_centre)
{
	// The reference is part of the form that matches the original's code.
	float &sweep_distance = angular_sweep_distance;
	sweep_distance += k_physlib_direct_sweep_increment;
	float saved_inverse_mass = inverse_mass;
	local_centre_inverse_mass = *local_centre;
	inverse_mass = saved_inverse_mass;
	float saved_sweep_fraction = sweep_fraction;
	((c_transformed_point *)&point_in_world)->transform(&transform, &local_centre_inverse_mass);
	sweep_fraction = saved_sweep_fraction;
}

// Set the position of the body origin and recompute the world center of mass.
// Reset both ends of the sweep to the new center and clear the fraction.
// The angular sweep distance starts at the transformed center's fourth component plus one million.
// @retail 0x3197a0
void c_motion_dispatch::store_position(__m128 const *new_position)
{
	transform_translation = *new_position;
	((c_transformed_point *)&point_in_world)->transform(&transform, &local_centre_inverse_mass);
	previous_centre_and_sweep = world_centre_and_fraction;
	// The reference is part of the form that matches the original's code.
	float &sweep_distance = angular_sweep_distance;
	sweep_distance += k_physlib_direct_sweep_increment;
	sweep_fraction = 0.0f;
}

// Set the body's orientation while keeping its origin in place.
// Recompute the world center of mass, clear the sweep fraction and add one million
// to the angular sweep distance.
// @retail 0x3197f0
void c_motion_dispatch::set_rotation(__m128 const *orientation)
{
	angular_sweep_distance += k_physlib_direct_sweep_increment;
	rotation = *orientation;
	c_motion_transform *transform = &this->transform;
	transform_rotation.physlib_rotation_from_quaternion(&rotation);
	// Both names refer to the same translation in the motion's transform.
	// The translation is stored back in place to match the original's code.
	_mm_store_ps(transform->position.m128_f32, transform_translation);
	((c_transformed_point *)&point_in_world)->transform(transform, &local_centre_inverse_mass);
	sweep_fraction = 0.0f;
}

// Set the body's position and orientation together and recompute its world center of mass.
// Keep the previous center coordinates, clear the sweep fraction and add one million
// to the angular sweep distance.
// @retail 0x319840
void c_motion_dispatch::set_position_rotation(__m128 const *position, __m128 const *orientation)
{
	// This query view covers the same storage as this->transform, which contains
	// transform_rotation and transform_translation together.
	// This form stands to match the original's code.
	s_physlib_query_transform *transform = (s_physlib_query_transform *)&transform_rotation;
	angular_sweep_distance += k_physlib_direct_sweep_increment;
	rotation = *orientation;
	// transform->rotation is this->transform_rotation. The cast restores its matrix type
	// so it can build the rotation columns from the quaternion.
	// This form stands to match the original's code.
	((s_physlib_motion_rotation_matrix *)&transform->rotation)->physlib_rotation_from_quaternion(&rotation);
	transform->translation = *position;
	// This writes point_in_world.value through its other name, world_centre_and_fraction.
	// The c_transformed_point cast calls the same operation as the inline wrapper described above.
	((c_transformed_point *)&world_centre_and_fraction)->transform(transform, &local_centre_inverse_mass);
	sweep_fraction = 0.0f;
}

// Advance the center of mass and orientation from the prescribed velocities.
// Subtract the rotated local center from the world center to recover the body origin.
// integrate and read_state share this calculation. Only read_state advances the solver cursor.
// The calculation expands in both places to match the original's code.
// The quaternion operations take different views of the same four rotation components.
// Component 3 holds the angular sweep distance in the previous center and the sweep fraction in the world center.
#define PHYSLIB_KEYFRAMED_INTEGRATE_POSE \
	previous_centre_and_sweep = world_centre_and_fraction; \
	physlib_motion_as_vector(world_centre_and_fraction).add_mul( \
		physlib_motion_broadcast_scalar(step->delta_time), world_linear_velocity); \
	/* Write through the vector accessor to match the original's code. */ \
	physlib_motion_as_vector(previous_centre_and_sweep)(k_physlib_angular_sweep_lane) = PORT_UNROUNDED(sweep_radius) * step->delta_time \
		* physlib_motion_as_vector(world_angular_velocity).xyz_length(); \
	{ \
		c_physlib_rotation_quaternion omega, product; \
		physlib_motion_as_vector(omega.components).set_mul(physlib_motion_broadcast_scalar(k_physlib_half_angular_velocity_factor), world_angular_velocity); \
		omega.components = _mm_and_ps(omega.components, *(__m128 const *)g_physlib_motion_xyz_mask); \
		product.physlib_quaternion_multiply(omega, *(c_physlib_rotation_quaternion const *)&rotation); \
		rotation = _mm_add_ps(rotation, _mm_mul_ps(physlib_motion_broadcast_scalar(step->delta_time), product.components)); \
		((s_physlib_rotation_quaternion *)&rotation)->physlib_quaternion_normalize(); \
	} \
	transform_rotation.physlib_rotation_from_quaternion(&rotation); \
	{ \
		s_physlib_quaternion_rotated_vector rotated; \
		rotated.physlib_quaternion_rotate_vector(*(s_physlib_quaternion const *)&rotation, \
			*(s_physlib_quaternion_rotated_vector const *)&local_centre_inverse_mass); \
		transform_translation = _mm_sub_ps(world_centre_and_fraction, rotated.v); \
	} \
	/* Write through the vector accessor to match the original's code. */ \
	physlib_motion_as_vector(world_centre_and_fraction)(k_physlib_sweep_fraction_lane) = 1.0f;

// Advances the body by one step at the prescribed velocities.
// @retail 0x3195d0
void c_physlib_keyframed_motion::integrate(s_physlib_motion_step const *step)
{
	PHYSLIB_KEYFRAMED_INTEGRATE_POSE
}

// Advances the body at its prescribed velocities and returns the address just past its solver result.
// The body ignores the solver's velocities and the scale factor.
// @retail 0x319490
void const *c_physlib_keyframed_motion::read_state(s_physlib_motion_step const *step, float scale, s_physlib_solver_motion_result const *result)
{
	PHYSLIB_KEYFRAMED_INTEGRATE_POSE
	return (char *)result + (long)sizeof(s_physlib_motion_output);
}
#undef PHYSLIB_KEYFRAMED_INTEGRATE_POSE
