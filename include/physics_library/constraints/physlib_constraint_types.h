/* c_physlib_constraint connects two bodies and gives joints and contacts a common solver interface.
   The joint descriptions start at s_physlib_ragdoll_description and give the pivots and axes in
   each body's local frame. The ragdoll, limited hinge and free hinge classes follow. */

#ifndef PHYSLIB_CONSTRAINT_TYPES_H
#define PHYSLIB_CONSTRAINT_TYPES_H

#include "physlib_object_base.h"
#include "physlib_named_reference.h"
#include "physlib_referenced_objects.h"
#include <xmmintrin.h>
#include "physlib_matrix_compare.h"
#include "physlib_constraint_info.h"

enum
{
	_physlib_constraint_kind_hinge = 1,
	_physlib_constraint_kind_limited_hinge = 2,
	_physlib_constraint_kind_ragdoll = 7
};

struct s_physlib_solver_input;
struct s_physlib_solver_output;

/* A fresh description starts with two null bodies and priority zero. */
struct s_physlib_constraint_description
{
	s_physlib_constraint_description();
	void *body_a;
	void *body_b;
	long priority;
};

/* Adds nothing. It is a type of its own to match the original's code. */
struct s_physlib_rigid_constraint_description : s_physlib_constraint_description
{
	s_physlib_rigid_constraint_description();
};

/* Each solver row handles one direction of force or torque. An operation is an entry in the
   stream that tells the solver how to use the rows. A contact normal starts a new
   operation or joins the preceding normal in a two-row operation. */
#define k_physlib_contact_row_starts_operation 0
#define k_physlib_contact_row_pairs_with_previous 1

/* Each row of a joint has a result that starts at zero. The stride is in bytes. */
#define k_physlib_solver_result_stride 8

struct s_physlib_solver_result
{
	float impulse;
	float error; // In a friction row, the remaining distance or angle used to calculate the next correction
	s_physlib_solver_result() : impulse(0.0f), error(0.0f) {}
};

class c_physlib_entity_view;

/* Bodies notify their constraints through this interface. Its default handlers do nothing. */
struct s_physlib_constraint_interface
{
	virtual ~s_physlib_constraint_interface() {}
	virtual void on_entity_destroyed(c_physlib_entity_view *);
	virtual void on_entity_removed(c_physlib_entity_view *);
	virtual void unknown_entity_callback(c_physlib_entity_view *); /* No code here calls or overrides it. */
};

typedef c_physlib_named_reference c_physlib_constraint_reference;

/* Frees the storage of a partially constructed constraint using its stored size. */
void __cdecl physlib_constraint_free_storage(void *object);

/* Ties two bodies together as a joint or keeps them apart as a contact. The solver uses info to reserve space
   for the rows that build writes. For joints, get_type_descriptor returns the type record and runtime points to
   the solver results. Contacts return null from both. */
class c_physlib_constraint : public c_physlib_constraint_reference, public s_physlib_constraint_interface
{
public:
	void *body_a;
	void *body_b;
	void *owner;
	long priority;
	enum { block_category = 0x27 };
	PHYSLIB_REFERENCED_NEW(block_category)

	/* Exports both bodies and priority. Import changes only priority. */
	void export_base(s_physlib_constraint_description *description) const;
	void import_base(s_physlib_constraint_description const *description);
	__forceinline c_physlib_constraint() {}
	c_physlib_constraint(s_physlib_constraint_description const *description);
	virtual ~c_physlib_constraint();
	virtual void *get_type_descriptor();
	virtual s_physlib_solver_result *runtime() = 0;
	virtual long result_count() const = 0;
	virtual s_physlib_bool_result valid() const = 0;
	/* Returns the kind in the physics library's numbering. The physics model uses a separate numbering for
	   constraint_type. */
	virtual long kind() const = 0;
	/* Asks the owning island to remove this constraint when either body leaves the world.
	   An island groups bodies that the solver handles together and owns their constraints.
	   Does nothing without an owner. Contacts override this handler to ignore the event. */
	virtual void on_entity_removed(c_physlib_entity_view *entity);
	virtual void build(s_physlib_solver_input const *input, s_physlib_solver_output *output) = 0;
	virtual void info(s_physlib_constraint_info *output) const = 0;

