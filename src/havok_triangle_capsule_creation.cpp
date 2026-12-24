// @flags /O2 /GL- /GX
// Havok (third-party physics library): creating the object kept for a pair
// of shapes whose first is a triangle.
#include "havok_capsule_triangle.h"

// Creates the agent of a triangle and a capsule, in that order.
// @retail 0x2f43b0
c_havok_triangle_capsule_agent *__cdecl havok_triangle_capsule_agent_create(s_havok_capsule_query_triangle const **description, c_havok_transform_type_view **other, s_havok_transform_factory_table **dispatcher, long arg_3)
{
	return new c_havok_triangle_capsule_agent(description, arg_3);
}
