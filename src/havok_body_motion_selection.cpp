// @flags /O2 /GL- /GX
// Building a rigid body with the motion that its description asks for, and changing the kind of motion
// later. Kinds: 1 chosen by the inertia, 2 sphere, 3 scaled sphere, 4 diagonal inertia, 5 mean velocity, 6
// keyframed, 7 fixed. Havok is a third-party physics library.
#include <math.h>
#include <xmmintrin.h>
#include "sphere_motion.h"
#include "havok_body_motion_entity.h"
#include "havok_motion_description.h"

#include "havok_diagonal_motion.h"

#include "havok_motion_accessors.h"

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
	// Copies the pose and velocities into another motion.
	virtual void slot_30(c_havok_body_motion *other) {}
	// Saves a dynamic motion on a keyframed or fixed motion. Passing zero clears it.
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

// The arguments first and second give position and rotation. Keyframed motion ignores mass (value), inertia
// (matrix) and centre of mass (vector). Kind 1 selects sphere motion if the sum of absolute pairwise
// differences of the diagonal terms is below 10% of their sum. Otherwise it selects diagonal inertia.
// @retail 0x311940
static c_havok_body_motion *__cdecl havok_body_create_motion(int kind, void const *first, void const *second,
	float value, s_havok_body_inertia_matrix const *matrix, void const *vector)
{
	// Written this way to match the original's code, which keeps the kind on the stack.
	int const *kind_reference = &kind;
	c_havok_body_motion *part;
	switch (kind)
	{
	case 2:
		part = (c_havok_body_motion *)new c_havok_sphere_motion(first, second);
		break;
	case 4:
		part = (c_havok_body_motion *)new c_havok_diagonal_inertia_motion(first, second);
		break;
	case 3:
		part = (c_havok_body_motion *)new c_havok_scaled_sphere_motion(first, second);
		break;
	case 5:
		part = (c_havok_body_motion *)new c_havok_mean_velocity_motion(first, second);
		break;
	case 1:
	{
		float const x = matrix->rows[0][0];
		float const y = matrix->rows[1][1];
		float const z = matrix->rows[2][2];
		float const sum = x + y + z;
		float const spread = (float)fabs(x - y) + (float)fabs(y - z) + (float)fabs(x - z);
		if (spread < sum * 0.1f)
		{
			part = (c_havok_body_motion *)new c_havok_sphere_motion(first, second);
		}
		else
		{
			part = (c_havok_body_motion *)new c_havok_diagonal_inertia_motion(first, second);
		}
		break;
	}
	case 6:
		part = (c_havok_body_motion *)new c_havok_keyframed_motion(first, second);
		break;
	default:
		part = (c_havok_body_motion *)new c_havok_fixed_motion(first, second);
		break;
	}
	if (kind != 6)
	{
		part->slot_11(matrix);
		part->slot_15(vector);
		part->slot_7(value);
	}
	return part;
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

// Builds a body from the described shape, pose, friction and restitution. Fixed bodies (7) skip
// velocity, damping and deactivator settings. Only nonfixed bodies with a shape compute a radius.
// @retail 0x311ba0
c_havok_rigid_body::c_havok_rigid_body(s_havok_body_description const *description) : c_havok_physics_entity(description)
{
	bool const is_kind_7 = description->kind == 7;
	if (is_kind_7)
	{
		kind_7 = true;
		part = (c_havok_body_motion *)new c_havok_fixed_motion(&description->position, &description->rotation);
		collision_motion = (char *)part + 0x60;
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
		collision_motion = (char *)part + 0x60;
		((c_havok_entity_deactivator_view *)this)->update(description->deactivator_type);
		if (shape != 0)
		{
			((c_havok_motion_radius_calculator *)this)->havok_motion_compute_bounding_radius();
		}
	}
	friction = description->friction;
	restitution = description->restitution;
}

// get_inverse_scale converts inverse mass to mass, returning zero for zero inverse mass.
struct s_scale_holder
{
	float get_inverse_scale() const;
};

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

	s_havok_detached_constraint_array() : data(0), size(0), capacity_and_flags(0x80000000) {}
	~s_havok_detached_constraint_array()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(long), 0x12);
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