	/* Each setter listens to and retains the new body before releasing the old one. Null detaches it. */
	void set_entity_a(c_physlib_entity_view *entity);
	void set_entity_b(c_physlib_entity_view *entity);
};

/* The base of the joints. It adds nothing to a constraint and is a type of its own to match the original's
   code. */
class __declspec(novtable) c_physlib_rigid_constraint : public c_physlib_constraint
{
public:
	virtual ~c_physlib_rigid_constraint();
	virtual void build(s_physlib_solver_input const *input, s_physlib_solver_output *output) = 0;
	c_physlib_rigid_constraint(s_physlib_constraint_description const *description)
		: c_physlib_constraint(description) {}
};

/* The ragdoll builder specifies a plane axis and a twist axis in each body's local frame.
   The angle between the twist axes measures swing. B's plane axis is normal to the plane
   that limits A's swing. The turn between the plane axes about the bisector of the twist
   axes measures twist. */
struct s_physlib_ragdoll_description : s_physlib_rigid_constraint_description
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

/* A limited hinge measures its angle in radians from the two reference directions.
   perpendicular_a is the direction on A perpendicular to both axle_a and reference_a. The solver
   measures the angle with it. */
struct s_physlib_limited_hinge_description : s_physlib_rigid_constraint_description
{
	__m128 pivot_a;
	__m128 pivot_b;
	__m128 axle_a;
	__m128 axle_b;
	__m128 perpendicular_a;
	__m128 reference_a;
	__m128 reference_b;
	float angle_min;
	float angle_max;
	float friction;
};

/* A free hinge stores a pivot on each body, two perpendiculars on A and the axle on B. */
struct s_physlib_hinge_description : s_physlib_rigid_constraint_description
{
	__m128 pivot_a;
	__m128 pivot_b;
	__m128 axle_b;
	__m128 first_perpendicular_a;
	__m128 second_perpendicular_a;
};

/* A ragdoll joint keeps two pivots together and limits swing and twist. */
class c_physlib_ragdoll : public c_physlib_rigid_constraint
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

	c_physlib_ragdoll(s_physlib_ragdoll_description const *description);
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
	s_physlib_solver_result results[k_result_count];

	virtual void *get_type_descriptor();
	virtual void build(s_physlib_solver_input const *input, s_physlib_solver_output *output);
	void export_description(s_physlib_ragdoll_description *description) const;
	/* Sets friction and reports the change in solver space to the owner. */
	void set_friction(float friction_strength);
	/* Copies pivots, axes, limits and friction. import_description also copies priority. */
	void import_fields(s_physlib_ragdoll_description const *description);
	/* Builds solver rows for the cone and plane limits on the joint's swing.
	   The three axes are in world space.
	   Skips limits whose axes are too close to parallel to give a stable rotation axis. */
	void build_swing_limits(__m128 const &world_twist_axis_a, __m128 const &world_twist_axis_b,
		__m128 const &world_plane_axis_b,
		s_physlib_solver_input const *input, s_physlib_solver_output *output) const;
	void import_description(s_physlib_ragdoll_description const *description);
	virtual s_physlib_solver_result *runtime();
	virtual long result_count() const { return k_result_count; }

	/* Returns true if both bodies have unit plane and twist axes, the cone cosine is in
	   [-1, 1] and neither the plane limits nor the twist limits are reversed. */
	virtual s_physlib_bool_result valid() const;
	virtual long kind() const { return _physlib_constraint_kind_ragdoll; }

	/* Reports the solver space needed for the ragdoll joint.
	   Nonzero friction reserves three extra results. Only positive friction uses them. */
	virtual void info(s_physlib_constraint_info *output) const;
};

