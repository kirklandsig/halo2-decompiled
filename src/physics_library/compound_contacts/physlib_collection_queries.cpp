// @flags /O2 /GL- /GX
// The physics library tests a shape collection against another shape: for contacts, closest points, penetrations and
// hits along a straight path (a linear cast).
// There are two ways to do it. Functions named physlib_collection_agent_ call the child agents stored for this pair,
// starting with physlib_collection_agent_collect_contacts. Functions named physlib_collection_query_ need no agent.
// They filter the children by key and select a test by the two shape types on each call, as in
// physlib_collection_query_closest_points.
// The collectors at the end restore the caller's order when the collection comes second.
// Each query records start and end marks when the timing buffer has room.
// physlib_collection_agent_cleanup releases the child agents and destroys their owner.
// Collection and multisphere agents share this function because their child arrays have the same layout.

#include "physlib_timer_marks.h"
#include "physlib_collection_agent.h"
#include "physlib_collection_queries.h"
#include "physlib_flip_forwarding.h"

enum
{
	k_physlib_shape_type_count = s_physlib_collision_dispatcher::k_physlib_shape_type_count,
	k_deleting_destructor_free_flag = 1
};

class c_physlib_collection_shape_view;

// The four words of s_physlib_collidable_body with the shape and parent typed for collection queries.
// A child has the placement of its collection.
struct s_physlib_collection_query_side
{
	c_physlib_collection_shape_view const *shape;
	long key;
	long placement;
	s_physlib_collection_query_side const *parent;
};

// The first ten slots follow c_shape_query_base in shape_query_base.h. The dispatcher uses
// kind to select a test. Only collections supply child_count and the key and child lookups.
class c_physlib_collection_shape_view
{
public:
	virtual void unused_destructor_slot() {}
	virtual void unused_copy_name_slot() {}
	virtual void unused_set_name_slot() {}
	virtual void unused_get_type_descriptor_slot() {}
	virtual void unused_add_referenced_object_slot() {}
	// the shape type, including types that physlib_shape_type_get_name leaves unnamed
	virtual long kind() const { return 0; }
	virtual void unused_get_bounds_slot() {}
	virtual void unused_reach_slot() {}
	virtual void unused_cast_ray_slot() {}
	virtual void unused_collect_hit_slot() {}
	virtual void unused_child_count_slot() {}
	// the keys of the children, ending with NONE
	virtual long first_key() const { return NONE; }
	virtual long next_key(long key) const { return NONE; }
	// the child of that key, built in the buffer if the collection does not hold it as a shape
	virtual c_physlib_collection_shape_view const *part(long key, char *buffer) const { return 0; }
};

// The answer of a filter. The constructor is there to match the original's code, which returns the answer
// through a hidden pointer.
class c_physlib_collection_filter_answer
{
public:
	c_physlib_collection_filter_answer() {}

	char value;
};

// the filter of a query, which says whether one child of a collection may meet the other side
class c_physlib_collection_part_filter
{
public:
	virtual c_physlib_collection_filter_answer accepts(s_physlib_collection_query_input const *input,
		s_physlib_collection_query_side const *other, s_physlib_collection_query_side const *container_body,
		c_physlib_collection_shape_view const *container, long key) const = 0;
};

typedef void (__cdecl *t_physlib_collection_penetration_query)(
	s_physlib_collection_query_side const *child_body, s_physlib_collection_query_side const *other_body,
	s_physlib_collection_query_input const *input, s_physlib_early_out_collector *collector);
typedef void (__cdecl *t_physlib_collection_closest_query)(
	s_physlib_collection_query_side const *child_body, s_physlib_collection_query_side const *other_body,
	s_physlib_collection_query_input const *input, void *collector);
typedef void (__cdecl *t_physlib_collection_cast_query)(
	s_physlib_collection_query_side const *child_body, s_physlib_collection_query_side const *other_body,
	s_physlib_collection_query_input const *input, void *collector, void *start_collector);