// Dynamic motion excludes both keyframed (6) and fixed (7) motion.
static inline bool havok_motion_is_dynamic(int kind)
{
	return !(kind == 7 || kind == 6);
}

// Fixed and keyframed bodies can resume dynamic motion only if they saved a dynamic motion.
// Kind 1 accepts any current or saved dynamic kind. Other dynamic kinds reuse or convert that motion.
// When fixed status changes, the world detaches and reinserts the body and adjusts its constraints.
// @retail 0x311e40
void c_havok_body_motion_view::havok_body_set_motion_type(int kind)
{
	c_havok_rigid_body *body = (c_havok_rigid_body *)this;
	int const current = body->part->slot_6();
	if (current == kind)
	{
		return;
	}
	bool const moves = havok_motion_is_dynamic(kind);
	bool const moved = havok_motion_is_dynamic(current);
	if (moves && !moved && ((s_havok_saved_motion_slot *)body->part)->havok_get_saved_dynamic_motion() == 0)
	{
		return;
	}
	void *const world = body->world;
	s_havok_constraint_stack_array constraints(0x10);
	if (world)
	{
		if (current == 7)
		{
			((c_havok_entity_remover *)world)->havok_entity_extract_world_constraints((c_havok_indexed_island_entity *)this, (s_havok_removable_constraint_list *)&constraints);
		}
		if (kind == 7)
		{
			((c_havok_entity_remover *)world)->havok_entity_transfer_fixed_connections((c_havok_indexed_island_entity *)this);
		}
	}
	if (moves)
	{
		if (moved)
		{
			if (kind != 1)
			{
				c_havok_body_motion *old = body->part;
				s_havok_saved_inertia inertia;
				old->slot_9(&inertia);
				c_havok_body_motion *created = havok_body_create_motion(kind, old->position, old->rotation,
					((s_scale_holder const *)old)->get_inverse_scale(), (s_havok_body_inertia_matrix const *)&inertia, old->local_center_of_mass);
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
			if (body->part->slot_6() != kind && kind != 1)
			{
				s_havok_saved_inertia inertia;
				c_havok_body_motion *underneath = body->part;
				underneath->slot_9(&inertia);
				c_havok_body_motion *created = havok_body_create_motion(kind, underneath->position, underneath->rotation,
					((s_scale_holder const *)underneath)->get_inverse_scale(), (s_havok_body_inertia_matrix const *)&inertia, underneath->local_center_of_mass);
				created->linear_damping = underneath->linear_damping;
				created->angular_damping = underneath->angular_damping;
				body->part = created;
				underneath->havok_body_motion_destroy();
			}
			// This local, previous and placed are written this way to match the original's code.
			c_havok_body_motion *const replacement = body->part;
			old->slot_30(replacement);
			old->slot_31(0);
			old->havok_body_motion_destroy();
		}
	}
	else
	{
		c_havok_body_motion *created;
		if (kind == 7)
		{
			created = (c_havok_body_motion *)new c_havok_fixed_motion(body->part->position, body->part->rotation);
		}
		else
		{
			created = (c_havok_body_motion *)new c_havok_keyframed_motion(body->part->position, body->part->rotation);
		}
		if (moved)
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
	char *const placed = (char *)body->part;
	body->collision_motion = placed + 0x60;
	body->kind_7 = kind == 7;
	if (world)
	{
		if (current == 7)
		{
			((c_havok_entity_inserter *)world)->havok_world_reinsert_constrained_entity((s_havok_world_entity *)this, (s_havok_entity_constraints const *)&constraints);
		}
		if (kind == 7)
		{
			((c_havok_entity_inserter *)world)->havok_world_reinsert_entity((s_havok_world_entity *)this);
		}
	}
}