/* A hinge that turns about its axle between two angles. */
class c_physlib_limited_hinge : public c_physlib_rigid_constraint
{
public:
	/* Two rows align the axles, one limits the angle and three hold the pivots together.
	   The solver writes a seventh row for friction only when friction is nonzero.
	   Its result slot is always reserved. */
	enum
	{
		k_alignment_row_count = 2, /* Hold the axles parallel. */
		k_limit_row_count = 1, /* Keeps the angle between its two limits. */
		k_pivot_row_count = 3, /* Hold the pivots together along the axes of the world. */
		k_friction_row_count = 1, /* About the axle. */
		k_frictionless_result_count = k_alignment_row_count + k_limit_row_count + k_pivot_row_count,
		k_result_count = k_frictionless_result_count + k_friction_row_count
	};

	c_physlib_limited_hinge(s_physlib_limited_hinge_description const *description);
	__m128 pivot_a;
	__m128 axle_a;
	__m128 perpendicular_a;
	__m128 reference_a;
	__m128 pivot_b;
	__m128 axle_b;
	__m128 reference_b;
	s_physlib_solver_result results[k_result_count];

	float angle_min; // Radians
	float angle_max; // Radians
	float friction;
	float previous_angle; // Radians, reset to zero on import to track crossings of pi
	virtual void *get_type_descriptor();
	virtual void build(s_physlib_solver_input const *input, s_physlib_solver_output *output);
	void export_description(s_physlib_limited_hinge_description *description) const;
	virtual s_physlib_solver_result *runtime();
	virtual long result_count() const { return k_result_count; }

	/* Returns true if the axes pass the length and perpendicularity checks and angle_max
	   is at most one turn above angle_min. Reversed limits can pass.
	   Both axles, perpendicular_a and reference_a must have unit length. perpendicular_a must be perpendicular
	   to reference_a. reference_b must be perpendicular to axle_b but its length is unchecked. */
	virtual s_physlib_bool_result valid() const;
	virtual long kind() const { return _physlib_constraint_kind_limited_hinge; }
	/* Copies pivots, axes, limits and friction and resets the previous angle to zero.
	   import_description also copies priority. Both keep the settings even if validation fails. */
	void import_fields(s_physlib_limited_hinge_description const *description);
	void import_description(s_physlib_limited_hinge_description const *description);
	virtual void info(s_physlib_constraint_info *output) const;
};

/* A hinge that turns freely about its axle. */
class c_physlib_hinge : public c_physlib_rigid_constraint
{
public:
	/* Two rows align the axles and three hold the pivots together. */
	enum
	{
		k_alignment_row_count = 2, /* Hold the axles parallel. */
		k_pivot_row_count = 3, /* Hold the pivots together along the axes of the world. */
		k_result_count = k_alignment_row_count + k_pivot_row_count
	};

	c_physlib_hinge(s_physlib_hinge_description const *description);
	__m128 pivot_a;
	__m128 first_perpendicular_a;
	__m128 second_perpendicular_a;
	__m128 pivot_b;
	__m128 axle_b;
	s_physlib_solver_result results[k_result_count];

	virtual void *get_type_descriptor();
	virtual void build(s_physlib_solver_input const *input, s_physlib_solver_output *output);
	void export_description(s_physlib_hinge_description *description) const;
	/* Copies pivots and axes. import_description also copies priority. Both ignore validation failure. */
	void import_fields(s_physlib_hinge_description const *description);
	virtual s_physlib_solver_result *runtime();
	virtual long result_count() const { return k_result_count; }

	/* Returns true if the two directions on A are perpendicular and both directions
	   and the axle on B have unit length. */
	virtual s_physlib_bool_result valid() const;
	virtual long kind() const { return _physlib_constraint_kind_hinge; }
	void import_description(s_physlib_hinge_description const *description);
	virtual void info(s_physlib_constraint_info *output) const;
};

#endif
