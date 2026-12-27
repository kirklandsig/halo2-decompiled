// @flags /O2 /GL-

// Havok uses this factory to choose a collision agent, the object that tests a pair of bodies for contact.
#include "havok_multisphere_agents.h"
#include "havok_agent_queries.h"

// Creates the collision agent for two bodies using the dispatcher handler for their shape types.
// Handlers take the address of the input's first field, dispatcher, for the input itself.
// @retail 0x2e90f0
c_havok_part_agent *__cdecl havok_create_pair_agent(void const *first_body, void const *second_body, void const *input, void *contact_manager)
{
	s_havok_dispatch *table = ((s_havok_collision_input const *)input)->dispatcher;
	long first_shape_type = ((c_havok_transform_type_view *)((s_havok_child_query_body const *)first_body)->shape)->type();
	long second_shape_type = ((c_havok_transform_type_view *)((s_havok_child_query_body const *)second_body)->shape)->type();
	havok_create_handler_proc handler = table->create[first_shape_type][second_shape_type];
	return (c_havok_part_agent *)handler((s_havok_child_query_body const *)first_body,
		(s_havok_child_query_body const *)second_body,
		&((s_havok_collision_input const *)input)->dispatcher, contact_manager);
}
