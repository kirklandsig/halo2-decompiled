// @flags /O2 /GL-
// Telling whether a rigid body is awake. Havok is a third-party physics library.

#include "havok_components.h"

// The simulation island of a body, a group of bodies that wake and sleep together. This is c_havok_body_group in
// havok_components.h with active as a char, which goes into the result without a conversion.
struct s_havok_body_island_activity
{
	char unknown0[0x29];
	char active;
};

// Tells whether the body is awake from the activity of its simulation island. A body in no island counts as asleep.
// The caller supplies storage for the one-byte result through a hidden pointer.
// @retail 0x30bc40
hkBool hkRigidBody::body_is_simulating(void) const
{
	hkBool result;
	if (group == 0)
	{
		result.m_bool = false;
		return result;
	}
	result.m_bool = group->active;
	return result;
}
