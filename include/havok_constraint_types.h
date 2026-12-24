#ifndef HAVOK_CONSTRAINT_TYPES_H
#define HAVOK_CONSTRAINT_TYPES_H
// Havok (third-party physics library): the constraints between two bodies: their common base, and the ragdoll
// joint, the hinge with limits and the plain hinge, each with the description that it is made from.
#include "havok_bsp_surface_keys.h"
#include "havok_named_reference.h"
#include "havok_referenced_objects.h"
#include <xmmintrin.h>
#include "havok_matrix_compare.h"
struct s_havok_solver_input;
struct s_havok_solver_output;

// what the descriptions of all constraints begin with
struct s_havok_constraint_description
{
	s_havok_constraint_description();
	void *body_a;
	void *body_b;
	long priority;
};

// Adds nothing. It is a type of its own to match the original's code.
struct s_havok_rigid_constraint_description : s_havok_constraint_description
{
	s_havok_rigid_constraint_description();
};

// the space that a constraint needs in the solver's buffers
struct s_havok_constraint_info
{
	long maximum;
	long op_bytes;
	long result_bytes;
	long result_count;
};
struct s_havok_solver_result
{
	float impulse;
	float internal;
	s_havok_solver_result() : impulse(0.0f), internal(0.0f) {}
};

class hkEntity;

// What a constraint is told by the bodies that it listens to. A constraint has this interface at +8.
struct s_havok_constraint_interface
{
	virtual ~s_havok_constraint_interface() {}
	virtual void event_1(hkEntity *);
	virtual void event_2(hkEntity *);
	virtual void event_3(hkEntity *);
};

typedef c_havok_named_reference c_havok_constraint_reference;
void __cdecl havok_constraint_free_storage(void *object);

// The base of all constraints. v3 gives the record of the constraint's type, runtime the results that the
// solver writes, valid checks the settings, info reports the space that build then fills with rows for the
// solver.
class c_havok_constraint : public c_havok_constraint_reference, public s_havok_constraint_interface
{
public:
	void *body_a;
	void *body_b;
	void *owner;
	long priority;
	enum allocation_category { block_category = 0x27 };
	// flags keeps the size of the object for operator delete.
	static void *operator new(unsigned int size, allocation_category category = block_category)
	{
		c_havok_constraint *object = (c_havok_constraint *)g_havok_block_allocator->allocate_block(size, category);
		object->flags = (unsigned short)size;
		return object;
	}
	static void __cdecl operator delete(void *object, allocation_category)
	{
		havok_constraint_free_storage(object);
	}
	static void __cdecl operator delete(void *object)
	{
		g_havok_block_allocator->release_block(object,
			((c_havok_constraint *)object)->flags, 0x27);
	}
	void export_base(s_havok_constraint_description *description) const;
	void import_base(s_havok_constraint_description const *description);
	__forceinline c_havok_constraint() {}
	c_havok_constraint(s_havok_constraint_description const *description);
	virtual ~c_havok_constraint();
	virtual void *v3();
	virtual s_havok_solver_result *runtime() = 0;
	virtual long result_count() const = 0;
	virtual s_havok_matrix_comparison_result valid() const = 0;
	virtual long kind() const = 0;
	virtual void event_2(hkEntity *entity);
	virtual void build(s_havok_solver_input const *input, s_havok_solver_output *output) = 0;
	virtual void info(s_havok_constraint_info *output) const = 0;
	void set_entity_a(hkEntity *entity);
	void set_entity_b(hkEntity *entity);
};

// The base of the joints. It adds nothing to a constraint and is a type of its own to match the original's
// code.
class __declspec(novtable) havok_rigid_constraint : public c_havok_constraint
{
public:
	virtual ~havok_rigid_constraint();
	virtual void build(s_havok_solver_input const *, s_havok_solver_output *) = 0;
	havok_rigid_constraint(s_havok_constraint_description const *description)
		: c_havok_constraint(description) {}
};

