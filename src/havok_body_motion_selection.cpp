// @flags /O2 /GL- /GX
// Building a rigid body with the motion that its description asks for, and changing the kind of motion
// later. A motion is the object that holds a body's pose, velocities, mass and damping.
// The c_havok_rigid_body constructor builds a new body and havok_body_set_motion_type changes an existing one.
// Both use havok_body_create_motion for dynamic bodies. A fixed body gets its motion directly.
// A dynamic body responds to forces. A keyframed body follows prescribed velocities.
// The casts give different views of the same body or motion. Each view declares the fields or
// methods needed for one operation, such as waking the body or retrieving its saved motion.
// Havok is a third-party physics library.
#include "havok_components.h"
#include <math.h>
#include "havok_body_mass.h"
#include <xmmintrin.h>
#include "sphere_motion.h"
#include "havok_body_motion_entity.h"
#include "havok_motion_description.h"

#include "havok_diagonal_motion.h"

#include "havok_motion_accessors.h"
#include "havok_constraint_stack_storage.h"
#include "havok_motion_deactivator.h"
#include "havok_entity_reinsertion.h"

enum
{
	k_havok_detached_constraint_stack_capacity = 0x10
};

// For automatic selection, the sum of all three pairwise differences in absolute value
// must be below this fraction of the sum of the diagonal inertia terms to choose sphere motion.
#define k_havok_sphere_inertia_spread 0.1f

// Where a motion's s_havok_query_placement starts, the part that collision queries read: the previous and
// current centers of mass, then the world transform.
#define k_havok_motion_placement_offset 0x60

// The methods of a motion appear in the order of its virtual table. This file calls the methods with
// comments to read and change the motion when the body switches kinds. The others only keep their
// places in the table and omit their parameters. c_motion_dispatch in havok_motion_base.h declares
// the methods through snapshot_into in full. c_havok_keyframed_motion in havok_motion_accessors.h
// declares set_source, which fixed motion inherits.
class c_havok_body_motion
{
public:
	virtual ~c_havok_body_motion() {}
	virtual void integrate() {}
	virtual void apply_accumulated() {}
	virtual void write_state() {}
	virtual void read_state() {}
	virtual void output_size() {}
	// Returns the motion kind.
	virtual int kind() { return 0; }
	// Sets the mass.
	virtual void set_mass(float value) {}
	virtual void havok_motion_set_inverse_mass() {}
	// Copies the inertia matrix to the caller.
	virtual void inertia(void *matrix) {}
	virtual void inertia_in_world_space() {}
	// Sets the inertia matrix.
	virtual void set_inertia(void const *matrix) {}
	virtual void set_inverse_inertia() {}
	virtual void inverse_inertia_local() {}
	virtual void inverse_inertia_world() {}
	// Sets the centre of mass.
	virtual void set_local_centre(void const *vector) {}
	virtual void store_position() {}
	virtual void set_rotation() {}
	virtual void set_position_rotation() {}
	virtual void store_transform() {}
	// Sets the linear velocity. The next method sets the angular velocity.
	virtual void store_linear_velocity(void const *value) {}
	virtual void store_angular_velocity(void const *value) {}
	virtual void velocity_at() {}
	virtual void push_linear_change() {}
	virtual void apply_impulse_at() {}
	virtual void push_angular_change() {}
	virtual void push_at() {}
	virtual void add_force() {}
	virtual void add_torque() {}
	virtual void interpolate() {}
	// Copies the pose, sweep and transform into another motion, leaving its mass and damping intact.
	// The sweep records the previous and current centers of mass, the distance swept by rotation
	// and the fraction of the step covered.
	// Fixed motion writes zero velocities. Other motions copy their velocities.
	virtual void snapshot_into(c_havok_body_motion *other) {}
	// Saves the dynamic motion and copies its sweep radius and centres, keeping inverse mass zero.
	// Passing zero clears the saved pointer and leaves the copied values in place.
	virtual void set_source(c_havok_body_motion *other) {}

