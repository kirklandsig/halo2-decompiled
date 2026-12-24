// @flags /O2 /GL- /GX
// The collision dispatcher needs a MOPP handler for either body order.
// When both shapes have trees, their code sizes determine which tree the agent searches.
#include "bounded_pair_queries.h"
#include "havok_agent_table.h"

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
	c_havok_mopp_pair_agent(long value_) : c_bounded_pair_queries(value_) {}
};

// Search the larger tree. Equal code sizes select the first body's tree.
// @retail 0x2ebaf0
c_havok_bounded_pair_agent *__cdecl havok_mopp_pair_agent_create(s_havok_mopp_shape_view **first_body, s_havok_mopp_shape_view **second_body, long input, long value)
{
	s_havok_mopp_shape_view *first_holder = *first_body;
	s_havok_mopp_shape_view *second_holder = *second_body;
	s_havok_mopp_order_value *second_info = second_holder->info;
	s_havok_mopp_order_value *first_info = first_holder->info;
	long first = first_info->code_size - 0x30;
	long second = second_info->code_size - 0x30;
	if (first < second)
	{
		return new c_havok_mopp_pair_agent(value);
	}
	return new c_havok_mopp_pair_agent_swapped(value);
}

struct s_havok_child_query_body;
class c_havok_bounded_pair_agent;
class c_havok_reversed_bounded_agent;
struct s_havok_mopp_shape_view;
struct s_havok_distance_query_input;
c_havok_reversed_bounded_agent *__cdecl havok_tree_agent_create_swapped(long tree, long other, long input, long value);
void __cdecl havok_mopp_query_penetrations_swapped(void const *a, void const *b, void const *input, void *collector);
void __cdecl havok_mopp_query_closest_points_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_distance_query_input const *input, long value);
void __cdecl havok_mopp_query_linear_cast_swapped(void const *a, void const *b, void const *input, void *collector, void *second_collector);
c_havok_bounded_pair_agent *__cdecl havok_tree_agent_create(long other, long tree, long input, long value);
void __cdecl havok_tree_query_penetrations(void const *a, void const *b, void const *input, void *collector);
void __cdecl havok_tree_query_closest_points(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_distance_query_input const *input, void *collector);
void __cdecl havok_mopp_query_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);
c_havok_bounded_pair_agent *__cdecl havok_mopp_pair_agent_create(s_havok_mopp_shape_view **first_body, s_havok_mopp_shape_view **second_body, long input, long value);

// Type 19 denotes a MOPP. The specific pair overrides the wildcard registrations for two MOPPs.
// @retail 0x2ebbb0
void __cdecl havok_mopp_agent_register(s_havok_collision_dispatcher *table)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[0] = (s_havok_agent_callback)havok_tree_agent_create_swapped;
	handlers.handler[1] = (s_havok_agent_callback)havok_mopp_query_penetrations_swapped;
	handlers.handler[2] = (s_havok_agent_callback)havok_mopp_query_closest_points_swapped;
	handlers.handler[3] = (s_havok_agent_callback)havok_mopp_query_linear_cast_swapped;
	table->havok_agent_table_register_pair(&handlers, 19, -1);
	handlers.handler[0] = (s_havok_agent_callback)havok_tree_agent_create;
	handlers.handler[1] = (s_havok_agent_callback)havok_tree_query_penetrations;
	handlers.handler[2] = (s_havok_agent_callback)havok_tree_query_closest_points;
	handlers.handler[3] = (s_havok_agent_callback)havok_mopp_query_linear_cast;
	table->havok_agent_table_register_pair(&handlers, -1, 19);
	handlers.handler[0] = (s_havok_agent_callback)havok_mopp_pair_agent_create;
	handlers.handler[1] = (s_havok_agent_callback)havok_tree_query_penetrations;
	handlers.handler[2] = (s_havok_agent_callback)havok_tree_query_closest_points;
	handlers.handler[3] = (s_havok_agent_callback)havok_mopp_query_linear_cast;
	table->havok_agent_table_register_pair(&handlers, 19, 19);
}
