// @flags /O2 /GL- /GX
// Registers the collision handlers for shape lists, which are shapes made of child shapes, with the collision
// dispatcher, the table that finds the handlers of two shape types.
// Begin with havok_shape_list_agent_register at the end.
// An agent is the object that handles collisions for one pair of bodies.
// The dispatcher handles a shape list on either side of a pair.
// The order of the shapes determines which agent and query callbacks it uses.
#include "havok_shape_type_names.h"
#include "havok_shape_list_agent.h"
#include "havok_agent_table.h"
#include "havok_pair_order.h"
#include "layout_checks.h"
#include "havok_shape_list_registration.h"
#include "havok_shape_list_agent_factory.h"
#include "havok_collection_queries.h"
#include "havok_collection_swapped_cast.h"

// The swapped agent accepts the list second and passes it first to the base constructor.
class c_havok_shape_list_agent_swapped : public c_havok_shape_list_agent
{
public:
	c_havok_shape_list_agent_swapped(c_havok_child_dispatch_shape **other, s_havok_list_parent_body const *list_body, s_havok_list_agent_context const *context, long pair_contact_manager) :
		c_havok_shape_list_agent(list_body, other, context, pair_contact_manager)
	{
	}

	// The methods below forward queries with the list second to the swapped methods, which report results in the
	// caller's body order.
	// The swapped methods take the other body's address and the collector addresses as words.
	virtual void get_penetrations(void const *other, s_havok_shape_list_body const *list_body, void const *input, void *collector)
	{
		havok_shape_list_agent_penetrations_swapped((long)other, list_body, (long)input, (long)collector);
	}
	virtual void get_closest_points(void const *other, s_havok_shape_list_body const *list_body, void const *input, void *collector)
	{
		havok_shape_list_agent_closest_points_swapped((long)other, list_body, (long)input, (long)collector);
	}
	virtual void cast_pair(void const *other, s_havok_shape_list_body const *list_body, s_havok_shape_list_cast_query const *query, void *collector, void *start_collector)
	{
		havok_shape_list_agent_linear_cast_swapped((long)other, list_body, query, (long)collector, (long)start_collector);
	}
	virtual void process_contacts(void const *other, s_havok_shape_list_body const *list_body, void const *input, s_havok_shape_list_contact_array **hits)
	{
		havok_shape_list_agent_collect_contacts_swapped((long)other, list_body, (long)input, hits);
	}
	virtual void cleanup()
	{
		((c_havok_shape_list_cleanup_view *)this)->havok_shape_list_agent_cleanup();
	}
	virtual void is_swapped(bool *result)
	{
		c_havok_pair_order_query::havok_pair_agent_is_swapped(result);
	}
	virtual void update_filter(s_havok_shape_list_dispatch_shape **other, s_havok_shape_list_body const *list_body, s_havok_shape_list_query_input const *context)
	{
		havok_shape_list_agent_update_filter_swapped(other, list_body, context);
	}
};

CHECK_LAYOUT(offsetof(c_havok_shape_list_agent_swapped, children) ==
	offsetof(c_havok_shape_list_cleanup_view, children));
CHECK_LAYOUT(offsetof(c_havok_shape_list_agent_swapped, children) +
	offsetof(s_havok_list_child_agents, size) == offsetof(c_havok_shape_list_cleanup_view, child_count));

// Both destructors release the storage the agent owns for its array of child pointers.
// The deleting destructor can also free the agent itself. The swapped agent adds no data,
// so both destructors do the same work as those of the base agent.
// @retail 0x2ee1c0 destructor c_havok_shape_list_agent_swapped
// @retail 0x2ee190 deleting c_havok_shape_list_agent_swapped

// Creates the agent for a pair whose second body holds the list.
// @retail 0x2ee1d0
c_havok_collection_agent_base *__cdecl havok_shape_list_agent_create_swapped(
	c_havok_child_dispatch_shape **other, s_havok_list_parent_body const *list_body,
	s_havok_list_agent_context const *context, long pair_contact_manager)
{
	return new c_havok_shape_list_agent_swapped(other, list_body, context, pair_contact_manager);
}

// Each body order gets a list agent factory and three shape collection queries.
// The queries test children without an agent.
// The dispatcher takes _havok_shape_type_all for every type from 1 through 31.
// @retail 0x2ee240
void __cdecl havok_shape_list_agent_register(s_havok_collision_dispatcher *table)
{
	// The table stores all four callback signatures as s_havok_agent_callback.
	s_havok_agent_callbacks handlers;
	handlers.handler[_havok_agent_handler_create] = (s_havok_agent_callback)havok_shape_list_agent_create;
	handlers.handler[_havok_agent_handler_penetrations] = (s_havok_agent_callback)havok_collection_query_penetrations;
	handlers.handler[_havok_agent_handler_closest_points] = (s_havok_agent_callback)havok_collection_query_closest_points;
	handlers.handler[_havok_agent_handler_linear_cast] = (s_havok_agent_callback)havok_collection_query_linear_cast;
	table->havok_agent_table_register_pair(&handlers, _havok_shape_type_list, _havok_shape_type_all);

	// Both registrations cover a list against a list. This second one installs the swapped handlers for it.
	handlers.handler[_havok_agent_handler_create] = (s_havok_agent_callback)havok_shape_list_agent_create_swapped;
	handlers.handler[_havok_agent_handler_penetrations] = (s_havok_agent_callback)havok_collection_query_penetrations_swapped;
	handlers.handler[_havok_agent_handler_closest_points] = (s_havok_agent_callback)havok_collection_query_closest_points_swapped;
	handlers.handler[_havok_agent_handler_linear_cast] = (s_havok_agent_callback)havok_collection_query_linear_cast_swapped;
	table->havok_agent_table_register_pair(&handlers, _havok_shape_type_all, _havok_shape_type_list);
}
