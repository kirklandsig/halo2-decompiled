// @flags /O2 /GL- /GX
// The factory creates a collision agent for a shape list paired with another shape.
// The list agent passes the same contact manager to each child agent it creates.

#include "havok_shape_list_agent.h"
#include "havok_shape_list_agent_factory.h"

// @retail 0x2ee010
c_havok_collection_agent_base *__cdecl havok_shape_list_agent_create(
	s_havok_list_parent_body const *description, c_havok_child_dispatch_shape **other,
	s_havok_list_agent_context const *context, long shared_contact_manager)
{
	return new c_havok_shape_list_agent(description, other, context, shared_contact_manager);
}
