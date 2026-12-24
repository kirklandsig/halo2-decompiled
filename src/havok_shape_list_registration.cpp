// @flags /O2 /GL- /GX
// Havok (third-party physics library): makes a new list of child objects for
// a pair of shapes given the other way round.
#include "havok_shape_list_agent.h"
#include "havok_agent_table.h"
#include "pair_symmetry.h"
#include <stddef.h>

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

// the list with the two shapes the other way round
class c_havok_shape_list_agent_swapped : public c_havok_shape_list_agent
{
public:
	c_havok_shape_list_agent_swapped(c_havok_child_dispatch_shape **other, s_havok_list_parent_body const *description, s_havok_list_agent_context const *context, long arg_3) :
		c_havok_shape_list_agent(description, other, context, arg_3)
	{
	}

	// Retail 0x412c28. Each query receives the collection in its second argument.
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
	virtual void is_symmetric(bool *result)
	{
		c_havok_pair_symmetry_query::havok_pair_agent_is_symmetric(result);
	}
	virtual void update_filter(s_havok_shape_list_other_shape **other, s_havok_shape_list_side const *description, s_havok_shape_list_query_input const *context)
	{
		havok_shape_list_agent_update_filter_swapped(other, description, context);
	}
};

typedef char assert_child_list_data_offset[(offsetof(c_havok_shape_list_agent_swapped, children) ==
	offsetof(c_havok_shape_list_cleanup_view, objects)) ? 1 : -1];
typedef char assert_child_list_count_offset[(offsetof(c_havok_shape_list_agent_swapped, children) +
	offsetof(s_havok_list_child_agents, size) == offsetof(c_havok_shape_list_cleanup_view, count)) ? 1 : -1];

// its destructor and deleting destructor: the list's, as it adds nothing
// @retail 0x2ee1c0 destructor c_havok_shape_list_agent_swapped
// @retail 0x2ee190 deleting c_havok_shape_list_agent_swapped

// Creates the agent for a shape pair with a shape list as the second shape.
// @retail 0x2ee1d0
c_havok_collection_agent_base *__cdecl havok_shape_list_agent_create_swapped(c_havok_child_dispatch_shape **other, s_havok_list_parent_body const *description, s_havok_list_agent_context const *context, long arg_3)
{
	return new c_havok_shape_list_agent_swapped(other, description, context, arg_3);
}

struct s_havok_collection_query_side;
struct s_havok_early_out_collector;
struct s_havok_list_agent_context;
struct s_havok_list_parent_body;
struct s_havok_collection_query_input;
struct s_havok_cast_query;
class c_havok_collection_agent_base;
struct c_havok_child_dispatch_shape;
c_havok_collection_agent_base *__cdecl havok_shape_list_agent_create(s_havok_list_parent_body const *description, c_havok_child_dispatch_shape **other, s_havok_list_agent_context const *context, long arg_3);
void __cdecl havok_collection_query_penetrations(s_havok_collection_query_side const *a, s_havok_collection_query_side const *b, s_havok_collection_query_input const *input, s_havok_early_out_collector *collector);
void __cdecl havok_collection_query_closest_points(s_havok_collection_query_side const *a, s_havok_collection_query_side const *b, s_havok_collection_query_input const *input, void *collector);
void __cdecl havok_collection_query_linear_cast(s_havok_collection_query_side const *a, s_havok_collection_query_side const *b, s_havok_collection_query_input const *input, void *arg_3, void *arg_4);
c_havok_collection_agent_base *__cdecl havok_shape_list_agent_create_swapped(c_havok_child_dispatch_shape **other, s_havok_list_parent_body const *description, s_havok_list_agent_context const *context, long arg_3);
void __cdecl havok_collection_query_penetrations_swapped(s_havok_collection_query_side const *b, s_havok_collection_query_side const *a, s_havok_collection_query_input const *input, s_havok_early_out_collector *collector);
void __cdecl havok_collection_query_closest_points_swapped(s_havok_collection_query_side const *b, s_havok_collection_query_side const *a, s_havok_collection_query_input const *input, void *collector);
void __cdecl havok_collection_query_linear_cast_swapped(s_havok_collection_query_side const *b, s_havok_collection_query_side const *a, s_havok_cast_query const *query, void *collector, void *second_collector);

// registers handlers for pairs of shape types, each pair both ways round
// where the pair differs
// @retail 0x2ee240
void __cdecl havok_shape_list_agent_register(s_havok_collision_dispatcher *table)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[0] = (s_havok_agent_callback)havok_shape_list_agent_create;
	handlers.handler[1] = (s_havok_agent_callback)havok_collection_query_penetrations;
	handlers.handler[2] = (s_havok_agent_callback)havok_collection_query_closest_points;
	handlers.handler[3] = (s_havok_agent_callback)havok_collection_query_linear_cast;
	table->havok_agent_table_register_pair(&handlers, 10, -1);
	handlers.handler[0] = (s_havok_agent_callback)havok_shape_list_agent_create_swapped;
	handlers.handler[1] = (s_havok_agent_callback)havok_collection_query_penetrations_swapped;
	handlers.handler[2] = (s_havok_agent_callback)havok_collection_query_closest_points_swapped;
	handlers.handler[3] = (s_havok_agent_callback)havok_collection_query_linear_cast_swapped;
	table->havok_agent_table_register_pair(&handlers, -1, 10);
}
