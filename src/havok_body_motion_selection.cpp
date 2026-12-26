// @flags /O2 /GL- /GX
// Building a rigid body with the motion that its description asks for, and changing the kind of motion
// later. Havok is a third-party physics library.
#include <math.h>
#include "havok_body_mass.h"
#include <xmmintrin.h>
#include "sphere_motion.h"
#include "havok_body_motion_entity.h"
#include "havok_motion_description.h"

#include "havok_diagonal_motion.h"

#include "havok_motion_accessors.h"

enum e_havok_motion_kind
{
	_havok_motion_kind_any_dynamic = 1,
	_havok_motion_kind_sphere = 2,
	_havok_motion_kind_scaled_sphere = 3,
	_havok_motion_kind_diagonal_inertia = 4,
	_havok_motion_kind_mean_velocity = 5,
	_havok_motion_kind_keyframed = 6,
	_havok_motion_kind_fixed = 7
};

enum e_havok_memory_tag
{
	_havok_memory_tag_array = 0x12
};

enum
{
	k_havok_detached_constraint_stack_capacity = 0x10
};

#define k_havok_collision_motion_offset 0x60
#define k_havok_array_unowned_flag 0x80000000
#define k_havok_array_capacity_mask 0x7fffffff

// These slots read and change the motion while the body switches between motion kinds.
class c_havok_body_motion
{
public:
	virtual ~c_havok_body_motion() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	// Returns the motion kind.
	virtual int slot_6() { return 0; }
	// Sets the mass.
	virtual void slot_7(float value) {}
	virtual void slot_8() {}
	// Copies the inertia matrix to the caller.
	virtual void slot_9(void *matrix) {}
	virtual void slot_10() {}
	// Sets the inertia matrix.
	virtual void slot_11(void const *matrix) {}
	virtual void slot_12() {}
	virtual void slot_13() {}
	virtual void slot_14() {}
	// Sets the centre of mass.
	virtual void slot_15(void const *vector) {}
	virtual void slot_16() {}
	virtual void slot_17() {}
	virtual void slot_18() {}
	virtual void slot_19() {}
	// These slots set linear and angular velocity, respectively.
	virtual void slot_20(void const *value) {}
	virtual void slot_21(void const *value) {}
	virtual void slot_22() {}
	virtual void slot_23() {}
	virtual void slot_24() {}
	virtual void slot_25() {}
	virtual void slot_26() {}
	virtual void slot_27() {}
	virtual void slot_28() {}
	virtual void slot_29() {}
	// Copies the pose, sweep and transform into another motion, leaving its mass and damping intact.
	// Fixed motion writes zero velocities. Other motions copy their velocities.
	virtual void slot_30(c_havok_body_motion *other) {}
	// Saves the dynamic motion and copies its sweep radius and centres, keeping inverse mass zero.
	// Passing zero clears the saved pointer and leaves the copied values in place.
	virtual void slot_31(c_havok_body_motion *other) {}

	// Deletes the motion without a test for null. Written this way to match the original's code.
	void havok_body_motion_destroy() { delete this; }

	char unknown4[0x14 - 4];
	float linear_damping;
	float angular_damping;
	char unknown1c[0x20 - 0x1c];
	// The fourth component holds the inverse mass.
	float local_center_of_mass[4];
	float rotation[4];
	char unknown40[0xb0 - 0x40];
	float position[4];
};

// Each row of the 3 by 3 matrix occupies a four-component vector.
struct s_havok_body_inertia_matrix
{
	float rows[3][4];
};

struct s_havok_body_description
{
	char unknown0[0x20];
	__m128 position;
	__m128 rotation;
	__m128 linear_velocity;
	__m128 angular_velocity;
	s_havok_body_inertia_matrix rotational_inertia_matrix;
	__m128 local_center_of_mass;
	float inertial_mass;
	float linear_damping;
	float angular_damping;
	long friction;
	long restitution;
	char kind;
	char deactivator_type;
};

// Keyframed motion ignores mass, inertia and centre of mass. Any-dynamic motion selects sphere motion if
// the sum of absolute pairwise differences of the diagonal terms is below 10% of their sum. Otherwise it
// selects diagonal inertia.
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
		float const x = inertia_matrix->rows[0][0];
		float const y = inertia_matrix->rows[1][1];
		float const z = inertia_matrix->rows[2][2];
		float const sum = x + y + z;
		float const spread = (float)fabs(x - y) + (float)fabs(y - z) + (float)fabs(x - z);
		if (spread < sum * 0.1f)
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
		motion->slot_11(inertia_matrix);
		motion->slot_15(local_center_of_mass);
		motion->slot_7(mass);
	}
	return motion;
}

