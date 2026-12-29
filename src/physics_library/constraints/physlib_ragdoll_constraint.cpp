// @flags /O2 /Ob1 /GL-
// Ragdoll joints import pivots, axes and limits and report solver storage.

#include "physlib_constraint_types.h"
#include "physlib_ragdoll_constraint.h"
#include "physlib_solver_rows.h"

// The space for one step of the solver. The terms are the rows, the operations tell the solver how to use them.
// The operations start with a header. Each angular limit has an operation with its range and one angular row.
// Each pivot row has a one-word operation and one linear row.
enum
{
	k_ragdoll_operation_bytes = k_physlib_operation_header_size +
		c_physlib_ragdoll::k_limit_row_count * k_physlib_angular_limit_operation_size +
		c_physlib_ragdoll::k_pivot_row_count * k_physlib_plain_operation_size,
	k_ragdoll_term_bytes = c_physlib_ragdoll::k_limit_row_count * (long)sizeof(s_physlib_angular_jacobian_row) +
		c_physlib_ragdoll::k_pivot_row_count * (long)sizeof(s_physlib_linear_jacobian_row),
	// Friction adds an operation with its limit and one angular row for each axis.
	k_ragdoll_friction_operation_bytes = c_physlib_ragdoll::k_friction_row_count *
		k_physlib_friction_limit_operation_size,
	k_ragdoll_friction_term_bytes = c_physlib_ragdoll::k_friction_row_count *
	(long)sizeof(s_physlib_angular_jacobian_row)
};

// Import replaces the priority, pivots, axes, limits and friction. The joint keeps its two bodies.
// Import can change the solver space the joint needs without updating the simulation island's totals.
// c_physlib_ragdoll::set_friction updates those totals when it changes friction.
// @retail 0x3128e0
void __cdecl physlib_import_ragdoll(c_physlib_ragdoll *object, s_physlib_ragdoll_description const *description)
{
	object->import_description(description);
}

// @retail 0x312a20
s_physlib_solver_result *c_physlib_ragdoll::runtime() { return results; }

// @retail 0x312a30
void c_physlib_ragdoll::import_fields(s_physlib_ragdoll_description const *description)
{
	pivot_a = description->pivot_a;
	pivot_b = description->pivot_b;
	twist_axis_a = description->twist_axis_a;
	twist_axis_b = description->twist_axis_b;
	plane_axis_a = description->plane_axis_a;
	plane_axis_b = description->plane_axis_b;
	cone_limit = description->cone_limit;
	plane_low = description->plane_low;
	plane_high = description->plane_high;
	twist_low = description->twist_low;
	twist_high = description->twist_high;
	friction = description->friction;
}

// @retail 0x312de0
void c_physlib_ragdoll::import_description(s_physlib_ragdoll_description const *description)
{
	import_base(description);
	import_fields(description);
}

// Reports the space that the joint needs in the solver.
// Any nonzero friction reserves three extra rows and results. The solver uses them only for positive friction.
// @retail 0x312b30
void c_physlib_ragdoll::info(s_physlib_constraint_info *output) const
{
	output->maximum_term_bytes = 0;
	output->operation_bytes = k_ragdoll_operation_bytes;
	output->term_bytes = k_ragdoll_term_bytes;
	output->result_count = c_physlib_ragdoll::k_frictionless_result_count;
	if (friction != 0.0f)
	{
		output->operation_bytes = k_ragdoll_operation_bytes + k_ragdoll_friction_operation_bytes;
		output->term_bytes = k_ragdoll_term_bytes + k_ragdoll_friction_term_bytes;
		output->result_count = c_physlib_ragdoll::k_result_count;
	}
}
