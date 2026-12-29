// @flags /O2 /GL-
// Telling whether a rigid body is awake.

#include "physlib_components.h"

// The simulation island of a body, a group of bodies that wake and sleep together. This is c_physlib_body_group in
// physlib_components.h with active as a char, which goes into the result without a conversion.
struct s_physlib_body_island_activity
{
	char unknown0[0x29];
	char active;
};

// Tells whether the body is awake from the activity of its simulation island. A body in no island counts as asleep.
// The caller supplies storage for the one-byte result through a hidden pointer.
// @retail 0x30bc40
c_physlib_boolean c_physlib_rigid_body_view::body_is_simulating(void) const
{
	c_physlib_boolean result;
	if (group == 0)
	{
		result.m_bool = false;
		return result;
	}
	result.m_bool = group->active;
	return result;
}
