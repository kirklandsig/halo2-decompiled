// @flags /O2 /GL- /GX
// Creates the collision agent for a triangle and a capsule, in that order. An agent is the object that tests one
// pair of shapes for contact. The dispatcher, which picks the code for each pair of shape types, calls this factory.
// The agent keeps the triangle's edge and area measurements for later contact tests.
#include "physlib_capsule_triangle.h"
#include "physlib_triangle_capsule_creation.h"

// Creates and returns a collision agent for a triangle followed by a capsule.
// The agent can track three contacts using IDs from the pair's contact manager.
// The capsule and the collision input, whose first word points to the dispatcher, are not used.
// @retail 0x2f43b0
c_physlib_triangle_capsule_agent *__cdecl physlib_triangle_capsule_agent_create(s_physlib_capsule_query_triangle const **triangle_body, c_physlib_shape_type_view **capsule_body, s_physlib_transform_factory_table **collision_input, long contact_manager)
{
	return new c_physlib_triangle_capsule_agent(triangle_body, contact_manager);
}
