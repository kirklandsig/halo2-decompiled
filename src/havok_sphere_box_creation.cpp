// @flags /O2 /GL-
// Havok (third-party physics library): creation functions for small objects
// holding a value (their fourth argument) and a 16-bit index that starts at
// -1.
#include "sphere_box_pair.h"

// Creates the agent that keeps the contact of a sphere and a box.
// @retail 0x2f1b20
c_havok_sphere_box_agent *__cdecl havok_sphere_box_agent_create(long arg_0, long arg_1, long arg_2, long value)
{
	return new c_havok_sphere_box_agent(value);
}

// Creates the agent that keeps the contact of a box and a sphere, in that order.
// @retail 0x2f1b50
c_havok_box_sphere_agent *__cdecl havok_box_sphere_agent_create(long arg_0, long arg_1, long arg_2, long value)
{
	return new c_havok_box_sphere_agent(value);
}
