// @flags /O2 /Oi /arch:SSE /Gr
/* Turns ground forces, drive forces and parking brake forces into new velocities at the end of a vehicle's
   physics step. It records which contacts slide or miss the ground. */

#include "base_definitions.h"
#include "globals.h"
#include "unit_record.h"
#include "object_script_values.h"
#include "physlib_components.h"
#include "matrix_products.h"
#include "vector_products.h"
#include <math.h>
#include "vehicle_physics_step.h"
#include "vehicle_ground_forces.h"
#include "object_queries.h"
#include "object_velocity_change.h"

#define k_maximum_linear_braking 270.0f
#define k_maximum_angular_braking 18.0f

enum
{
	k_contact_flag_value_count = 0x10000
};

/* Shortens the vector to the maximum length if it is longer, for the angular brake. The scale stays a double and
   is not kept in a local, which matches the original's code. */
PRIVATE __forceinline void vector_limit_length(vector3f *vector, real maximum)
{
	real length_squared = vector->k * vector->k + vector->j * vector->j + vector->i * vector->i;
	if (length_squared > maximum * maximum)
	{
		scale_vector_by_double(vector, maximum / sqrt(length_squared), vector);
	}
}

/* Shortens the linear brake vector to the maximum length if it is longer.
   The scale is rounded to a real first to match the original's code. */
PRIVATE __forceinline void vector_limit_length_real_scale(vector3f *vector, real maximum)
{
	real length_squared = vector->k * vector->k + vector->j * vector->j + vector->i * vector->i;
	if (length_squared > maximum * maximum)
	{
		real scale = maximum / sqrt(length_squared);
		vector->i = scale * vector->i;
		vector->j = scale * vector->j;
		vector->k = scale * vector->k;
	}
}

/* Copies the inverse inertia of a motion, in the axes of its body, into a matrix3x3. This is a function of its
   own to match the original's code. */
PRIVATE __forceinline void motion_inverse_inertia_local(c_physlib_body_motion_state *motion, matrix3x3 *inverse_inertia)
{
	s_physlib_rotation inertia;
	motion->inverse_inertia_local(inertia);
	inverse_inertia->forward.i = inertia.m_col0(0);
	inverse_inertia->forward.j = inertia.m_col0(1);
	inverse_inertia->forward.k = inertia.m_col0(2);
	inverse_inertia->left.i = inertia.m_col1(0);
	inverse_inertia->left.j = inertia.m_col1(1);
	inverse_inertia->left.k = inertia.m_col1(2);
	inverse_inertia->up.i = inertia.m_col2(0);
	inverse_inertia->up.j = inertia.m_col2(1);
	inverse_inertia->up.k = inertia.m_col2(2);
}

// Applies ground forces and optional force and torque for one tick. If vehicle_compute_ground_forces
// permits braking, braking (0 to 1) gives the fraction of horizontal and angular velocity to remove.
// Deceleration is capped at 270 units per second squared and 18 radians per second squared.
// @retail 0x2056e0
void __stdcall vehicle_apply_physics_step(long vehicle_index, s_vehicle_physics_state *state, real braking,
	vector3f const *force, vector3f const *torque)
{
	real dt = g_game_time_globals->seconds_per_tick;
	s_vehicle_record *vehicle = (s_vehicle_record *)OBJECT_DATUM_AT(vehicle_index);
	s_physlib_component *component = physlib_component_get(vehicle->physlib_component_index);
	vector3f force_then_acceleration;  // the net force until it is multiplied by the inverse mass
	vector3f net_torque;

	// Combine the drive and ground forces. Only stable contacts allow the parking brake.
	if (!vehicle_compute_ground_forces(state, &force_then_acceleration, &net_torque))
		braking = 0.0f;
	if (force)
		vector3f_add(force, &force_then_acceleration, &force_then_acceleration);
	if (torque)
		vector3f_add(torque, &net_torque, &net_torque);

	// Convert the net force to acceleration using the main body's mass.
	vector3f linear_velocity;
	vector3f angular_velocity;
	object_root_read_velocities(vehicle_index, &linear_velocity, &angular_velocity);
	c_physlib_body_motion_state *motion = component->rigid_bodies.data[k_vehicle_main_body].rigid_body->m_motion;
	real inverse_mass = 1.0f / state->mass;
	force_then_acceleration.i *= inverse_mass;
	force_then_acceleration.j *= inverse_mass;
	force_then_acceleration.k *= inverse_mass;
	matrix3x3 inverse_inertia;
	motion_inverse_inertia_local(motion, &inverse_inertia);

	/* Rotate the inverse inertia tensor from vehicle axes to world axes. */
	matrix3x3 rotation = state->matrix.rotation;
	matrix3x3_concatenate(&rotation, &inverse_inertia, &inverse_inertia);
	matrix3x3_concatenate(&inverse_inertia, matrix3x3_swap_rows_and_columns(&rotation, &rotation), &inverse_inertia);

	vector3f angular_acceleration;
	long axis = 0;
	while (axis < (long)NUMBEROF(angular_acceleration.n))
	{
		angular_acceleration.n[axis] = inverse_inertia.up.n[axis] * net_torque.k +
			inverse_inertia.left.n[axis] * net_torque.j + inverse_inertia.forward.n[axis] * net_torque.i;
		axis++;
	}
	vector3f_add_scaled(&linear_velocity, &force_then_acceleration, dt, &linear_velocity);
	vector3f_add_scaled(&angular_velocity, &angular_acceleration, dt, &angular_velocity);

	// The brake opposes rotation and horizontal travel but leaves vertical speed alone.
	if (braking > 0.0f)
	{
		real scale = -(braking / dt);
		vector3f linear_brake;
		linear_brake.i = linear_velocity.i * scale;
		linear_brake.j = linear_velocity.j * scale;
		linear_brake.k = 0.0f;
		vector_limit_length_real_scale(&linear_brake, k_maximum_linear_braking);
		vector3f angular_brake;
		angular_brake.i = angular_velocity.i * scale;
		angular_brake.j = angular_velocity.j * scale;
		angular_brake.k = angular_velocity.k * scale;
		vector_limit_length(&angular_brake, k_maximum_angular_braking);
		vector3f_add_scaled(&linear_velocity, &linear_brake, dt, &linear_velocity);
		vector3f_add_scaled(&angular_velocity, &angular_brake, dt, &angular_velocity);
	}
	object_change_velocities_and_wake(vehicle_index, &linear_velocity, &angular_velocity);

	// The idle timer uses one bit per contact that is sliding or off the ground.
	vehicle->contact_flags = 0;
	for (long i = 0; i < state->definition->contact_count; i++)
	{
		// The contact array holds only 16 entries, so this test never succeeds. It matches the original's code.
		if (i >= k_contact_flag_value_count)
			break;
		if (!state->contacts[i].sliding && state->contacts[i].touching)
			vehicle->contact_flags &= ~(1 << i);
		else
			vehicle->contact_flags |= 1 << i;
	}
}
