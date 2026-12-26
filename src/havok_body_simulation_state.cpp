// @flags /O2 /GL-
// Telling whether a rigid body is awake. Havok is a third-party physics library.

#include "havok_components.h"

// All bodies in a simulation island wake and sleep together.
struct s_havok_body_island_activity
{
	char unknown0[0x29];
	char active;
};

// The caller supplies storage for the one-byte result through a hidden pointer.
// The island knows whether its bodies are awake. A body in no island counts as asleep.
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
