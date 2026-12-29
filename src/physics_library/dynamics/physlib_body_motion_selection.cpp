// @flags /O2 /GL- /GX
// The c_physlib_rigid_body constructor builds a body. physlib_body_set_motion_type changes its motion.
// A motion holds the body's pose, velocities, mass and damping. Dynamic bodies respond to forces.
// Keyframed bodies follow prescribed velocities. A body can save its dynamic motion for later.
// Both functions use physlib_body_create_motion for new dynamic motions and build fixed motion directly.
// The casts expose different fields and methods of the same body or motion.
#include "physlib_components.h"
#include <math.h>
#include "physlib_body_mass.h"
#include <xmmintrin.h>
#include "sphere_motion.h"
#include "physlib_body_motion_entity.h"
#include "physlib_motion_description.h"

#include "physlib_diagonal_motion.h"

#include "physlib_motion_accessors.h"
#include "physlib_constraint_stack_storage.h"
#include "physlib_motion_deactivator.h"
#include "physlib_entity_reinsertion.h"

enum
{
	k_physlib_detached_constraint_stack_capacity = 0x10
};

// For automatic selection, the sum of all three pairwise differences in absolute value
// must be below this fraction of the sum of the diagonal inertia terms to choose sphere motion.
#define k_physlib_sphere_inertia_spread 0.1f

// Where a motion's s_physlib_query_placement starts, the part that collision queries read: the previous and
// current centers of mass, then the world transform.
#define k_physlib_motion_placement_offset 0x60

// The methods follow the motion's virtual table order. This file calls the commented methods
// to change a body's motion. The others keep their slots and omit their parameters.
// c_motion_dispatch in physlib_motion_base.h declares the methods through snapshot_into in full.
// c_physlib_keyframed_motion in physlib_motion_accessors.h declares set_source, which fixed motion inherits.
class c_physlib_body_motion
{
public:
	virtual ~c_physlib_body_motion() {}
	virtual void integrate() {}
	virtual void apply_accumulated() {}
	virtual void write_state() {}
	virtual void read_state() {}
	virtual void output_size() {}
	// Returns the motion kind.
	virtual int kind() { return 0; }
	// Sets the mass.
	virtual void set_mass(float value) {}
	virtual void physlib_motion_set_inverse_mass() {}
	// Copies the inertia matrix to the caller.
	virtual void inertia(void *matrix) {}
	virtual void inertia_in_world_space() {}
	// Sets dynamic inertia from the local diagonal. Sphere motion uses the largest entry.
	// Fixed and keyframed motions ignore this call.
	virtual void set_inertia(void const *matrix) {}
	virtual void set_inverse_inertia() {}
	virtual void inverse_inertia_local() {}
	virtual void inverse_inertia_world() {}
	// Sets the center of mass.
	virtual void set_local_centre(void const *vector) {}
	virtual void store_position() {}
	virtual void set_rotation() {}
	virtual void set_position_rotation() {}
	virtual void store_transform() {}
	// Sets the linear velocity. The next method sets the angular velocity.
	virtual void store_linear_velocity(void const *value) {}
	virtual void store_angular_velocity(void const *value) {}
	virtual void velocity_at() {}
	virtual void apply_impulse() {}
	virtual void apply_impulse_at() {}
	virtual void apply_spin_impulse() {}
	virtual void add_force_at() {}
	virtual void add_force() {}
	virtual void add_torque() {}
	virtual void interpolate() {}
	// Copies the pose, sweep and transform into another motion, leaving its mass and damping intact.
	// The sweep records the previous and current centers of mass, the distance swept by rotation
	// and the fraction of the step covered.
	// Fixed motion writes zero velocities. Other motions copy their velocities.
	virtual void snapshot_into(c_physlib_body_motion *other) {}
	// Saves the dynamic motion and copies its sweep radius and centers, keeping inverse mass zero.
	// Passing zero clears the saved pointer and leaves the copied values in place.
	virtual void set_source(c_physlib_body_motion *other) {}

	// Deletes the motion without a test for null. Written this way to match the original's code.
	void physlib_body_motion_destroy() { delete this; }

