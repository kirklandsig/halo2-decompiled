// @flags /O2 /Ob1 /GL- /GX
// Hinge constraints take their pivots and axes from the joint description.
// Both free and limited hinges import these settings at construction.

#include "havok_joint_descriptions.h"
#include "layout_checks.h"

CHECK_SIZE(c_havok_limited_hinge, 0xe0);
CHECK_SIZE(c_havok_hinge, 0xa0);
CHECK_OFFSET(c_havok_limited_hinge, results, 0x90);
CHECK_OFFSET(c_havok_hinge, results, 0x70);

// @retail 0x313550
c_havok_limited_hinge::c_havok_limited_hinge(s_havok_limited_hinge_description const *description)
	: c_havok_rigid_constraint(description)
{
	import_fields(description);
}

// As in import_description, valid checks the lengths of the directions and whether the two
// directions on body A are perpendicular. The hinge keeps the settings even if the check fails.
inline void c_havok_hinge::import_fields(s_havok_hinge_description const *description)
{
	pivot_a = description->pivot_a;
	// In a free hinge, axle_a and perpendicular_a hold the two directions perpendicular to A's axle.
	axle_a = description->axle_a;
	perpendicular_a = description->perpendicular_a;
	pivot_b = description->pivot_b;
	axle_b = description->axle_b;
	valid();
}

// @retail 0x313de0
c_havok_hinge::c_havok_hinge(s_havok_hinge_description const *description)
	: c_havok_rigid_constraint(description)
{
	import_fields(description);
}
