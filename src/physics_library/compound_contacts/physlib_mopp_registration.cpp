// @flags /O2 /GL- /GX
// Registers the agents and queries for MOPP shapes with the collision dispatcher.
// A MOPP stores a collision tree as a sequence of commands. An agent is the object that the dispatcher
// creates to test a pair of shapes, in either order.
// For two MOPPs the agent searches the tree with more command bytes.
#include "bounded_pair_queries.h"
#include "physlib_shape_type_names.h"
#include "physlib_agent_table.h"
#include "physlib_counted_tree.h"
#include "physlib_tree_shape.h"
#include "physlib_mopp_registration.h"
#include "physlib_tree_agent.h"
#include "physlib_mopp_swapped_overlap.h"
#include "physlib_mopp_cast.h"
#include "physlib_mopp_swapped_queries.h"
#include "physlib_tree_overlap.h"
#include "physlib_tree_distance_and_cast.h"

enum
{
	k_physlib_tree_header_size = 0x30 // The commands of a tree follow its header.
};

class c_physlib_mopp_pair_agent : public c_bounded_pair_queries
{
public:
	c_physlib_mopp_pair_agent(long contact_manager) : c_bounded_pair_queries(contact_manager) {}
};

// Creates an agent that searches the MOPP tree with more command bytes. The size of a tree includes its header.
// Each body starts with its shape pointer. The ordinary agent searches the second tree.
// The swapped agent searches the first, including on a tie.
// @retail 0x2ebaf0
c_physlib_bounded_pair_agent *__cdecl physlib_mopp_pair_agent_create(c_physlib_tree_shape **first_body, c_physlib_tree_shape **second_body, long input, long contact_manager)
{
	c_physlib_tree_shape *first_shape = *first_body;
	c_physlib_tree_shape *second_shape = *second_body;
	c_physlib_counted_tree *second_tree = second_shape->tree_reference;
	c_physlib_counted_tree *first_tree = first_shape->tree_reference;
	long first_command_bytes = first_tree->size - k_physlib_tree_header_size;
	long second_command_bytes = second_tree->size - k_physlib_tree_header_size;
	if (first_command_bytes < second_command_bytes)
	{
		return new c_physlib_mopp_pair_agent(contact_manager);
	}
	return new c_physlib_mopp_pair_agent_swapped(contact_manager);
}

// Registers MOPP collision agents and queries for either body order.
// For two MOPPs only the agent factory chooses by size. Queries without an agent always search the second tree.
// @retail 0x2ebbb0
void __cdecl physlib_mopp_agent_register(s_physlib_collision_dispatcher *dispatcher)
{
	// The table stores each callback without its argument types.
	s_physlib_agent_callbacks handlers;
	handlers.handler[_physlib_agent_handler_create] = (s_physlib_agent_callback)physlib_tree_agent_create_swapped;
	handlers.handler[_physlib_agent_handler_penetrations] =
		(s_physlib_agent_callback)physlib_mopp_query_penetrations_swapped;
	handlers.handler[_physlib_agent_handler_closest_points] = (s_physlib_agent_callback)physlib_mopp_query_closest_points_swapped;
	handlers.handler[_physlib_agent_handler_linear_cast] =
		(s_physlib_agent_callback)physlib_mopp_query_linear_cast_swapped;
	dispatcher->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_mopp, _physlib_shape_type_all);
	handlers.handler[_physlib_agent_handler_create] = (s_physlib_agent_callback)physlib_tree_agent_create;
	handlers.handler[_physlib_agent_handler_penetrations] = (s_physlib_agent_callback)physlib_tree_query_penetrations;
	handlers.handler[_physlib_agent_handler_closest_points] =
		(s_physlib_agent_callback)physlib_tree_query_closest_points;
	handlers.handler[_physlib_agent_handler_linear_cast] = (s_physlib_agent_callback)physlib_mopp_query_linear_cast;
	dispatcher->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_all, _physlib_shape_type_mopp);
	handlers.handler[_physlib_agent_handler_create] = (s_physlib_agent_callback)physlib_mopp_pair_agent_create;
	handlers.handler[_physlib_agent_handler_penetrations] = (s_physlib_agent_callback)physlib_tree_query_penetrations;
	handlers.handler[_physlib_agent_handler_closest_points] =
		(s_physlib_agent_callback)physlib_tree_query_closest_points;
	handlers.handler[_physlib_agent_handler_linear_cast] = (s_physlib_agent_callback)physlib_mopp_query_linear_cast;
	dispatcher->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_mopp, _physlib_shape_type_mopp);
}
