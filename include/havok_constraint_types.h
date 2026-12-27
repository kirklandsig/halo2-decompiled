/* c_havok_constraint connects two bodies and gives joints and contacts a common solver interface.
   The joint descriptions start at s_havok_ragdoll_description and give the pivots and axes in
   each body's local frame. The ragdoll, limited hinge and free hinge classes follow. */

#ifndef HAVOK_CONSTRAINT_TYPES_H
#define HAVOK_CONSTRAINT_TYPES_H

#include "havok_object_base.h"
#include "havok_named_reference.h"
#include "havok_referenced_objects.h"
#include <xmmintrin.h>
#include "havok_matrix_compare.h"
#include "havok_constraint_info.h"

enum
{
	_havok_constraint_kind_hinge = 1,
	_havok_constraint_kind_limited_hinge = 2,
	_havok_constraint_kind_ragdoll = 7
};

struct s_havok_solver_input;
struct s_havok_solver_output;

/* A fresh description starts with two null bodies and priority zero. */
struct s_havok_constraint_description
{
	s_havok_constraint_description();
	void *body_a;
	void *body_b;
	long priority;
};

/* Adds nothing. It is a type of its own to match the original's code. */
struct s_havok_rigid_constraint_description : s_havok_constraint_description
{
	s_havok_rigid_constraint_description();
};

/* Each solver row handles one direction of force or torque. A contact normal starts a new
   operation or joins the preceding normal in a two-row operation. */
#define k_havok_contact_row_starts_operation 0
#define k_havok_contact_row_pairs_with_previous 1

/* Each row of a joint has a result that starts at zero. The stride is in bytes. */
#define k_havok_solver_result_stride 8

struct s_havok_solver_result
{
	float impulse;
	float error; // Friction rows multiply this by the solver's error scale
	s_havok_solver_result() : impulse(0.0f), error(0.0f) {}
};

class hkEntity;

/* Bodies notify their constraints through this interface. Its default handlers do nothing. */
struct s_havok_constraint_interface
{
	virtual ~s_havok_constraint_interface() {}
	virtual void on_entity_destroyed(hkEntity *);
	virtual void on_entity_removed(hkEntity *);
	virtual void unknown_entity_callback(hkEntity *); /* No code here calls or overrides it. */
};

typedef c_havok_named_reference c_havok_constraint_reference;

/* Returns a partially constructed constraint to the allocator using its stored size. */
void __cdecl havok_constraint_free_storage(void *object);

/* For joints, get_type_descriptor returns the type record and runtime points to the solver results. Contacts return
   null from both. The solver uses info to reserve space for the rows that build writes. */
class c_havok_constraint : public c_havok_constraint_reference, public s_havok_constraint_interface
{
public:
	void *body_a;
	void *body_b;
	void *owner;
	long priority;
	enum allocation_category { block_category = 0x27 };
	/* Allocates storage for the constraint and saves its size in size_and_flags for operator delete. */
	static void *operator new(unsigned int size, allocation_category category = block_category)
	{
		c_havok_constraint *object = (c_havok_constraint *)g_havok_block_allocator->allocate_block(size,
			category);
		object->size_and_flags = (unsigned short)size;
		return object;
	}
	static void __cdecl operator delete(void *object, allocation_category)
	{
		havok_constraint_free_storage(object);
	}
	static void __cdecl operator delete(void *object)
	{
		g_havok_block_allocator->release_block(object,
			((c_havok_constraint *)object)->size_and_flags, block_category);
	}