	// The reference header, solver offset, sweep radius and scalar inverse inertia precede damping.
	char reference_and_motion_parameters[0x14 - 4];
	float linear_damping;
	float angular_damping;
	char padding_before_center[0x20 - 0x1c];  // The center starts on a 16-byte boundary.
	// The fourth component holds the inverse mass.
	float local_center_of_mass[4];
	float rotation[4];
	char velocities[0x60 - 0x40];
	// The s_physlib_query_placement from here on ends with the position.
	char centers_and_axes[k_physlib_motion_sweep_and_rotation_bytes];
	float position[4];
};
CHECK_OFFSET(c_physlib_body_motion, centers_and_axes, k_physlib_motion_placement_offset);
CHECK_OFFSET(c_physlib_body_motion, position,
	k_physlib_motion_placement_offset + offsetof(s_physlib_query_placement, transform.position));

// Each column of the 3 by 3 matrix occupies a four-component vector.
struct s_physlib_body_inertia_matrix
{
	float columns[3][4];
};

// Creates the requested motion at the given pose, defaulting to fixed. Keyframed motion ignores
// mass, inertia and center of mass. Any-dynamic uses one moment of inertia for all axes below
// the spread threshold and one per axis otherwise. Diagonal and mean velocity motion need nonzero mass.
// @retail 0x311940
static c_physlib_body_motion *__cdecl physlib_body_create_motion(int kind, void const *position, void const *rotation,
	float mass, s_physlib_body_inertia_matrix const *inertia_matrix, void const *local_center_of_mass)
{
	// Written this way to match the original's code, which keeps the kind on the stack.
	int const *kind_reference = &kind;
	c_physlib_body_motion *motion;
	switch (kind)
	{
	case _physlib_motion_kind_sphere:
		motion = (c_physlib_body_motion *)new c_physlib_sphere_motion(position, rotation);
		break;
	case _physlib_motion_kind_diagonal_inertia:
		motion = (c_physlib_body_motion *)new c_physlib_diagonal_inertia_motion(position, rotation);
		break;
	case _physlib_motion_kind_scaled_sphere:
		motion = (c_physlib_body_motion *)new c_physlib_scaled_sphere_motion(position, rotation);
		break;
	case _physlib_motion_kind_mean_velocity:
		motion = (c_physlib_body_motion *)new c_physlib_mean_velocity_motion(position, rotation);
		break;
	case _physlib_motion_kind_any_dynamic:
	{
		float const x = inertia_matrix->columns[0][0];
		float const y = inertia_matrix->columns[1][1];
		float const z = inertia_matrix->columns[2][2];
		float const sum = x + y + z;
		float const spread = (float)fabs(x - y) + (float)fabs(y - z) + (float)fabs(x - z);
		if (spread < sum * k_physlib_sphere_inertia_spread)
		{
			motion = (c_physlib_body_motion *)new c_physlib_sphere_motion(position, rotation);
		}
		else
		{
			motion = (c_physlib_body_motion *)new c_physlib_diagonal_inertia_motion(position, rotation);
		}
		break;
	}
	case _physlib_motion_kind_keyframed:
		motion = (c_physlib_body_motion *)new c_physlib_keyframed_motion(position, rotation);
		break;
	default:
		motion = (c_physlib_body_motion *)new c_physlib_fixed_motion(position, rotation);
		break;
	}
	if (kind != _physlib_motion_kind_keyframed)
	{
		motion->set_inertia(inertia_matrix);
		motion->set_local_centre(local_center_of_mass);
		motion->set_mass(mass);
	}
	return motion;
}

// Requests activation if the body belongs to a sleeping simulation island.
// An island is a group of bodies that sleep and wake together.
// Activation leaves a fixed island asleep and does nothing outside a world.
inline void c_physlib_rigid_body::physlib_body_activate_if_inactive()
{
	if (!((c_physlib_rigid_body_view const *)this)->body_is_simulating().m_bool && simulation_island != 0)
	{
		((c_physlib_rigid_body_view *)this)->activate();
	}
}

