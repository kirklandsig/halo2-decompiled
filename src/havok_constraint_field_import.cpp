// @flags /O2 /Ob1 /GL-
// Havok (third-party physics library): setting up a hinge, with or without limits, from its description.
#include "havok_constraint_types.h"

// Takes over the pivots, axes, limits and friction. The two bodies and the priority are left to the caller.
// Resets the previous angle used to detect crossings of plus or minus pi.
// Keeps the new settings even if valid rejects the axes or angle limits.
// @retail 0x313420
void c_havok_limited_hinge::import_fields(s_havok_limited_hinge_description const *description)
{
	angle_min = description->angle_min;
	angle_max = description->angle_max;
	friction = description->friction;
	pivot_a = description->pivot_a;
	axle_a = description->axle_a;
	perpendicular_a = description->perpendicular_a;
	reference_a = description->reference_a;
	pivot_b = description->pivot_b;
	axle_b = description->axle_b;
	reference_b = description->reference_b;
	previous_angle = 0;
	valid();
}

// Takes over the priority, the pivots and the axes even if valid rejects the axes.
// @retail 0x313ea0
void c_havok_hinge::import_description(s_havok_hinge_description const *description)
{
	import_base(description);
	pivot_a = description->pivot_a;
	first_perpendicular_a = description->first_perpendicular_a;
	second_perpendicular_a = description->second_perpendicular_a;
	pivot_b = description->pivot_b;
	axle_b = description->axle_b;
	valid();
}