	/* Exports both bodies and priority. Import changes only priority. */
	void export_base(s_havok_constraint_description *description) const;
	void import_base(s_havok_constraint_description const *description);
	__forceinline c_havok_constraint() {}
	c_havok_constraint(s_havok_constraint_description const *description);
	virtual ~c_havok_constraint();
	virtual void *get_type_descriptor();
	virtual s_havok_solver_result *runtime() = 0;
	virtual long result_count() const = 0;
	virtual s_havok_bool_result valid() const = 0;
	/* Returns the Havok kind. The physics model uses a separate numbering for constraint_type. */
	virtual long kind() const = 0;
	/* Asks the owning island to remove this constraint when either body leaves the world.
	   An island groups bodies that the solver handles together and owns their constraints.
	   Does nothing without an owner. Contacts override this handler to ignore the event. */
	virtual void on_entity_removed(hkEntity *entity);
	virtual void build(s_havok_solver_input const *input, s_havok_solver_output *output) = 0;
	virtual void info(s_havok_constraint_info *output) const = 0;

	/* Each setter listens to and retains the new body before releasing the old one. Null detaches it. */
	void set_entity_a(hkEntity *entity);
	void set_entity_b(hkEntity *entity);
};

/* The base of the joints. It adds nothing to a constraint and is a type of its own to match the original's
   code. */
class __declspec(novtable) c_havok_rigid_constraint : public c_havok_constraint
{
public:
	virtual ~c_havok_rigid_constraint();
	virtual void build(s_havok_solver_input const *input, s_havok_solver_output *output) = 0;
	c_havok_rigid_constraint(s_havok_constraint_description const *description)
		: c_havok_constraint(description) {}
};

/* The ragdoll builder specifies the swing and twist axes in each body's local frame. */
struct s_havok_ragdoll_description : s_havok_rigid_constraint_description
{
	__m128 pivot_a;
	__m128 pivot_b;
	__m128 plane_axis_a;
	__m128 plane_axis_b;
	__m128 twist_axis_a;
	__m128 twist_axis_b;
	float cone_limit; // Cosine of the maximum swing
	float plane_low; // Sine of the lower plane angle
	float plane_high; // Sine of the upper plane angle
	float twist_low; // Radians
	float twist_high; // Radians
	float friction;
};

/* A limited hinge measures its angle in radians from the two reference directions. */
struct s_havok_limited_hinge_description : s_havok_rigid_constraint_description
{
	__m128 pivot_a;
	__m128 pivot_b;
	__m128 axle_a;
	__m128 axle_b;
	__m128 perp_a;
	__m128 reference_a;
	__m128 reference_b;
	float angle_min;
	float angle_max;
	float friction;
};

/* A free hinge stores a pivot on each body, two perpendiculars on A and the axle on B. */
struct s_havok_hinge_description : s_havok_rigid_constraint_description
{
	__m128 pivot_a;
	__m128 pivot_b;
	__m128 axle_b;
	__m128 first_perpendicular_a;
	__m128 second_perpendicular_a;
};

/* A ragdoll joint keeps two pivots together and limits swing and twist. */
class c_havok_ragdoll : public c_havok_rigid_constraint
{
public:
	/* The solver writes one result for each row, in the order of the rows. */
	enum
	{
		k_limit_row_count = 3, /* The cone and plane limits on swing, then the twist limit. */
		k_pivot_row_count = 3, /* Hold the pivots together along the axes of the world. */
		k_friction_row_count = 3, /* One along each axis of body A. */
		k_frictionless_result_count = k_limit_row_count + k_pivot_row_count,
		k_result_count = k_frictionless_result_count + k_friction_row_count
	};

	c_havok_ragdoll(s_havok_ragdoll_description const *description);
	__m128 pivot_a;
	__m128 plane_axis_a;
	__m128 twist_axis_a;
	__m128 pivot_b;
	__m128 plane_axis_b;
	__m128 twist_axis_b;
	float cone_limit; // Cosine of the maximum swing
	float plane_low; // Sine of the lower plane angle
	float plane_high; // Sine of the upper plane angle
	float twist_low; // Radians
	float twist_high; // Radians
	float friction;
	s_havok_solver_result results[k_result_count];

