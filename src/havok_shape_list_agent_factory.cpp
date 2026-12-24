// @flags /O2 /GL- /GX
// Havok (third-party physics library): makes a new list of child objects for
// a shape holding children (0x2edd00).
#include "havok_shape_list_agent.h"

// Creates the agent for a shape list against another shape.
// @retail 0x2ee010
c_havok_collection_agent_base *__cdecl havok_shape_list_agent_create(s_havok_list_parent_body const *description, c_havok_child_dispatch_shape **other, s_havok_list_agent_context const *context, long arg_3)
{
	return new c_havok_shape_list_agent(description, other, context, arg_3);
}
