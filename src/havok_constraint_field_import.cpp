// @flags /O2 /Ob1 /GL-
// Havok (third-party physics library): setting up a hinge, with or without limits, from its description.
#include "havok_constraint_types.h"

// Takes over the pivots, axes, limits and friction. The two bodies and the priority are left to the caller.
// The result of the check is not used.
// @retail 0x313420
void c_havok_limited_hinge::import_fields(s_havok_limited_hinge_description const *d)
{
	angle_min = d->angle_min;
	angle_max = d->angle_max;
	friction = d->friction;
	pivot_a = d->pivot_a;
	axle_a = d->axle_a;
	perp_a = d->perp_a;
	reference_a = d->reference_a;
	pivot_b = d->pivot_b;
	axle_b = d->axle_b;
	reference_b = d->reference_b;
	previous_angle = 0;
	valid();
}

// Takes over the priority, the pivots and the axes. The result of the check is not used here either.
// @retail 0x313ea0
void c_havok_hinge::import_description(s_havok_hinge_description const *d)
{
	import_base(d);
	pivot_a = d->pivot_a;
	axle_a = d->axle_a;
	perpendicular_a = d->perpendicular_a;
	pivot_b = d->pivot_b;
	axle_b = d->axle_b;
	valid();
}
