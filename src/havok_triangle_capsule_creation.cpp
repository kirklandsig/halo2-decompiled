// @flags /O2 /GL- /GX
// The collision dispatcher uses this factory when the triangle comes before the capsule.
// The agent keeps the triangle's edge and area measurements for later contact tests.
#include "havok_capsule_triangle.h"
#include "havok_triangle_capsule_creation.h"

// Creates and returns a collision agent for a triangle followed by a capsule.
// The agent can track three contacts using IDs from the pair's contact manager.
// @retail 0x2f43b0
c_havok_triangle_capsule_agent *__cdecl havok_triangle_capsule_agent_create(s_havok_capsule_query_triangle const **triangle_body, c_havok_transform_type_view **capsule_body, s_havok_transform_factory_table **dispatcher, long contact_manager)
{
	return new c_havok_triangle_capsule_agent(triangle_body, contact_manager);
}
