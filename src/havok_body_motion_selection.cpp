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

// a body's motion, with the slots that this file calls
class c_havok_body_motion
{
public:
	virtual ~c_havok_body_motion() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	// the kind of motion
	virtual int slot_6() { return 0; }
	// sets the mass
	virtual void slot_7(float value) {}
	virtual void slot_8() {}
	// gives the inertia matrix
	virtual void slot_9(void *matrix) {}
	virtual void slot_10() {}
	// sets the inertia matrix
	virtual void slot_11(void const *matrix) {}
	virtual void slot_12() {}
	virtual void slot_13() {}
	virtual void slot_14() {}
	// sets the centre of mass
	virtual void slot_15(void const *vector) {}
	virtual void slot_16() {}
	virtual void slot_17() {}
	virtual void slot_18() {}
	virtual void slot_19() {}
	// set the linear and the angular velocity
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
	// copies the pose and the velocities into another motion
	virtual void slot_30(c_havok_body_motion *other) {}
	// sets the moving motion that a keyframed or fixed one keeps, 0 for none
	virtual void slot_31(c_havok_body_motion *other) {}

	// Deletes the motion without a test for null. Written this way to match the original's code.
	void havok_body_motion_destroy() { delete this; }

	char unknown4[0x14 - 4];
	float linear_damping;
	float angular_damping;
	char unknown1c[0x20 - 0x1c];
	// the fourth component is the inverse mass
	float local_center_of_mass[4];
	float rotation[4];
	char unknown40[0xb0 - 0x40];
	float position[4];
};

// a 3x3 matrix, one row to a vector
struct s_havok_body_inertia_matrix
{
	float rows[3][4];
};

// a rigid body's description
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

// Creates a motion of the given kind at a position (first) and rotation (second). value is the mass, matrix
// the inertia and vector the centre of mass; a keyframed motion takes none of them. Kind 1 becomes a sphere
// motion when the three differences between the diagonal terms add up to less than a tenth of the terms'
// sum, and otherwise a diagonal inertia motion.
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

// the body as the functions that test and wake it see it
class hkRigidBody
{
public:
	hkBool body_is_simulating(void) const;
	void activate(void);
};

// the body as the function that gives it a deactivator of a kind sees it
class c_havok_entity_deactivator_view
{
public:
	void update(long value);
};

// the body as havok_motion_compute_bounding_radius sees it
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

// Builds a rigid body with the shape and motion of its description. A fixed body (kind 7) takes only the
// pose, friction and restitution. The others also get velocities, damping, a deactivator and, with a shape,
// a radius.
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

// a motion as the holder of its inverse mass; get_inverse_scale gives the mass
struct s_scale_holder
{
	float get_inverse_scale() const;
};

// a keyframed or fixed motion as the holder of the moving motion that it keeps, if any
struct s_havok_saved_motion_slot
{
	long havok_get_saved_dynamic_motion() const;
};

// the world as it takes out and puts back a body that becomes fixed or stops being fixed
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

// an array of constraints; the high bit of the capacity marks storage that it does not own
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

// the same with its first storage in the allocator's stack area (havok_constraint_stack_storage.cpp)
struct s_havok_constraint_stack_array : s_havok_detached_constraint_array
{
	long *stack_block;
	long stack_capacity;

	s_havok_constraint_stack_array(long capacity);
	~s_havok_constraint_stack_array();
};

// an inertia matrix as a motion gives it
struct s_havok_saved_inertia
{
	__m128 rows[3];
};

// Tells whether a kind is a moving motion. The keyframed (6) and fixed (7) kinds are not.
static inline bool havok_motion_is_dynamic(int kind)
{
	return !(kind == 7 || kind == 6);
}

// Changes the kind of the body's motion. A change between moving kinds builds the new motion from the old
// one's state. A body that becomes keyframed or fixed keeps its moving motion and gets it back when it moves
// again; without one, the request to move is ignored. Kind 1 accepts any moving motion. A body that becomes
// fixed or stops being fixed is taken out of the world and put back, with its constraints.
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
