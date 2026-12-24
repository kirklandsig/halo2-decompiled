// @flags /O2 /GL- /GX
// Havok (third-party physics library): creating the object kept for a pair
// of shapes whose second is a triangle.
#include "havok_capsule_triangle.h"

// Creates the agent of a capsule and a triangle and measures the edges and area of the triangle.
// @retail 0x2f42f0
c_havok_capsule_triangle_agent *__cdecl havok_capsule_triangle_agent_create(s_havok_transform_agent_side const *description, s_havok_capsule_query_triangle const **other, s_havok_transform_factory_table **dispatcher, long arg_3)
{
	return new c_havok_capsule_triangle_agent(other, arg_3);
}