	// Deletes the motion without a test for null. Written this way to match the original's code.
	void havok_body_motion_destroy() { delete this; }

	// The reference header, solver offset, sweep radius and inverse inertia precede damping.
	char reference_and_motion_parameters[0x14 - 4];
	float linear_damping;
	float angular_damping;
	char padding_before_center[0x20 - 0x1c];  // The center starts on a 16-byte boundary.
	// The fourth component holds the inverse mass.
	float local_center_of_mass[4];
	float rotation[4];
	char velocities[0x60 - 0x40];
	// The s_havok_query_placement from here on ends with the position.
	char centers_and_axes[k_havok_motion_sweep_and_rotation_bytes];
	float position[4];
};
CHECK_OFFSET(c_havok_body_motion, centers_and_axes, k_havok_motion_placement_offset);
CHECK_OFFSET(c_havok_body_motion, position,
	k_havok_motion_placement_offset + offsetof(s_havok_query_placement, transform.position));

// Each column of the 3 by 3 matrix occupies a four-component vector.
struct s_havok_body_inertia_matrix
{
	float columns[3][4];
};

// Creates the requested kind of motion at the given position and rotation. Keyframed motion ignores
// mass, inertia and center of mass. Sphere motion uses one moment of inertia for all three axes.
// Diagonal inertia motion uses a separate moment for each axis.
// Any-dynamic motion selects sphere motion if the three absolute pairwise differences between
// the diagonal inertia terms add up to less than a tenth of their sum. Otherwise it selects
// diagonal inertia motion.
// @retail 0x311940
static c_havok_body_motion *__cdecl havok_body_create_motion(int kind, void const *position, void const *rotation,
	float mass, s_havok_body_inertia_matrix const *inertia_matrix, void const *local_center_of_mass)
{
	// Written this way to match the original's code, which keeps the kind on the stack.
	int const *kind_reference = &kind;
	c_havok_body_motion *motion;
	switch (kind)
	{
	case _havok_motion_kind_sphere:
		motion = (c_havok_body_motion *)new c_havok_sphere_motion(position, rotation);
		break;
	case _havok_motion_kind_diagonal_inertia:
		motion = (c_havok_body_motion *)new c_havok_diagonal_inertia_motion(position, rotation);
		break;
	case _havok_motion_kind_scaled_sphere:
		motion = (c_havok_body_motion *)new c_havok_scaled_sphere_motion(position, rotation);
		break;
	case _havok_motion_kind_mean_velocity:
		motion = (c_havok_body_motion *)new c_havok_mean_velocity_motion(position, rotation);
		break;
	case _havok_motion_kind_any_dynamic:
	{
		float const x = inertia_matrix->columns[0][0];
		float const y = inertia_matrix->columns[1][1];
		float const z = inertia_matrix->columns[2][2];
		float const sum = x + y + z;
		float const spread = (float)fabs(x - y) + (float)fabs(y - z) + (float)fabs(x - z);
		if (spread < sum * k_havok_sphere_inertia_spread)
		{
			motion = (c_havok_body_motion *)new c_havok_sphere_motion(position, rotation);
		}
		else
		{
			motion = (c_havok_body_motion *)new c_havok_diagonal_inertia_motion(position, rotation);
		}
		break;
	}
	case _havok_motion_kind_keyframed:
		motion = (c_havok_body_motion *)new c_havok_keyframed_motion(position, rotation);
		break;
	default:
		motion = (c_havok_body_motion *)new c_havok_fixed_motion(position, rotation);
		break;
	}
	if (kind != _havok_motion_kind_keyframed)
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
inline void c_havok_rigid_body::havok_body_activate_if_inactive()
{
	if (!((hkRigidBody const *)this)->body_is_simulating().m_bool && simulation_island != 0)
	{
		((hkRigidBody *)this)->activate();
	}
}

// Builds a body from the described shape, pose, friction and restitution.
// Fixed bodies skip velocity, damping and deactivator settings.
// The deactivator decides when the body can sleep. Only nonfixed bodies with a shape
// compute the radius of a sphere around the center of mass that encloses the shape.
// @retail 0x311ba0
c_havok_rigid_body::c_havok_rigid_body(s_havok_body_description const *description) : c_havok_physics_entity(description)
{
	bool const starts_fixed = description->dynamics_kind == _havok_motion_kind_fixed;
	if (starts_fixed)
	{
		is_immovable = true;
		motion = (c_havok_body_motion *)new c_havok_fixed_motion(&description->transform_translation, &description->orientation);
		placement = motion->centers_and_axes;
	}
	else
	{
		// The selector reads the diagonal as floats from the three vector columns.
		motion = havok_body_create_motion(description->dynamics_kind, &description->transform_translation, &description->orientation,
			description->inertial_mass, (s_havok_body_inertia_matrix const *)&description->local_inertia_matrix,
			&description->local_center_of_mass);
		havok_body_activate_if_inactive();
		motion->store_linear_velocity(&description->linear_velocity);
		havok_body_activate_if_inactive();
		motion->store_angular_velocity(&description->angular_velocity);
		motion->linear_damping = description->linear_damping;
		motion->angular_damping = description->angular_damping;
		placement = motion->centers_and_axes;
		((c_havok_entity_deactivator_view *)this)->update(description->deactivator_type);
		if (collision_shape != 0)
		{
			((c_havok_motion_radius_calculator *)this)->havok_motion_compute_bounding_radius();
		}
	}
	friction = description->friction;
	restitution = description->restitution;
}

// The old motion supplies the inertia matrix for the new motion.
// The casts to s_havok_body_inertia_matrix expose the floats in these three aligned columns.
struct s_havok_saved_inertia
{
	__m128 columns[3];
};

// Returns true for every motion kind except keyframed and fixed.
static inline bool havok_motion_is_dynamic(int kind)
{
	return !(kind == _havok_motion_kind_fixed || kind == _havok_motion_kind_keyframed);
}

// Changes a rigid body's kind of motion. Fixed and keyframed bodies need a saved motion to resume
// dynamic motion. Any-dynamic accepts any current or saved dynamic kind. When fixed status changes,
// the world adjusts constraints and reinserts the body even if the request to remove the body
// from the world is still in the queue.
// @retail 0x311e40
void c_havok_body_motion_view::havok_body_set_motion_type(int kind)
{
	// Skip when the motion kind already matches or cannot resume dynamic motion.
	c_havok_rigid_body *body = (c_havok_rigid_body *)this;
	int const current = body->motion->kind();
	if (current == kind)
	{
		return;
	}
	bool const target_is_dynamic = havok_motion_is_dynamic(kind);
	bool const current_is_dynamic = havok_motion_is_dynamic(current);
	if (target_is_dynamic && !current_is_dynamic &&
		((s_havok_saved_motion_slot *)body->motion)->havok_get_saved_dynamic_motion() == 0)
	{
		return;
	}

	// Leaving the fixed island saves the body's constraints held there for reinsertion. On the way in,
	// the fixed island takes eligible constraints and actions directly.
	void *const world = body->world;
	s_havok_constraint_stack_array constraints(k_havok_detached_constraint_stack_capacity);
	if (world)
	{
		if (current == _havok_motion_kind_fixed)
		{
			((c_havok_entity_remover *)world)->havok_entity_extract_world_constraints(
				(c_havok_indexed_island_entity *)this, (s_havok_removable_constraint_list *)&constraints);
		}
		if (kind == _havok_motion_kind_fixed)
		{
			((c_havok_entity_remover *)world)->havok_entity_transfer_fixed_connections((c_havok_indexed_island_entity *)this);
		}
	}
	// Switch to dynamic motion: keep or convert the existing motion, or restore the saved dynamic one.
	if (target_is_dynamic)
	{
		if (current_is_dynamic)
		{
			if (kind != _havok_motion_kind_any_dynamic)
			{
				c_havok_body_motion *old = body->motion;
				s_havok_saved_inertia inertia;
				old->inertia(&inertia);
				c_havok_body_motion *created = havok_body_create_motion(kind, old->position, old->rotation,
					((s_mass_holder const *)old)->get_body_mass(), (s_havok_body_inertia_matrix const *)&inertia, old->local_center_of_mass);
				old->snapshot_into(created);
				created->linear_damping = old->linear_damping;
				created->angular_damping = old->angular_damping;
				body->motion = created;
				old->havok_body_motion_destroy();
			}
		}
		else
		{
			c_havok_body_motion *old = body->motion;
			body->motion = (c_havok_body_motion *)((s_havok_saved_motion_slot *)old)->havok_get_saved_dynamic_motion();
			if (body->motion->kind() != kind && kind != _havok_motion_kind_any_dynamic)
			{
				s_havok_saved_inertia inertia;
				c_havok_body_motion *saved_motion = body->motion;
				saved_motion->inertia(&inertia);
				c_havok_body_motion *created = havok_body_create_motion(kind, saved_motion->position, saved_motion->rotation,
					((s_mass_holder const *)saved_motion)->get_body_mass(),
					(s_havok_body_inertia_matrix const *)&inertia, saved_motion->local_center_of_mass);
				created->linear_damping = saved_motion->linear_damping;
				created->angular_damping = saved_motion->angular_damping;
				body->motion = created;
				saved_motion->havok_body_motion_destroy();
			}
			// The saved motion supplies mass, inertia and damping. Take the current pose and velocities
			// from the motion being replaced, then clear its saved pointer before destroying it.
			// replacement, previous and placed are written this way to match the original's code.
			c_havok_body_motion *const replacement = body->motion;
			old->snapshot_into(replacement);
			old->set_source(0);
			old->havok_body_motion_destroy();
		}
	}
	// Switch to fixed or keyframed motion at rest and preserve any dynamic motion.
	else
	{
		c_havok_body_motion *created;
		if (kind == _havok_motion_kind_fixed)
		{
			created = (c_havok_body_motion *)new c_havok_fixed_motion(body->motion->position, body->motion->rotation);
		}
		else
		{
			created = (c_havok_body_motion *)new c_havok_keyframed_motion(body->motion->position, body->motion->rotation);
		}
		if (current_is_dynamic)
		{
			c_havok_body_motion *const previous = body->motion;
			created->set_source(previous);
			body->motion = created;
		}
		else
		{
			c_havok_body_motion *old = body->motion;
			if (((s_havok_saved_motion_slot *)old)->havok_get_saved_dynamic_motion())
			{
				old->snapshot_into((c_havok_body_motion *)((s_havok_saved_motion_slot *)old)->havok_get_saved_dynamic_motion());
				created->set_source((c_havok_body_motion *)((s_havok_saved_motion_slot *)old)->havok_get_saved_dynamic_motion());
			}
			body->motion = created;
			delete old;
		}
	}
	// Collision queries now read the placement in the new motion. A body whose fixed status changed goes into
	// the world anew.
	c_havok_body_motion *const placed = body->motion;
	body->placement = placed->centers_and_axes;
	body->is_immovable = kind == _havok_motion_kind_fixed;
	if (world)
	{
		if (current == _havok_motion_kind_fixed)
		{
			((c_havok_entity_inserter *)world)->havok_world_reinsert_constrained_entity(
				(s_havok_world_entity *)this, (s_havok_entity_constraints const *)&constraints);
		}
		if (kind == _havok_motion_kind_fixed)
		{
			((c_havok_entity_inserter *)world)->havok_world_reinsert_entity((s_havok_world_entity *)this);
		}
	}
}