class hkBool
{
public:
	hkBool() {}

	char m_bool;
};

class hkRigidBody
{
public:
	hkBool body_is_simulating(void) const;
	void activate(void);
};

// The body selects a shared or per-body deactivator by kind.
class c_havok_entity_deactivator_view
{
public:
	void update(long value);
};

class c_havok_motion_radius_calculator
{
public:
	void havok_motion_compute_bounding_radius();
};

inline void c_havok_rigid_body::havok_body_activate_if_inactive()
{
	if (!((hkRigidBody const *)this)->body_is_simulating().m_bool && group != 0)
	{
		((hkRigidBody *)this)->activate();
	}
}

// Builds a body from the described shape, pose, friction and restitution. Fixed bodies skip
// velocity, damping and deactivator settings. Only nonfixed bodies with a shape compute a radius.
// @retail 0x311ba0
c_havok_rigid_body::c_havok_rigid_body(s_havok_body_description const *description) : c_havok_physics_entity(description)
{
	bool const never_moves = description->kind == _havok_motion_kind_fixed;
	if (never_moves)
	{
		is_immovable = true;
		part = (c_havok_body_motion *)new c_havok_fixed_motion(&description->position, &description->rotation);
		collision_motion = (char *)part + k_havok_collision_motion_offset;
	}
	else
	{
		part = havok_body_create_motion(description->kind, &description->position, &description->rotation,
			description->inertial_mass, &description->rotational_inertia_matrix, &description->local_center_of_mass);
		havok_body_activate_if_inactive();
		part->slot_20(&description->linear_velocity);
		havok_body_activate_if_inactive();
		part->slot_21(&description->angular_velocity);
		part->linear_damping = description->linear_damping;
		part->angular_damping = description->angular_damping;
		collision_motion = (char *)part + k_havok_collision_motion_offset;
		((c_havok_entity_deactivator_view *)this)->update(description->deactivator_type);
		if (shape != 0)
		{
			((c_havok_motion_radius_calculator *)this)->havok_motion_compute_bounding_radius();
		}
	}
	friction = description->friction;
	restitution = description->restitution;
}

// Fixed and keyframed motions can retain a dynamic motion for later use.
struct s_havok_saved_motion_slot
{
	long havok_get_saved_dynamic_motion() const;
};

// The world detaches and reinserts the body when it gains or loses fixed status.
class c_havok_indexed_island_entity;
struct s_havok_removable_constraint_list;
class c_havok_entity_remover
{
public:
	void havok_entity_transfer_fixed_connections(c_havok_indexed_island_entity *entity);
	void havok_entity_extract_world_constraints(c_havok_indexed_island_entity *entity, s_havok_removable_constraint_list *removed);
};

struct s_havok_world_entity;
struct s_havok_entity_constraints;
class c_havok_entity_inserter
{
public:
	void havok_world_reinsert_entity(s_havok_world_entity *member);
	void havok_world_reinsert_constrained_entity(s_havok_world_entity *member, s_havok_entity_constraints const *added);
};

// A set high bit in the capacity means the array does not own the constraint storage.
struct s_havok_detached_constraint_array
{
	long *data;
	long size;
	unsigned long capacity_and_flags;

	s_havok_detached_constraint_array() : data(0), size(0), capacity_and_flags(k_havok_array_unowned_flag) {}
	~s_havok_detached_constraint_array()
	{
		if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
		{
			g_havok_block_allocator->release_block(data, (capacity_and_flags & k_havok_array_capacity_mask) * sizeof(long), _havok_memory_tag_array);
		}
	}
};

// The constraint array starts with borrowed stack storage (havok_constraint_stack_storage.cpp).
struct s_havok_constraint_stack_array : s_havok_detached_constraint_array
{
	long *stack_block;
	long stack_capacity;

	s_havok_constraint_stack_array(long capacity);
	~s_havok_constraint_stack_array();
};

// The old motion supplies the inertia matrix for the new motion.
struct s_havok_saved_inertia
{
	__m128 rows[3];
};