// cone_limit is the cosine of the largest swing, plane_low and plane_high are the sines of their angles, and
// twist_low and twist_high are in radians.
struct s_havok_ragdoll_description : s_havok_rigid_constraint_description
{
	__m128 pivot_a, pivot_b, twist_a, plane_a, twist_b, plane_b;
	float cone_limit, plane_low, plane_high, twist_low, twist_high, friction;
};

// The two angles are in radians.
struct s_havok_limited_hinge_description : s_havok_rigid_constraint_description
{
	__m128 pivot_a, pivot_b, axle_a, axle_b, perp_a, perp_b, reference_b;
	float angle_min, angle_max, friction;
};
struct s_havok_hinge_description : s_havok_rigid_constraint_description
{
	__m128 pivot_a, pivot_b, axle_b, axle_a, perpendicular_a;
};

// A joint for ragdolls: the two pivots stay together, and the swing and the twist have limits.
class c_havok_ragdoll : public havok_rigid_constraint
{
public:
	c_havok_ragdoll(s_havok_ragdoll_description const *description);
	__m128 pivot_a, twist_a, plane_a, pivot_b, twist_b, plane_b;
	float cone_limit, plane_low, plane_high, twist_low, twist_high, friction;
	s_havok_solver_result results[9];
	virtual void *v3();
	virtual void build(s_havok_solver_input const *input, s_havok_solver_output *output);
	void export_description(s_havok_ragdoll_description *description) const;
	void set_strength(float strength);
	void import_fields(s_havok_ragdoll_description const *description);
	void build_swing_limits(__m128 const &twist, __m128 const &cone, __m128 const &plane,
		s_havok_solver_input const *input, s_havok_solver_output *output) const;
	void import_description(s_havok_ragdoll_description const *description);
	virtual s_havok_solver_result *runtime();
	virtual long result_count() const { return 9; }
	virtual s_havok_matrix_comparison_result valid() const;
	virtual long kind() const { return 7; }
	virtual void info(s_havok_constraint_info *output) const;
};

// A hinge that turns about its axle between two angles.
class c_havok_limited_hinge : public havok_rigid_constraint
{
public:
	c_havok_limited_hinge(s_havok_limited_hinge_description const *description);
	__m128 pivot_a, axle_a, perp_a, perp_b, pivot_b, axle_b, reference_b;
	s_havok_solver_result results[7];
	float angle_min, angle_max, friction, previous_angle;
	virtual void *v3();
	virtual void build(s_havok_solver_input const *input, s_havok_solver_output *output);
	void export_description(s_havok_limited_hinge_description *description) const;
	virtual s_havok_solver_result *runtime();
	virtual long result_count() const { return 7; }
	virtual s_havok_matrix_comparison_result valid() const;
	virtual long kind() const { return 2; }
	void import_fields(s_havok_limited_hinge_description const *description);
	void import_description(s_havok_limited_hinge_description const *description);
	virtual void info(s_havok_constraint_info *output) const;
};

// A hinge that turns freely about its axle.
class c_havok_hinge : public havok_rigid_constraint
{
public:
	c_havok_hinge(s_havok_hinge_description const *description);
	__m128 pivot_a, axle_a, perpendicular_a, pivot_b, axle_b;
	s_havok_solver_result results[5];
	virtual void *v3();
	virtual void build(s_havok_solver_input const *input, s_havok_solver_output *output);
	void export_description(s_havok_hinge_description *description) const;
	void import_fields(s_havok_hinge_description const *description);
	virtual s_havok_solver_result *runtime();
	virtual long result_count() const { return 5; }
	virtual s_havok_matrix_comparison_result valid() const;
	virtual long kind() const { return 1; }
	void import_description(s_havok_hinge_description const *description);
	virtual void info(s_havok_constraint_info *output) const;
};
#endif
