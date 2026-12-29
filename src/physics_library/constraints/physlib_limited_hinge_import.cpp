// @flags /O2 /Ob1 /GL-
// Ordinary and limited hinges import settings and report their solver storage.
// Import leaves both bodies unchanged.
#include "physlib_constraint_types.h"
#include "physlib_limited_hinge_import.h"
#include "physlib_solver_rows.h"

// The space for one step of the solver. The terms are the vectors in the rows.
// The operations tell the solver how to use the rows.
// The operations start with a header. Each alignment or pivot row has a one-word operation.
// The angle limit operation holds the range. The friction operation holds the impulse limit.
// The pivot rows are linear and the others angular.
// The limited hinge reserves its friction row even when friction is zero.
enum
{
	k_limited_hinge_operation_bytes = k_physlib_operation_header_size +
		c_physlib_limited_hinge::k_alignment_row_count * k_physlib_plain_operation_size +
		c_physlib_limited_hinge::k_limit_row_count * k_physlib_angular_limit_operation_size +
		c_physlib_limited_hinge::k_pivot_row_count * k_physlib_plain_operation_size +
		c_physlib_limited_hinge::k_friction_row_count * k_physlib_friction_limit_operation_size,
	k_limited_hinge_angular_row_count = c_physlib_limited_hinge::k_alignment_row_count +
		c_physlib_limited_hinge::k_limit_row_count + c_physlib_limited_hinge::k_friction_row_count,
	k_limited_hinge_term_bytes = k_limited_hinge_angular_row_count * (long)sizeof(s_physlib_angular_jacobian_row) +
		c_physlib_limited_hinge::k_pivot_row_count * (long)sizeof(s_physlib_linear_jacobian_row),
	k_hinge_operation_bytes = k_physlib_operation_header_size +
		c_physlib_hinge::k_alignment_row_count * k_physlib_plain_operation_size +
		c_physlib_hinge::k_pivot_row_count * k_physlib_plain_operation_size,
	k_hinge_term_bytes = c_physlib_hinge::k_alignment_row_count * (long)sizeof(s_physlib_angular_jacobian_row) +
		c_physlib_hinge::k_pivot_row_count * (long)sizeof(s_physlib_linear_jacobian_row)
};

// Copy the priority, pivots, axes, angle limits and friction from the description.
// Keep both bodies and reset the previous angle to zero.
// The solver uses the previous angle to detect crossings of plus or minus pi.
// @retail 0x3137f0
void c_physlib_limited_hinge::import_description(s_physlib_limited_hinge_description const *description)
{
	import_base(description);
	import_fields(description);
}

// Imports a description into an existing limited hinge. The type descriptor points to the callback table
// that holds this function's address.
// @retail 0x313300
void __cdecl physlib_import_limited_hinge(c_physlib_limited_hinge *object, s_physlib_limited_hinge_description const *description)
{
	object->import_description(description);
}

// Imports a description into an existing free hinge. The type descriptor points to the callback table
// that holds this function's address.
// @retail 0x313b10
void __cdecl physlib_import_hinge(c_physlib_hinge *object, s_physlib_hinge_description const *description)
{
	object->import_description(description);
}

// Returns the limited hinge's solver results, one for each row.
// @retail 0x313410
s_physlib_solver_result *c_physlib_limited_hinge::runtime()
{
	return results;
}

// Reports the limited hinge's solver storage and result count.
// The island compares term_bytes with the largest row storage requirement it has seen for any constraint.
// Contacts can report a separate maximum.
// @retail 0x313520
void c_physlib_limited_hinge::info(s_physlib_constraint_info *output) const
{
	output->maximum_term_bytes = 0;
	output->operation_bytes = k_limited_hinge_operation_bytes;
	output->term_bytes = k_limited_hinge_term_bytes;
	output->result_count = c_physlib_limited_hinge::k_result_count;
}

// Returns the free hinge's solver results, one for each row.
// @retail 0x313c40
s_physlib_solver_result *c_physlib_hinge::runtime()
{
	return results;
}

// Reports the free hinge's solver storage and result count.
// The island compares term_bytes with the largest row storage requirement it has seen for any constraint.
// Contacts can report a separate maximum.
// @retail 0x313c90
void c_physlib_hinge::info(s_physlib_constraint_info *output) const
{
	output->maximum_term_bytes = 0;
	output->operation_bytes = k_hinge_operation_bytes;
	output->term_bytes = k_hinge_term_bytes;
	output->result_count = c_physlib_hinge::k_result_count;
}
