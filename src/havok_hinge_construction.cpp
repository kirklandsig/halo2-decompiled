// @flags /O2 /Ob1 /GL- /GX
// Hinge constraints take their pivots and axes from the joint description.
// Both free and limited hinges import these settings at construction.

#include "havok_joint_descriptions.h"
#include <stddef.h>

typedef char limited_hinge_runtime_size[sizeof(c_havok_limited_hinge) == 0xe0 ? 1 : -1];
typedef char hinge_runtime_size[sizeof(c_havok_hinge) == 0xa0 ? 1 : -1];
typedef char limited_hinge_result_offset[offsetof(c_havok_limited_hinge, results) == 0x90 ? 1 : -1];
typedef char hinge_result_offset[offsetof(c_havok_hinge, results) == 0x70 ? 1 : -1];


// @retail 0x313550
c_havok_limited_hinge::c_havok_limited_hinge(s_havok_limited_hinge_description const *description)
	: havok_rigid_constraint(description)
{
	import_fields(description);
}

// As in import_description, valid checks the lengths of the directions and whether the two
// directions on body A are perpendicular. The hinge keeps the settings even if the check fails.
inline void c_havok_hinge::import_fields(s_havok_hinge_description const *description)
{
	pivot_a = description->pivot_a;
	axle_a = description->axle_a;
	perpendicular_a = description->perpendicular_a;
	pivot_b = description->pivot_b;
	axle_b = description->axle_b;
	valid();
}

// @retail 0x313de0
c_havok_hinge::c_havok_hinge(s_havok_hinge_description const *description)
	: havok_rigid_constraint(description)
{
	import_fields(description);
}
