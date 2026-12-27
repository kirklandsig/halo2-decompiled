// @flags /O2 /GL- /GX
// Havok (third-party physics library): creating the agent that is kept for a capsule and a triangle, in that
// order.
#include "havok_capsule_triangle.h"
#include "havok_capsule_triangle_creation.h"

// Creates the collision agent for a capsule and a triangle, in that order.
// The agent caches the inverse edge lengths, twice the triangle's area and its reciprocal.
// contact_manager assigns and reclaims the pair's contact IDs.
// @retail 0x2f42f0
c_havok_capsule_triangle_agent *__cdecl havok_capsule_triangle_agent_create(
	s_havok_transform_agent_side const *capsule_side, s_havok_capsule_query_triangle const **triangle_side,
	s_havok_transform_factory_table **collision_input, long contact_manager)
{
	return new c_havok_capsule_triangle_agent(triangle_side, contact_manager);
}
