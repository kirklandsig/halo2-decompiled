// @flags /O2 /GL-
// Havok (third-party physics library): creation functions for small objects
// holding a value (their fourth argument) and a 16-bit index that starts at
// -1.
#include "havok_referenced_objects.h"

#include "sphere_capsule_pair.h"

// Creates the agent that keeps the contact of a sphere and a capsule.
// @retail 0x2f00a0
c_havok_sphere_capsule_agent *__cdecl havok_sphere_capsule_agent_create(long arg_0, long arg_1, long arg_2, long value)
{
	return new c_havok_sphere_capsule_agent(value);
}

// Creates the agent that keeps the contact of a capsule and a sphere, in that order.
// @retail 0x2f00d0
c_havok_capsule_sphere_agent *__cdecl havok_capsule_sphere_agent_create(long arg_0, long arg_1, long arg_2, long value)
{
	return new c_havok_capsule_sphere_agent(value);
}
