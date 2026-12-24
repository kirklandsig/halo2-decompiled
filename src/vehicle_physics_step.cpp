// @flags /O2 /Oi /arch:SSE /Gr
/* The last part of a vehicle's physics step: turns the forces of the ground, of the drive and of the parking
   brake into new velocities, and notes which contacts do not grip. */

#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
#include "matrix_products.h"
#include "vector_products.h"
#include <math.h>

struct s_vehicle_physics_state;

struct s_vehicle_step_definition
{
	byte unknown00[0x44];
	long contact_count;
};

/* A contact of the physics state. vehicle_compute_ground_forces sets both fields; lifted is the one that it
   sets for a contact that touches the ground but slides. */
struct s_vehicle_step_contact
{
	byte unknown00[0x80];
	bool touching;
	bool lifted;
	byte unknown82[0xd8 - 0x82];
};

/* The physics state as this step reads it. scale and rotation are the start of the vehicle's matrix. */
struct s_vehicle_step_state
{
	byte unknown000[4];
	s_vehicle_step_definition *definition;
	real scale;
	matrix3x3 rotation;
	byte unknown030[0x6c - 0x30];
	real mass;
	byte unknown070[0xb10 - 0x70];
	s_vehicle_step_contact contacts[16];
};

/* the vehicle object as this step reads it; contact_flags has a bit for each contact that does not grip */
struct s_vehicle_step_object
{
	byte unknown000[0xb4];
	long havok_component_index;
	byte unknown0b8[0x38e - 0xb8];
	word contact_flags;
};

struct s_vehicle_step_header
{
	byte unknown00[8];
	s_vehicle_step_object *object;
};

/* The motion of a rigid body, reduced to the virtual function this file calls. The empty ones keep its place
   in the table. */
class c_vehicle_step_motion
{
public:
	virtual void slot00(void) {}
	virtual void slot01(void) {}
	virtual void slot02(void) {}
	virtual void slot03(void) {}
	virtual void slot04(void) {}
	virtual void slot05(void) {}
	virtual void slot06(void) {}
	virtual void slot07(void) {}
	virtual void slot08(void) {}
	virtual void slot09(void) {}
	virtual void slot0a(void) {}
	virtual void slot0b(void) {}
	virtual void slot0c(void) {}
	virtual void inverse_inertia_local(hkRotation &inertia) const {}
};

bool __stdcall vehicle_compute_ground_forces(s_vehicle_physics_state *state, vector3f *linear, vector3f *angular);
void object_root_read_velocities(long object_index, vector3f *linear_velocity, vector3f *angular_velocity);
void __stdcall object_change_velocities_and_wake(long object_index, vector3f const *linear_velocity, vector3f const *angular_velocity);
matrix3x3 *matrix3x3_concatenate(matrix3x3 const *right, matrix3x3 const *left, matrix3x3 *out);

/* Shortens a vector to the given length when it is longer. The double scale is not kept in a local, which
   matches the original's code. */
PRIVATE __forceinline void vector_limit_length(vector3f *v, real maximum)
{
	real length_squared = v->k * v->k + v->j * v->j + v->i * v->i;
	if (length_squared > maximum * maximum)
	{
		scale_vector_by_double(v, maximum / sqrt(length_squared), v);
	}
}

/* the same limit with the scale rounded to a real first, as the original does for the linear brake */
PRIVATE __forceinline void vector_limit_length_real_scale(vector3f *v, real maximum)
{
	real length_squared = v->k * v->k + v->j * v->j + v->i * v->i;
	if (length_squared > maximum * maximum)
	{
		real scale = maximum / sqrt(length_squared);
		v->i = scale * v->i;
		v->j = scale * v->j;
		v->k = scale * v->k;
	}
}

/* The inverse inertia of a motion in the axes of its body, as a matrix3x3. This is a function of its own to
   match the original's code. */
PRIVATE __forceinline void motion_inverse_inertia_local(c_vehicle_step_motion *motion, matrix3x3 *out)
{
	hkRotation inertia;
	motion->inverse_inertia_local(inertia);
	out->forward.i = inertia.m_col0(0);
	out->forward.j = inertia.m_col0(1);
	out->forward.k = inertia.m_col0(2);
	out->left.i = inertia.m_col1(0);
	out->left.j = inertia.m_col1(1);
	out->left.k = inertia.m_col1(2);
	out->up.i = inertia.m_col2(0);
	out->up.j = inertia.m_col2(1);
	out->up.k = inertia.m_col2(2);
}

