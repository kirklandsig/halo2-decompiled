// @flags /O2 /Ob1 /GL-
// Ragdoll joints import their pivots, axes and limits from a description. Ragdolls and hinges
// tell the solver how much space to reserve for operations and results.

#include "havok_constraint_types.h"
#include "havok_ragdoll_constraint.h"

// The import callback in g_havok_ragdoll_callback_table updates an existing joint.
// @retail 0x3128e0
void __cdecl havok_import_ragdoll(c_havok_ragdoll *object, s_havok_ragdoll_description const *d)
{
	object->import_description(d);
}

// @retail 0x312a20
s_havok_solver_result *c_havok_ragdoll::runtime() { return results; }

// @retail 0x312a30
void c_havok_ragdoll::import_fields(s_havok_ragdoll_description const *d)
{
	pivot_a = d->pivot_a;
	pivot_b = d->pivot_b;
	twist_axis_a = d->twist_axis_a;
	twist_axis_b = d->twist_axis_b;
	plane_axis_a = d->plane_axis_a;
	plane_axis_b = d->plane_axis_b;
	cone_limit = d->cone_limit;
	plane_low = d->plane_low;
	plane_high = d->plane_high;
	twist_low = d->twist_low;
	twist_high = d->twist_high;
	friction = d->friction;
}

// @retail 0x312de0
void c_havok_ragdoll::import_description(s_havok_ragdoll_description const *d)
{
	import_base(d);
	import_fields(d);
}

// Any nonzero friction reserves three extra results. The solver uses them only for positive friction.
// @retail 0x312b30
void c_havok_ragdoll::info(s_havok_constraint_info *o) const
{
	o->maximum_term_bytes = 0;
	o->operation_bytes = 0x54;
	o->term_bytes = 0xf0;
	o->result_count = 6;
	if (friction != 0.0f)
	{
		o->operation_bytes = 0x6c;
		o->term_bytes = 0x150;
		o->result_count = 9;
	}
}

// @retail 0x313410
s_havok_solver_result *c_havok_limited_hinge::runtime() { return results; }

// @retail 0x313520
void c_havok_limited_hinge::info(s_havok_constraint_info *o) const
{
	o->maximum_term_bytes = 0;
	o->operation_bytes = 0x44;
	o->term_bytes = 0x110;
	o->result_count = 7;
}

// @retail 0x313c40
s_havok_solver_result *c_havok_hinge::runtime() { return results; }

// @retail 0x313c90
void c_havok_hinge::info(s_havok_constraint_info *o) const
{
	o->maximum_term_bytes = 0;
	o->operation_bytes = 0x2c;
	o->term_bytes = 0xd0;
	o->result_count = 5;
}
