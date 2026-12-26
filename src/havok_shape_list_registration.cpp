// @flags /O2 /GL- /GX
// The collision dispatcher handles a shape list on either side of a pair.
// The order of the shapes determines which agent and query callbacks it uses.
#include "havok_shape_list_agent.h"
#include "havok_agent_table.h"
#include "havok_pair_order.h"
#include "layout_checks.h"
#include "havok_shape_list_registration.h"
#include "havok_shape_list_agent_factory.h"
#include "havok_collection_queries.h"
#include "havok_collection_swapped_cast.h"

class c_havok_shape_list_releasable_child;
class c_havok_shape_list_cleanup_view
{
public:
	virtual void slot0(int flags) = 0;
	long field_4;
	long field_8;
	c_havok_shape_list_releasable_child **objects;
	int count;
	void havok_shape_list_agent_cleanup();
};

// The swapped agent accepts the list second and passes it first to the base constructor.
class c_havok_shape_list_agent_swapped : public c_havok_shape_list_agent
{
public:
	c_havok_shape_list_agent_swapped(c_havok_child_dispatch_shape **other, s_havok_list_parent_body const *description, s_havok_list_agent_context const *context, long pair_contact_manager) :
		c_havok_shape_list_agent(description, other, context, pair_contact_manager)
	{
	}

	// Each query receives the list as the second body.
	virtual void get_penetrations(void const *other, s_havok_shape_list_side const *description, void const *input, void *collector)
	{
		havok_shape_list_agent_penetrations_swapped((long)other, description, (long)input, (long)collector);
	}
	virtual void get_closest_points(void const *other, s_havok_shape_list_side const *description, void const *input, void *collector)
	{
		havok_shape_list_agent_closest_points_swapped((long)other, description, (long)input, (long)collector);
	}
	virtual void cast_pair(void const *other, s_havok_shape_list_side const *description, s_havok_shape_list_cast_query const *query, void *collector, void *start)
	{
		havok_shape_list_agent_linear_cast_swapped((long)other, description, query, (long)collector, (long)start);
	}
	virtual void process_contacts(void const *other, s_havok_shape_list_side const *description, void const *input, s_havok_shape_list_contact_array **hits)
	{
		havok_shape_list_agent_collect_contacts_swapped((long)other, description, (long)input, hits);
	}
	virtual void cleanup()
	{
		((c_havok_shape_list_cleanup_view *)this)->havok_shape_list_agent_cleanup();
	}
	virtual void is_swapped(bool *result)
	{
		c_havok_pair_order_query::havok_pair_agent_is_swapped(result);
	}
	virtual void update_filter(s_havok_shape_list_other_shape **other, s_havok_shape_list_side const *description, s_havok_shape_list_query_input const *context)
	{
		havok_shape_list_agent_update_filter_swapped(other, description, context);
	}
};

CHECK_LAYOUT(offsetof(c_havok_shape_list_agent_swapped, children) ==
	offsetof(c_havok_shape_list_cleanup_view, objects));
CHECK_LAYOUT(offsetof(c_havok_shape_list_agent_swapped, children) +
	offsetof(s_havok_list_child_agents, size) == offsetof(c_havok_shape_list_cleanup_view, count));

// The swapped agent adds no data, so both destructors do the same work as those of the base agent.
// @retail 0x2ee1c0 destructor c_havok_shape_list_agent_swapped
// @retail 0x2ee190 deleting c_havok_shape_list_agent_swapped

// @retail 0x2ee1d0
c_havok_collection_agent_base *__cdecl havok_shape_list_agent_create_swapped(
	c_havok_child_dispatch_shape **other, s_havok_list_parent_body const *description,
	s_havok_list_agent_context const *context, long pair_contact_manager)
{
	return new c_havok_shape_list_agent_swapped(other, description, context, pair_contact_manager);
}

struct s_havok_collection_query_side;
struct s_havok_early_out_collector;
struct s_havok_list_agent_context;
struct s_havok_list_parent_body;
struct s_havok_collection_query_input;
struct s_havok_cast_query;
class c_havok_collection_agent_base;
c_havok_collection_agent_base *__cdecl havok_shape_list_agent_create_swapped(
	c_havok_child_dispatch_shape **other, s_havok_list_parent_body const *description,
	s_havok_list_agent_context const *context, long pair_contact_manager);

// Type 10 identifies a shape list. The dispatcher expands -1 to shape types 1 through 31.
// @retail 0x2ee240
void __cdecl havok_shape_list_agent_register(s_havok_collision_dispatcher *table)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[0] = (s_havok_agent_callback)havok_shape_list_agent_create;
	handlers.handler[1] = (s_havok_agent_callback)havok_collection_query_penetrations;
	handlers.handler[2] = (s_havok_agent_callback)havok_collection_query_closest_points;
	handlers.handler[3] = (s_havok_agent_callback)havok_collection_query_linear_cast;
	table->havok_agent_table_register_pair(&handlers, 10, -1);

	// Both registrations cover a list against a list. This second one installs the swapped handlers for it.
	handlers.handler[0] = (s_havok_agent_callback)havok_shape_list_agent_create_swapped;
	handlers.handler[1] = (s_havok_agent_callback)havok_collection_query_penetrations_swapped;
	handlers.handler[2] = (s_havok_agent_callback)havok_collection_query_closest_points_swapped;
	handlers.handler[3] = (s_havok_agent_callback)havok_collection_query_linear_cast_swapped;
	table->havok_agent_table_register_pair(&handlers, -1, 10);
}
