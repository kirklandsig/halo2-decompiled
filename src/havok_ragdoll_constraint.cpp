// @flags /O2 /Ob1 /GL-
// Ragdoll joints import pivots, axes and limits and report solver storage.

#include "havok_constraint_types.h"
#include "havok_ragdoll_constraint.h"

// Import replaces the priority, pivots, axes, limits and friction. The joint keeps its two bodies.
// Friction changes leave the owner's solver totals unchanged.
// @retail 0x3128e0
void __cdecl havok_import_ragdoll(c_havok_ragdoll *object, s_havok_ragdoll_description const *description)
{
	object->import_description(description);
}

// @retail 0x312a20
s_havok_solver_result *c_havok_ragdoll::runtime() { return results; }

// @retail 0x312a30
void c_havok_ragdoll::import_fields(s_havok_ragdoll_description const *description)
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
void c_havok_ragdoll::import_description(s_havok_ragdoll_description const *description)
{
	import_base(description);
	import_fields(description);
}

// Any nonzero friction reserves three extra results. The solver uses them only for positive friction.
// @retail 0x312b30
void c_havok_ragdoll::info(s_havok_constraint_info *output) const
{
	output->maximum_term_bytes = 0;
	output->operation_bytes = 0x54;
	output->term_bytes = 0xf0;
	output->result_count = 6;
	if (friction != 0.0f)
	{
		output->operation_bytes = 0x6c;
		output->term_bytes = 0x150;
		output->result_count = c_havok_ragdoll::k_result_count;
	}
}
