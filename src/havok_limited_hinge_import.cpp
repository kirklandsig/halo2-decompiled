// @flags /O2 /Ob1 /GL-
// Ordinary and limited hinges import settings and report their solver storage.
// Import leaves both bodies unchanged.
#include "havok_constraint_types.h"
#include "havok_limited_hinge_import.h"

enum
{
	k_limited_hinge_operation_bytes = 0x44,
	k_limited_hinge_term_bytes = 0x110,
	k_hinge_operation_bytes = 0x2c,
	k_hinge_term_bytes = 0xd0
};

// Copy the priority, pivots, axes, angle limits and friction from the description.
// Keep both bodies and reset the previous angle to zero.
// The solver uses the previous angle to detect crossings of plus or minus pi.
// @retail 0x3137f0
void c_havok_limited_hinge::import_description(s_havok_limited_hinge_description const *description)
{
	import_base(description);
	import_fields(description);
}

// @retail 0x313300
void __cdecl havok_import_limited_hinge(c_havok_limited_hinge *object, s_havok_limited_hinge_description const *description)
{
	object->import_description(description);
}

// @retail 0x313b10
void __cdecl havok_import_hinge(c_havok_hinge *object, s_havok_hinge_description const *description)
{
	object->import_description(description);
}

// @retail 0x313410
s_havok_solver_result *c_havok_limited_hinge::runtime()
{
	return results;
}

// @retail 0x313520
void c_havok_limited_hinge::info(s_havok_constraint_info *output) const
{
	output->maximum_term_bytes = 0;
	output->operation_bytes = k_limited_hinge_operation_bytes;
	output->term_bytes = k_limited_hinge_term_bytes;
	output->result_count = c_havok_limited_hinge::k_result_count;
}

// @retail 0x313c40
s_havok_solver_result *c_havok_hinge::runtime()
{
	return results;
}

// @retail 0x313c90
void c_havok_hinge::info(s_havok_constraint_info *output) const
{
	output->maximum_term_bytes = 0;
	output->operation_bytes = k_hinge_operation_bytes;
	output->term_bytes = k_hinge_term_bytes;
	output->result_count = c_havok_hinge::k_result_count;
}
