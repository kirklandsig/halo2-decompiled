// @flags /O2 /Ob1 /GL- /GX
// Hinge constraints take their pivots and axes from the joint description.
// Both free and limited hinges import these settings at construction.

#include "physlib_joint_descriptions.h"
#include "layout_checks.h"

CHECK_SIZE(c_physlib_limited_hinge, 0xe0);
CHECK_SIZE(c_physlib_hinge, 0xa0);
CHECK_OFFSET(c_physlib_limited_hinge, results, 0x90);
CHECK_OFFSET(c_physlib_hinge, results, 0x70);

// Builds a limited hinge, which turns between two angles, from its description.
// @retail 0x313550
c_physlib_limited_hinge::c_physlib_limited_hinge(s_physlib_limited_hinge_description const *description)
	: c_physlib_rigid_constraint(description)
{
	import_fields(description);
}

// Copies the hinge's geometry from the description: a pivot on each body, two perpendicular directions on body A
// and the axle on body B.
// As in import_description, valid checks the lengths of the directions and whether the two
// directions on body A are perpendicular. The hinge keeps the settings even if the check fails.
inline void c_physlib_hinge::import_fields(s_physlib_hinge_description const *description)
{
	pivot_a = description->pivot_a;
	first_perpendicular_a = description->first_perpendicular_a;
	second_perpendicular_a = description->second_perpendicular_a;
	pivot_b = description->pivot_b;
	axle_b = description->axle_b;
	valid();
}

// Builds a hinge that turns freely about its axle from its description.
// @retail 0x313de0
c_physlib_hinge::c_physlib_hinge(s_physlib_hinge_description const *description)
	: c_physlib_rigid_constraint(description)
{
	import_fields(description);
}
