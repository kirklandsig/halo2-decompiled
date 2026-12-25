// @flags /O2 /GL-
// The collision dispatcher selects an agent by the two shape types. A multisphere can appear
// on either side of the pair.

#include "havok_agent_table.h"
#include "havok_multisphere_agents.h"
#include "havok_agent_queries.h"
#include "breakable_surface_destruction.h"
#include "havok_multisphere_registration.h"
#include "havok_tree_agent.h"

// Type 9 selects a multisphere. The wildcard -1 covers types 1 through 31 on the other side.
// The second registration gives two multispheres the ordinary handlers in place of the swapped ones.
// @retail 0x2e9030
void __cdecl havok_multisphere_agent_register(s_havok_collision_dispatcher *table)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[0] = (s_havok_agent_callback)havok_multisphere_agent_create_swapped;
	handlers.handler[1] = (s_havok_agent_callback)havok_multisphere_query_penetrations_swapped;
	handlers.handler[2] = (s_havok_agent_callback)havok_multisphere_query_closest_points_swapped;
	handlers.handler[3] = (s_havok_agent_callback)havok_multisphere_query_linear_cast_swapped;
	table->havok_agent_table_register_pair(&handlers, -1, 9);
	handlers.handler[0] = (s_havok_agent_callback)havok_multisphere_agent_create;
	handlers.handler[1] = (s_havok_agent_callback)havok_multisphere_query_penetrations;
	handlers.handler[2] = (s_havok_agent_callback)havok_multisphere_query_closest_points;
	handlers.handler[3] = (s_havok_agent_callback)havok_multisphere_query_linear_cast;
	table->havok_agent_table_register_pair(&handlers, 9, -1);
}

// Tree agents can skip the overlap search when both corners of the bounds stay within
// half the query tolerance of their cached positions on each axis.
// @retail 0x2e90a0
void __cdecl havok_set_tree_agent_reuse(s_havok_tree_reuse_flag reuse)
{
	g_havok_tree_agent_reuse_enabled = reuse.enabled;
}

// @retail 0x2e90f0
c_havok_part_agent *__cdecl havok_create_pair_agent(void const *a, void const *b, void const *input, void *contact_manager)
{
	s_havok_dispatch *table = *(s_havok_dispatch *const *)input;
	long first = ((c_havok_transform_type_view *)((s_havok_child_query_body const *)a)->shape)->type();
	long second = ((c_havok_transform_type_view *)((s_havok_child_query_body const *)b)->shape)->type();
	havok_create_handler_proc handler = table->create[first][second];
	return (c_havok_part_agent *)handler((s_havok_child_query_body const *)a, (s_havok_child_query_body const *)b, (s_havok_dispatch *const *)input, contact_manager);
}