// The collision dispatcher (s_physlib_collision_dispatcher) as the queries use it: a function for each kind of
// query and each pair of shape types.
struct s_physlib_collection_query_tables
{
	char header_and_factories[sizeof(s_physlib_list_agent_dispatcher)];
	t_physlib_collection_penetration_query penetration_queries[k_physlib_shape_type_count][k_physlib_shape_type_count];
	t_physlib_collection_closest_query closest_point_queries[k_physlib_shape_type_count][k_physlib_shape_type_count];
	t_physlib_collection_cast_query linear_cast_queries[k_physlib_shape_type_count][k_physlib_shape_type_count];
};

// the start of a query's input
struct s_physlib_collection_query_input
{
	s_physlib_collection_query_tables *dispatcher;
	c_physlib_collection_part_filter *filter;
};

// A penetration query stops once the collector sets early_out. This prefix also fits
// c_physlib_stoppable_collector below.
struct s_physlib_early_out_collector
{
	long virtual_table;
	bool early_out;
};

// This view of c_physlib_list_child_agent in physlib_shape_list_agent_queries.cpp has the collection's signatures for
// the same slots to match the original's code.
#define c_physlib_collection_child_agent_view c_physlib_list_child_agent
class c_physlib_collection_child_agent_view
{
public:
	virtual void unused_destructor_slot() = 0;
	virtual void get_penetrations(s_physlib_collection_query_side const *body, void const *other,
		void const *input, s_physlib_early_out_collector *collector) = 0;
	virtual void get_closest_points(s_physlib_collection_query_side const *body, void const *other,
		void const *input, void *collector) = 0;
	virtual void cast_pair(s_physlib_collection_query_side const *body, void const *other,
		void const *query, void *collector, void *start_collector) = 0;
	virtual void process_contacts(s_physlib_collection_query_side const *body, void const *other,
		void const *input, void *contact_output) = 0;
	virtual void release() = 0;
};
#undef c_physlib_collection_child_agent_view

// Releases every child agent and then destroys the agent itself through destroy, its deleting destructor.
// @retail 0x2ebc50
void c_physlib_keyed_agent_owner::physlib_collection_agent_cleanup()
{
	for (int i = 0; i < count; i++)
	{
		entries[i].child->release();
	}
	destroy(k_deleting_destructor_free_flag);
}

// Collects the contacts of a shape collection through its child agents.
// @retail 0x2ebc80
void c_physlib_collection_agent::physlib_collection_agent_collect_contacts(s_physlib_collection_query_side const *body, s_physlib_collection_query_side const *other, void const *input, s_physlib_collision_output *contact_output)
{
	physlib_timer_try_append("TtShapeCollection");
	__declspec(align(16)) char buffer[sizeof(s_physlib_collection_child_buffer)];
	c_physlib_collection_shape_view const *container = body->shape;
	s_physlib_keyed_child_agent const *entry = children.data;
	s_physlib_collection_query_side part;
	part.parent = body;
	part.placement = body->placement;
	for (int i = children.size - 1; i >= 0; i--)
	{
		long const key = entry->key;
		part.shape = container->part(key, buffer);
		part.key = key;
		entry->child->process_contacts(&part, other, input, contact_output);
		entry++;
	}
	physlib_timer_try_append("Et");
}

// Finds closest points to a shape collection through its child agents.
// @retail 0x2ebd60
void c_physlib_collection_agent::physlib_collection_agent_closest_points(s_physlib_collection_query_side const *body, s_physlib_collection_query_side const *other, void const *input, void *collector)
{
	physlib_timer_try_append("TtShapeCollection");
	__declspec(align(16)) char buffer[sizeof(s_physlib_collection_child_buffer)];
	c_physlib_collection_shape_view const *container = body->shape;
	s_physlib_keyed_child_agent const *entry = children.data;
	s_physlib_collection_query_side part;
	part.parent = body;
	part.placement = body->placement;
	for (int i = children.size - 1; i >= 0; i--)
	{
		long const key = entry->key;
		part.shape = container->part(key, buffer);
		part.key = key;
		entry->child->get_closest_points(&part, other, input, collector);
		entry++;
	}
	physlib_timer_try_append("Et");
}

