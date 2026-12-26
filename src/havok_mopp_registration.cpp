// @flags /O2 /GL- /GX
// The collision dispatcher needs a MOPP handler for either body order.
// When both shapes have trees, their code sizes determine which tree the agent searches.
#include "bounded_pair_queries.h"
#include "havok_shape_type_names.h"
#include "havok_agent_table.h"
#include "havok_mopp_registration.h"
#include "havok_tree_agent.h"
#include "havok_mopp_swapped_overlap.h"
#include "havok_mopp_cast.h"
#include "havok_mopp_swapped_queries.h"
#include "havok_tree_overlap.h"
#include "havok_tree_distance_and_cast.h"

enum
{

	_agent_handler_create = 0,
	_agent_handler_penetrations,
	_agent_handler_closest_points,
	_agent_handler_linear_cast
};

struct s_havok_mopp_order_value
{
	char unknown0[0x20];
	long code_size;
};

struct s_havok_mopp_shape_view
{
	char unknown0[0x10];
	s_havok_mopp_order_value *info;
};

class c_havok_mopp_pair_agent : public c_bounded_pair_queries
{
public:
	c_havok_mopp_pair_agent(long contact_manager) : c_bounded_pair_queries(contact_manager) {}
};

// Creates an agent that searches the MOPP tree with more command bytes.
// The ordinary agent searches the second tree. The swapped agent searches the first, including on a tie.
// @retail 0x2ebaf0
c_havok_bounded_pair_agent *__cdecl havok_mopp_pair_agent_create(s_havok_mopp_shape_view **first_body, s_havok_mopp_shape_view **second_body, long input, long contact_manager)
{
	s_havok_mopp_shape_view *first_holder = *first_body;
	s_havok_mopp_shape_view *second_holder = *second_body;
	s_havok_mopp_order_value *second_info = second_holder->info;
	s_havok_mopp_order_value *first_info = first_holder->info;
	long first_code_size = first_info->code_size - 0x30;
	long second_code_size = second_info->code_size - 0x30;
	if (first_code_size < second_code_size)
	{
		return new c_havok_mopp_pair_agent(contact_manager);
	}
	return new c_havok_mopp_pair_agent_swapped(contact_manager);
}

struct s_havok_child_query_body;
class c_havok_bounded_pair_agent;
class c_havok_reversed_bounded_agent;
struct s_havok_mopp_shape_view;
c_havok_bounded_pair_agent *__cdecl havok_mopp_pair_agent_create(s_havok_mopp_shape_view **first_body, s_havok_mopp_shape_view **second_body, long input, long contact_manager);

// Registers MOPP collision agents and queries for either body order.
// For two MOPPs only the agent factory chooses by size. Queries without an agent always search the second tree.
// @retail 0x2ebbb0
void __cdecl havok_mopp_agent_register(s_havok_collision_dispatcher *dispatcher)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[_agent_handler_create] = (s_havok_agent_callback)havok_tree_agent_create_swapped;
	handlers.handler[_agent_handler_penetrations] = (s_havok_agent_callback)havok_mopp_query_penetrations_swapped;
	handlers.handler[_agent_handler_closest_points] = (s_havok_agent_callback)havok_mopp_query_closest_points_swapped;
	handlers.handler[_agent_handler_linear_cast] = (s_havok_agent_callback)havok_mopp_query_linear_cast_swapped;
	dispatcher->havok_agent_table_register_pair(&handlers, _havok_shape_type_mopp, _havok_shape_type_all);
	handlers.handler[_agent_handler_create] = (s_havok_agent_callback)havok_tree_agent_create;
	handlers.handler[_agent_handler_penetrations] = (s_havok_agent_callback)havok_tree_query_penetrations;
	handlers.handler[_agent_handler_closest_points] = (s_havok_agent_callback)havok_tree_query_closest_points;
	handlers.handler[_agent_handler_linear_cast] = (s_havok_agent_callback)havok_mopp_query_linear_cast;
	dispatcher->havok_agent_table_register_pair(&handlers, _havok_shape_type_all, _havok_shape_type_mopp);
	handlers.handler[_agent_handler_create] = (s_havok_agent_callback)havok_mopp_pair_agent_create;
	handlers.handler[_agent_handler_penetrations] = (s_havok_agent_callback)havok_tree_query_penetrations;
	handlers.handler[_agent_handler_closest_points] = (s_havok_agent_callback)havok_tree_query_closest_points;
	handlers.handler[_agent_handler_linear_cast] = (s_havok_agent_callback)havok_mopp_query_linear_cast;
	dispatcher->havok_agent_table_register_pair(&handlers, _havok_shape_type_mopp, _havok_shape_type_mopp);
}
