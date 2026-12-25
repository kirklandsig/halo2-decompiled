// @flags /O2 /GL- /GX
// Havok (third-party physics library): creating the agent that is kept for a capsule and a triangle, in that
// order.
#include "havok_capsule_triangle.h"
#include "havok_capsule_triangle_creation.h"

// The first handler of the pair in the collision dispatcher. The agent measures the edges and the area of the
// triangle when it is built. manager is the contact manager of the pair, which gives out the contact ids.
// @retail 0x2f42f0
c_havok_capsule_triangle_agent *__cdecl havok_capsule_triangle_agent_create(s_havok_transform_agent_side const *description, s_havok_capsule_query_triangle const **other, s_havok_transform_factory_table **dispatcher, long manager)
{
	return new c_havok_capsule_triangle_agent(other, manager);
}