// Dynamic motion excludes both keyframed and fixed motion.
static inline bool havok_motion_is_dynamic(int kind)
{
	return !(kind == _havok_motion_kind_fixed || kind == _havok_motion_kind_keyframed);
}

// Fixed and keyframed bodies can resume dynamic motion only if they saved a dynamic motion.
// Any-dynamic motion accepts any current or saved dynamic kind. Other dynamic kinds reuse or convert that motion.
// When fixed status changes, the world detaches and reinserts the body and adjusts its constraints.
// @retail 0x311e40
void c_havok_body_motion_view::havok_body_set_motion_type(int kind)
{
	// Skip when the motion kind already matches or cannot resume dynamic motion.
	c_havok_rigid_body *body = (c_havok_rigid_body *)this;
	int const current = body->part->slot_6();
	if (current == kind)
	{
		return;
	}
	bool const target_is_dynamic = havok_motion_is_dynamic(kind);
	bool const current_is_dynamic = havok_motion_is_dynamic(current);
	if (target_is_dynamic && !current_is_dynamic &&
		((s_havok_saved_motion_slot *)body->part)->havok_get_saved_dynamic_motion() == 0)
	{
		return;
	}

	// Leaving the fixed island saves the body's constraints for reinsertion. On the way in,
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
				c_havok_body_motion *old = body->part;
				s_havok_saved_inertia inertia;
				old->slot_9(&inertia);
				c_havok_body_motion *created = havok_body_create_motion(kind, old->position, old->rotation,
					((s_mass_holder const *)old)->get_body_mass(), (s_havok_body_inertia_matrix const *)&inertia, old->local_center_of_mass);
				old->slot_30(created);
				created->linear_damping = old->linear_damping;
				created->angular_damping = old->angular_damping;
				body->part = created;
				old->havok_body_motion_destroy();
			}
		}
		else
		{
			c_havok_body_motion *old = body->part;
			body->part = (c_havok_body_motion *)((s_havok_saved_motion_slot *)old)->havok_get_saved_dynamic_motion();
			if (body->part->slot_6() != kind && kind != _havok_motion_kind_any_dynamic)
			{
				s_havok_saved_inertia inertia;
				c_havok_body_motion *saved_motion = body->part;
				saved_motion->slot_9(&inertia);
				c_havok_body_motion *created = havok_body_create_motion(kind, saved_motion->position, saved_motion->rotation,
					((s_mass_holder const *)saved_motion)->get_body_mass(),
					(s_havok_body_inertia_matrix const *)&inertia, saved_motion->local_center_of_mass);
				created->linear_damping = saved_motion->linear_damping;
				created->angular_damping = saved_motion->angular_damping;
				body->part = created;
				saved_motion->havok_body_motion_destroy();
			}
			// The saved motion supplies mass, inertia and damping. Take the current pose and velocities
			// from the motion being replaced, then clear its saved pointer before destroying it.
			// replacement, previous and placed are written this way to match the original's code.
			c_havok_body_motion *const replacement = body->part;
			old->slot_30(replacement);
			old->slot_31(0);
			old->havok_body_motion_destroy();
		}
	}
	// Switch to fixed or keyframed motion and preserve any dynamic motion.
	else
	{
		c_havok_body_motion *created;
		if (kind == _havok_motion_kind_fixed)
		{
			created = (c_havok_body_motion *)new c_havok_fixed_motion(body->part->position, body->part->rotation);
		}
		else
		{
			created = (c_havok_body_motion *)new c_havok_keyframed_motion(body->part->position, body->part->rotation);
		}
		if (current_is_dynamic)
		{
			c_havok_body_motion *const previous = body->part;
			created->slot_31(previous);
			body->part = created;
		}
		else
		{
			c_havok_body_motion *old = body->part;
			if (((s_havok_saved_motion_slot *)old)->havok_get_saved_dynamic_motion())
			{
				old->slot_30((c_havok_body_motion *)((s_havok_saved_motion_slot *)old)->havok_get_saved_dynamic_motion());
				created->slot_31((c_havok_body_motion *)((s_havok_saved_motion_slot *)old)->havok_get_saved_dynamic_motion());
			}
			body->part = created;
			delete old;
		}
	}
	// Update the collision motion pointer and immovable flag, then reinsert into the world if fixed status changed.
	char *const placed = (char *)body->part;
	body->collision_motion = placed + k_havok_collision_motion_offset;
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