// Finds closest points between each accepted child and the other body and sends them to the collector.
// The two shape types select the query for each child.
// @retail 0x2ebe40
void __cdecl physlib_collection_query_closest_points(s_physlib_collection_query_side const *collection_body, s_physlib_collection_query_side const *other_body, s_physlib_collection_query_input const *input, void *collector)
{
	physlib_timer_try_append("TtShapeCollection");
	__declspec(align(16)) char buffer[sizeof(s_physlib_collection_child_buffer)];
	s_physlib_collection_query_side part;
	part.placement = collection_body->placement;
	c_physlib_collection_shape_view const *container = collection_body->shape;
	part.parent = collection_body;
	long const other_shape_kind = other_body->shape->kind();
	for (long key = container->first_key(); key != NONE; key = container->next_key(key))
	{
		if (input->filter->accepts(input, other_body, collection_body, container, key).value)
		{
			part.shape = container->part(key, buffer);
			part.key = key;
			input->dispatcher->closest_point_queries[part.shape->kind()][other_shape_kind](&part, other_body, input, collector);
		}
	}
	physlib_timer_try_append("Et");
}

// Casts the collection against the other body along a straight path, but tests only its first stored child.
// This test runs once per stored entry. As in the original, the entry pointer never advances,
// so the other children are never tested.
// The optional start_collector receives closest points at the start of the path.
// @retail 0x2ebf50
void c_physlib_collection_agent::physlib_collection_agent_linear_cast(s_physlib_collection_query_side const *body, s_physlib_collection_query_side const *other, s_physlib_collection_cast_query const *query, void *collector, void *start_collector)
{
	physlib_timer_try_append("TtShapeCollection");
	__declspec(align(16)) char buffer[sizeof(s_physlib_collection_child_buffer)];
	c_physlib_collection_shape_view const *container = body->shape;
	s_physlib_keyed_child_agent const *entry = children.data;
	s_physlib_collection_query_side part;
	part.parent = body;
	part.placement = body->placement;
	for (int i = children.size - 1; i >= 0; i--)
	{
		long const key = entry->key;
		part.shape = container->part(key, buffer);
		part.key = key;
		entry->child->cast_pair(&part, other, query, collector, start_collector);
	}
	physlib_timer_try_append("Et");
}

// Casts each accepted child of the collection against the other body.
// The dispatcher selects the cast by the two shape types without using a stored agent.
// @retail 0x2ec020
void __cdecl physlib_collection_query_linear_cast(s_physlib_collection_query_side const *collection_body, s_physlib_collection_query_side const *other_body, s_physlib_collection_query_input const *input, void *collector, void *start_collector)
{
	physlib_timer_try_append("TtShapeCollection");
	__declspec(align(16)) char buffer[sizeof(s_physlib_collection_child_buffer)];
	s_physlib_collection_query_side part;
	part.placement = collection_body->placement;
	c_physlib_collection_shape_view const *container = collection_body->shape;
	part.parent = collection_body;
	long const other_shape_kind = other_body->shape->kind();
	for (long key = container->first_key(); key != NONE; key = container->next_key(key))
	{
		if (input->filter->accepts(input, other_body, collection_body, container, key).value)
		{
			part.shape = container->part(key, buffer);
			part.key = key;
			input->dispatcher->linear_cast_queries[part.shape->kind()][other_shape_kind](
				&part, other_body, input, collector, start_collector);
		}
	}
	physlib_timer_try_append("Et");
}

// Looks for penetrations through the child agents until the collector has enough.
// @retail 0x2ec130
void c_physlib_collection_agent::physlib_collection_agent_penetrations(s_physlib_collection_query_side const *body, s_physlib_collection_query_side const *other, void const *input, s_physlib_early_out_collector *collector)
{
	physlib_timer_try_append("TtShapeCollection");
	__declspec(align(16)) char buffer[sizeof(s_physlib_collection_child_buffer)];
	c_physlib_collection_shape_view const *container = body->shape;
	s_physlib_keyed_child_agent const *entry = children.data;
	s_physlib_collection_query_side part;
	part.parent = body;
	part.placement = body->placement;
	for (int i = children.size - 1; i >= 0; i--)
	{
		long const key = entry->key;
		part.shape = container->part(key, buffer);
		part.key = key;
		entry->child->get_penetrations(&part, other, input, collector);
		if (collector->early_out)
		{
			break;
		}
		entry++;
	}
	physlib_timer_try_append("Et");
}

