// @flags /O2 /GL- /GX
// Registers the agents and queries for MOPP shapes with the collision dispatcher.
// A MOPP stores a collision tree as a sequence of commands. An agent is the object that the dispatcher
// creates to test a pair of shapes, in either order.
// For two MOPPs the agent searches the tree with more command bytes.
#include "bounded_pair_queries.h"
#include "havok_shape_type_names.h"
#include "havok_agent_table.h"
#include "havok_counted_tree.h"
#include "havok_tree_shape.h"
#include "havok_mopp_registration.h"
#include "havok_tree_agent.h"
#include "havok_mopp_swapped_overlap.h"
#include "havok_mopp_cast.h"
#include "havok_mopp_swapped_queries.h"
#include "havok_tree_overlap.h"
#include "havok_tree_distance_and_cast.h"

enum
{
	k_havok_tree_header_size = 0x30 // The commands of a tree follow its header.
};

class c_havok_mopp_pair_agent : public c_bounded_pair_queries
{
public:
	c_havok_mopp_pair_agent(long contact_manager) : c_bounded_pair_queries(contact_manager) {}
};

// Creates an agent that searches the MOPP tree with more command bytes. The size of a tree includes its header.
// Each body starts with its shape pointer. The ordinary agent searches the second tree.
// The swapped agent searches the first, including on a tie.
// @retail 0x2ebaf0
c_havok_bounded_pair_agent *__cdecl havok_mopp_pair_agent_create(c_havok_tree_shape **first_body, c_havok_tree_shape **second_body, long input, long contact_manager)
{
	c_havok_tree_shape *first_shape = *first_body;
	c_havok_tree_shape *second_shape = *second_body;
	c_havok_counted_tree *second_tree = second_shape->tree_reference;
	c_havok_counted_tree *first_tree = first_shape->tree_reference;
	long first_command_bytes = first_tree->size - k_havok_tree_header_size;
	long second_command_bytes = second_tree->size - k_havok_tree_header_size;
	if (first_command_bytes < second_command_bytes)
	{
		return new c_havok_mopp_pair_agent(contact_manager);
	}
	return new c_havok_mopp_pair_agent_swapped(contact_manager);
}

// Registers MOPP collision agents and queries for either body order.
// For two MOPPs only the agent factory chooses by size. Queries without an agent always search the second tree.
// @retail 0x2ebbb0
void __cdecl havok_mopp_agent_register(s_havok_collision_dispatcher *dispatcher)
{
	// The table stores each callback without its argument types.
	s_havok_agent_callbacks handlers;
	handlers.handler[_havok_agent_handler_create] = (s_havok_agent_callback)havok_tree_agent_create_swapped;
	handlers.handler[_havok_agent_handler_penetrations] = (s_havok_agent_callback)havok_mopp_query_penetrations_swapped;
	handlers.handler[_havok_agent_handler_closest_points] = (s_havok_agent_callback)havok_mopp_query_closest_points_swapped;
	handlers.handler[_havok_agent_handler_linear_cast] = (s_havok_agent_callback)havok_mopp_query_linear_cast_swapped;
	dispatcher->havok_agent_table_register_pair(&handlers, _havok_shape_type_mopp, _havok_shape_type_all);
	handlers.handler[_havok_agent_handler_create] = (s_havok_agent_callback)havok_tree_agent_create;
	handlers.handler[_havok_agent_handler_penetrations] = (s_havok_agent_callback)havok_tree_query_penetrations;
	handlers.handler[_havok_agent_handler_closest_points] = (s_havok_agent_callback)havok_tree_query_closest_points;
	handlers.handler[_havok_agent_handler_linear_cast] = (s_havok_agent_callback)havok_mopp_query_linear_cast;
	dispatcher->havok_agent_table_register_pair(&handlers, _havok_shape_type_all, _havok_shape_type_mopp);
	handlers.handler[_havok_agent_handler_create] = (s_havok_agent_callback)havok_mopp_pair_agent_create;
	handlers.handler[_havok_agent_handler_penetrations] = (s_havok_agent_callback)havok_tree_query_penetrations;
	handlers.handler[_havok_agent_handler_closest_points] = (s_havok_agent_callback)havok_tree_query_closest_points;
	handlers.handler[_havok_agent_handler_linear_cast] = (s_havok_agent_callback)havok_mopp_query_linear_cast;
	dispatcher->havok_agent_table_register_pair(&handlers, _havok_shape_type_mopp, _havok_shape_type_mopp);
}