// Builds a body from the described shape, pose, friction and restitution.
// Fixed bodies skip velocity, damping and deactivator settings.
// The deactivator decides when the body can sleep. Only nonfixed bodies with a shape
// compute the radius of a sphere around the center of mass that encloses the shape.
// @retail 0x311ba0
c_physlib_rigid_body::c_physlib_rigid_body(s_physlib_body_description const *description) : c_physlib_entity(description)
{
	bool const starts_fixed = description->dynamics_kind == _physlib_motion_kind_fixed;
	if (starts_fixed)
	{
		is_immovable = true;
		motion = (c_physlib_body_motion *)new c_physlib_fixed_motion(&description->transform_translation, &description->orientation);
		placement = motion->centers_and_axes;
	}
	else
	{
		// The selector reads the diagonal as floats from the three vector columns.
		motion = physlib_body_create_motion(description->dynamics_kind, &description->transform_translation, &description->orientation,
			description->inertial_mass, (s_physlib_body_inertia_matrix const *)&description->local_inertia_matrix,
			&description->local_center_of_mass);
		physlib_body_activate_if_inactive();
		motion->store_linear_velocity(&description->linear_velocity);
		physlib_body_activate_if_inactive();
		motion->store_angular_velocity(&description->angular_velocity);
		motion->linear_damping = description->linear_damping;
		motion->angular_damping = description->angular_damping;
		placement = motion->centers_and_axes;
		((c_physlib_entity_deactivator_view *)this)->select_deactivator(description->deactivator_type);
		if (collision_shape != 0)
		{
			((c_physlib_motion_radius_calculator *)this)->physlib_motion_compute_bounding_radius();
		}
	}
	friction = description->friction;
	restitution = description->restitution;
}

// The current or saved dynamic motion supplies the new motion's inertia matrix.
// Casts to s_physlib_body_inertia_matrix expose the floats in these three aligned columns.
struct s_physlib_saved_inertia
{
	__m128 columns[3];
};

// Returns true for every motion kind except keyframed and fixed.
static inline bool physlib_motion_is_dynamic(int kind)
{
	return !(kind == _physlib_motion_kind_fixed || kind == _physlib_motion_kind_keyframed);
}