// Changes the vehicle's velocities by one tick of the ground forces, the caller's force and torque (either
// may be NULL) and the parking brake, whose strength braking is 0 to 1. At 1 the brake would stop the
// vehicle in one tick, but it is limited to 270 units and 18 radians per second squared, never slows the
// vertical speed, and works only when vehicle_compute_ground_forces allows it.
// @retail 0x2056e0
void __stdcall vehicle_apply_physics_step(long vehicle_index, s_vehicle_physics_state *state, real braking,
	vector3f const *force, vector3f const *torque)
{
	real dt = g_game_time_globals->rate;
	s_vehicle_step_object *vehicle = ((s_vehicle_step_header *)g_object_headers->data)[vehicle_index & 0xffff].object;
	s_havok_component *component = havok_component_get(vehicle->havok_component_index);
	s_vehicle_step_state *step = (s_vehicle_step_state *)state;
	vector3f linear_change;
	vector3f angular_change;
	if (!vehicle_compute_ground_forces(state, &linear_change, &angular_change))
		braking = 0.0f;
	if (force)
		vector3f_add(force, &linear_change, &linear_change);
	if (torque)
		vector3f_add(torque, &angular_change, &angular_change);
	vector3f linear_velocity;
	vector3f angular_velocity;
	object_root_read_velocities(vehicle_index, &linear_velocity, &angular_velocity);
	c_vehicle_step_motion *motion = (c_vehicle_step_motion *)component->rigid_bodies.data[0].rigid_body->m_motion;
	real inverse_mass = 1.0f / step->mass;
	linear_change.i *= inverse_mass;
	linear_change.j *= inverse_mass;
	linear_change.k *= inverse_mass;
	matrix3x3 inverse_inertia;
	motion_inverse_inertia_local(motion, &inverse_inertia);

	/* the inverse inertia turned from the axes of the vehicle into those of the world */
	matrix3x3 rotation = step->rotation;
	matrix3x3_concatenate(&rotation, &inverse_inertia, &inverse_inertia);
	matrix3x3_concatenate(&inverse_inertia, matrix3x3_swap_rows_and_columns(&rotation, &rotation), &inverse_inertia);

	vector3f local_461a4b_2; /* the angular acceleration */
	long axis = 0;
	while (axis < 3)
	{
		local_461a4b_2.n[axis] = inverse_inertia.up.n[axis] * angular_change.k +
			inverse_inertia.left.n[axis] * angular_change.j + inverse_inertia.forward.n[axis] * angular_change.i;
		axis++;
	}
	vector3f_add_scaled(&linear_velocity, &linear_change, dt, &linear_velocity);
	vector3f_add_scaled(&angular_velocity, &local_461a4b_2, dt, &angular_velocity);
	if (braking > 0.0f)
	{
		real scale = -(braking / dt);
		vector3f linear_brake;
		linear_brake.i = linear_velocity.i * scale;
		linear_brake.j = linear_velocity.j * scale;
		linear_brake.k = 0.0f;
		vector_limit_length_real_scale(&linear_brake, 270.0f);
		vector3f angular_brake;
		angular_brake.i = angular_velocity.i * scale;
		angular_brake.j = angular_velocity.j * scale;
		angular_brake.k = angular_velocity.k * scale;
		vector_limit_length(&angular_brake, 18.0f);
		vector3f_add_scaled(&linear_velocity, &linear_brake, dt, &linear_velocity);
		vector3f_add_scaled(&angular_velocity, &angular_brake, dt, &angular_velocity);
	}
	object_change_velocities_and_wake(vehicle_index, &linear_velocity, &angular_velocity);

	vehicle->contact_flags = 0;
	for (long i = 0; i < step->definition->contact_count; i++)
	{
		/* never true with at most 16 contacts; it matches the original's code */
		if (i >= 0x10000)
			break;
		if (!step->contacts[i].lifted && step->contacts[i].touching)
			vehicle->contact_flags &= ~(1 << i);
		else
			vehicle->contact_flags |= 1 << i;
	}
}