	virtual void *get_type_descriptor();
	virtual void build(s_havok_solver_input const *input, s_havok_solver_output *output);
	void export_description(s_havok_ragdoll_description *description) const;
	/* Sets friction and reports the change in solver space to the owner. */
	void set_friction(float friction_strength);
	/* Copies pivots, axes, limits and friction. import_description also copies priority. */
	void import_fields(s_havok_ragdoll_description const *description);
	/* Builds solver rows for the cone and plane limits on the joint's swing.
	   The three axes are in world space.
	   Skips limits whose axes are too close to parallel to give a stable rotation axis. */
	void build_swing_limits(__m128 const &world_twist_axis_a, __m128 const &world_twist_axis_b,
		__m128 const &world_plane_axis_b,
		s_havok_solver_input const *input, s_havok_solver_output *output) const;
	void import_description(s_havok_ragdoll_description const *description);
	virtual s_havok_solver_result *runtime();
	virtual long result_count() const { return k_result_count; }

	/* Returns true if both bodies have unit plane and twist axes, the cone cosine is in
	   [-1, 1] and neither the plane limits nor the twist limits are reversed. */
	virtual s_havok_bool_result valid() const;
	virtual long kind() const { return _havok_constraint_kind_ragdoll; }

	/* Reports the solver space needed for the ragdoll joint.
	   Nonzero friction reserves three extra results. Only positive friction uses them. */
	virtual void info(s_havok_constraint_info *output) const;
};

/* A hinge that turns about its axle between two angles. */
class c_havok_limited_hinge : public c_havok_rigid_constraint
{
public:
	enum { k_result_count = 7 };

	c_havok_limited_hinge(s_havok_limited_hinge_description const *description);
	__m128 pivot_a;
	__m128 axle_a;
	__m128 perp_a;
	__m128 reference_a;
	__m128 pivot_b;
	__m128 axle_b;
	__m128 reference_b;
	s_havok_solver_result results[k_result_count];

	float angle_min; // Radians
	float angle_max; // Radians
	float friction;
	float previous_angle; // Radians, reset to zero on import to track crossings of pi
	virtual void *get_type_descriptor();
	virtual void build(s_havok_solver_input const *input, s_havok_solver_output *output);
	void export_description(s_havok_limited_hinge_description *description) const;
	virtual s_havok_solver_result *runtime();
	virtual long result_count() const { return k_result_count; }

	/* Returns true if the axes pass the length and perpendicularity checks and angle_max
	   is at most one turn above angle_min. Reversed limits can pass.
	   Both axles, perp_a and reference_a must have unit length. perp_a must be perpendicular
	   to reference_a. reference_b must be perpendicular to axle_b but its length is unchecked. */
	virtual s_havok_bool_result valid() const;
	virtual long kind() const { return _havok_constraint_kind_limited_hinge; }
	/* Resets the previous angle and keeps the new settings even if validation fails. */
	void import_fields(s_havok_limited_hinge_description const *description);
	void import_description(s_havok_limited_hinge_description const *description);
	virtual void info(s_havok_constraint_info *output) const;
};

/* A hinge that turns freely about its axle. */
class c_havok_hinge : public c_havok_rigid_constraint
{
public:
	enum { k_result_count = 5 };

	c_havok_hinge(s_havok_hinge_description const *description);
	__m128 pivot_a;
	__m128 first_perpendicular_a;
	__m128 second_perpendicular_a;
	__m128 pivot_b;
	__m128 axle_b;
	s_havok_solver_result results[k_result_count];

	virtual void *get_type_descriptor();
	virtual void build(s_havok_solver_input const *input, s_havok_solver_output *output);
	void export_description(s_havok_hinge_description *description) const;
	/* Copies pivots and axes. import_description also copies priority. Both ignore validation failure. */
	void import_fields(s_havok_hinge_description const *description);
	virtual s_havok_solver_result *runtime();
	virtual long result_count() const { return k_result_count; }

	/* Returns true if the two directions on A are perpendicular and both directions
	   and the axle on B have unit length. */
	virtual s_havok_bool_result valid() const;
	virtual long kind() const { return _havok_constraint_kind_hinge; }
	void import_description(s_havok_hinge_description const *description);
	virtual void info(s_havok_constraint_info *output) const;
};

#endif