// Changes the body's motion kind. Fixed and keyframed bodies need a saved motion to resume
// dynamics. Any-dynamic accepts any current or saved dynamic kind. When fixed status changes,
// the world adjusts constraints and reinserts the body even if removal is still queued.
// @retail 0x311e40
void c_physlib_body_motion_view::physlib_body_set_motion_type(int kind)
{
	// Skip a matching kind or a return to dynamics without a saved motion.
	c_physlib_rigid_body *body = (c_physlib_rigid_body *)this;
	int const current = body->motion->kind();
	if (current == kind)
	{
		return;
	}
	bool const target_is_dynamic = physlib_motion_is_dynamic(kind);
	bool const current_is_dynamic = physlib_motion_is_dynamic(current);
	if (target_is_dynamic && !current_is_dynamic &&
		((s_physlib_saved_motion_slot *)body->motion)->physlib_get_saved_dynamic_motion() == 0)
	{
		return;
	}

	// If the fixed status changes in a world, take the body out of its island. If it has a shape,
	// also take it out of the search for overlapping bounding boxes. The end of this function puts
	// it back. Both calls handle the body's connections first and then request the removal,
	// which a locked world queues.
	// Leaving the fixed island saves the body's constraints held there for reinsertion. On the way in,
	// the fixed island directly takes the body's joints with other fixed bodies and its actions that
	// involve no other movable body. Contact constraints are not transferred.
	void *const world = body->world;
	s_physlib_constraint_stack_array constraints(k_physlib_detached_constraint_stack_capacity);
	if (world)
	{
		if (current == _physlib_motion_kind_fixed)
		{
			((c_physlib_entity_remover *)world)->physlib_entity_extract_world_constraints(
				(c_physlib_indexed_island_entity *)this, (s_physlib_removable_constraint_list *)&constraints);
		}
		if (kind == _physlib_motion_kind_fixed)
		{
			((c_physlib_entity_remover *)world)->physlib_entity_transfer_fixed_connections((c_physlib_indexed_island_entity *)this);
		}
	}
	// Switch to dynamic motion: keep or convert the existing motion, or restore the saved dynamic one.
	if (target_is_dynamic)
	{
		if (current_is_dynamic)
		{
			if (kind != _physlib_motion_kind_any_dynamic)
			{
				c_physlib_body_motion *old = body->motion;
				s_physlib_saved_inertia inertia;
				old->inertia(&inertia);
				c_physlib_body_motion *created = physlib_body_create_motion(kind, old->position, old->rotation,
					((s_motion_mass_view const *)old)->get_body_mass(), (s_physlib_body_inertia_matrix const *)&inertia, old->local_center_of_mass);
				old->snapshot_into(created);
				created->linear_damping = old->linear_damping;
				created->angular_damping = old->angular_damping;
				body->motion = created;
				old->physlib_body_motion_destroy();
			}
		}
		else
		{
			c_physlib_body_motion *old = body->motion;
			body->motion = (c_physlib_body_motion *)((s_physlib_saved_motion_slot *)old)->physlib_get_saved_dynamic_motion();
			if (body->motion->kind() != kind && kind != _physlib_motion_kind_any_dynamic)
			{
				s_physlib_saved_inertia inertia;
				c_physlib_body_motion *saved_motion = body->motion;
				saved_motion->inertia(&inertia);
				c_physlib_body_motion *created = physlib_body_create_motion(kind, saved_motion->position, saved_motion->rotation,
					((s_motion_mass_view const *)saved_motion)->get_body_mass(),
					(s_physlib_body_inertia_matrix const *)&inertia, saved_motion->local_center_of_mass);
				created->linear_damping = saved_motion->linear_damping;
				created->angular_damping = saved_motion->angular_damping;
				body->motion = created;
				saved_motion->physlib_body_motion_destroy();
			}
			// Keep the saved mass and damping. The new motion uses the saved inertia matrix according to its kind.
			// Copy the current pose and velocities (zero if fixed), then clear the old motion's saved pointer.
			// replacement, previous and placed are written this way to match the original's code.
			c_physlib_body_motion *const replacement = body->motion;
			old->snapshot_into(replacement);
			old->set_source(0);
			old->physlib_body_motion_destroy();
		}
	}
	// Start fixed or keyframed motion at rest and save or refresh any dynamic motion.
	else
	{
		c_physlib_body_motion *created;
		if (kind == _physlib_motion_kind_fixed)
		{
			created = (c_physlib_body_motion *)new c_physlib_fixed_motion(body->motion->position,
				body->motion->rotation);
		}
		else
		{
			created = (c_physlib_body_motion *)new c_physlib_keyframed_motion(body->motion->position, body->motion->rotation);
		}
		if (current_is_dynamic)
		{
			c_physlib_body_motion *const previous = body->motion;
			created->set_source(previous);
			body->motion = created;
		}
		else
		{
			c_physlib_body_motion *old = body->motion;
			if (((s_physlib_saved_motion_slot *)old)->physlib_get_saved_dynamic_motion())
			{
				old->snapshot_into((c_physlib_body_motion *)((s_physlib_saved_motion_slot *)old)->physlib_get_saved_dynamic_motion());
				created->set_source((c_physlib_body_motion *)((s_physlib_saved_motion_slot *)old)->physlib_get_saved_dynamic_motion());
			}
			body->motion = created;
			delete old;
		}
	}
	// Point collision queries at the new motion's placement and reinsert the body if its fixed status changed.
	c_physlib_body_motion *const placed = body->motion;
	body->placement = placed->centers_and_axes;
	body->is_immovable = kind == _physlib_motion_kind_fixed;
	if (world)
	{
		if (current == _physlib_motion_kind_fixed)
		{
			((c_physlib_entity_inserter *)world)->physlib_world_reinsert_constrained_entity(
				(s_physlib_world_entity *)this, (s_physlib_entity_constraints const *)&constraints);
		}
		if (kind == _physlib_motion_kind_fixed)
		{
			((c_physlib_entity_inserter *)world)->physlib_world_reinsert_entity((s_physlib_world_entity *)this);
		}
	}
}
