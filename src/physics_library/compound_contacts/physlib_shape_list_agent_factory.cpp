// @flags /O2 /GL- /GX
// The factory creates a collision agent for a shape list paired with another shape.
// The list agent passes the same contact manager to each child agent it creates.

#include "physlib_shape_list_agent.h"
#include "physlib_shape_list_agent_factory.h"

// @retail 0x2ee010
c_physlib_collection_agent_base *__cdecl physlib_shape_list_agent_create(
	s_physlib_list_parent_body const *list_body, c_physlib_child_dispatch_shape **other,
	s_physlib_list_agent_context const *context, long shared_contact_manager)
{
	return new c_physlib_shape_list_agent(list_body, other, context, shared_contact_manager);
}