// Reports pairs in which an accepted child overlaps the other body.
// Stops when the collector asks to stop or the keys run out.
// @retail 0x2ec200
void __cdecl physlib_collection_query_penetrations(s_physlib_collection_query_side const *collection_body, s_physlib_collection_query_side const *other_body, s_physlib_collection_query_input const *input, s_physlib_early_out_collector *collector)
{
	physlib_timer_try_append("TtShapeCollection");
	__declspec(align(16)) char buffer[sizeof(s_physlib_collection_child_buffer)];
	s_physlib_collection_query_side part;
	part.placement = collection_body->placement;
	c_physlib_collection_shape_view const *container = collection_body->shape;
	part.parent = collection_body;
	long const other_shape_kind = other_body->shape->kind();
	for (long key = container->first_key(); key != NONE; key = container->next_key(key))
	{
		if (input->filter->accepts(input, other_body, collection_body, container, key).value)
		{
			part.shape = container->part(key, buffer);
			part.key = key;
			input->dispatcher->penetration_queries[part.shape->kind()][other_shape_kind](&part, other_body, input, collector);
			if (collector->early_out)
			{
				break;
			}
		}
	}
	physlib_timer_try_append("Et");
}

// When the collection comes second, these collectors reverse the results of a collection-first test.
// A penetration query checks early_out after each child it tests.
class c_physlib_stoppable_collector
{
public:
	c_physlib_stoppable_collector() : early_out(false) {}
	virtual ~c_physlib_stoppable_collector() {}

	bool early_out;
};

// Passes each pair on to another collector with the two sides swapped back. Nothing copies the other
// collector's early_out, so a query with this collector does not stop early.
class c_physlib_pair_swap_collector : public c_physlib_stoppable_collector
{
public:
	c_physlib_pair_swap_collector(s_physlib_early_out_collector *target) : target(target) {}
	virtual ~c_physlib_pair_swap_collector() {}
	virtual void add_pair(long first, long second) { PHYSLIB_FORWARD_FLIPPED_PAIR(first, second) }

	s_physlib_early_out_collector *target;
};

// The base of the collector below. A query can use hit_limit to shorten its search for closer points.
// It starts at the largest finite float and follows the target collector's limit after each hit.
class c_physlib_hit_limit_collector
{
public:
	c_physlib_hit_limit_collector() : hit_limit(k_physlib_collection_maximum_hit_distance) {}
	virtual ~c_physlib_hit_limit_collector() {}

	float hit_limit;
};

// The collector swaps the bodies, moves the point along the normal and reverses the normal.
class c_physlib_hit_flip_collector : public c_physlib_hit_limit_collector
{
public:
	c_physlib_hit_flip_collector(void *target) : target(target) {}
	virtual ~c_physlib_hit_flip_collector() {}
	virtual void add_hit(void const *hit) { PHYSLIB_FORWARD_FLIPPED_CONTACT(hit) }

	void *target;
};

// Tests for penetrations when the caller supplies the collection second. Tests the collection
// first and swaps each reported pair back. The caller's early_out does not stop the query.
// @retail 0x2ec310
void __cdecl physlib_collection_query_penetrations_swapped(s_physlib_collection_query_side const *other_body, s_physlib_collection_query_side const *collection_body, s_physlib_collection_query_input const *input, s_physlib_early_out_collector *collector)
{
	c_physlib_pair_swap_collector swapped(collector);
	physlib_collection_query_penetrations(collection_body, other_body, input,
		(s_physlib_early_out_collector *)&swapped);
}

// Finds closest points when the caller supplies the collection second. Tests the collection
// first and flips each hit back to the caller's order.
// @retail 0x2ec370
void __cdecl physlib_collection_query_closest_points_swapped(s_physlib_collection_query_side const *other_body, s_physlib_collection_query_side const *collection_body, s_physlib_collection_query_input const *input, void *collector)
{
	c_physlib_hit_flip_collector flipped(collector);
	physlib_collection_query_closest_points(collection_body, other_body, input, &flipped);
}
