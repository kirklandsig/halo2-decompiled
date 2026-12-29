// @flags /O2 /GL- /GX
// The physics library registers this collision agent for pairs with a collection second.
// It registers the collection-first agent for two collections. Later registrations can replace either choice.
// An agent tests one pair for contacts. A collection groups several child shapes in one body.
// Start with physlib_collection_agent_register at the end of the file. It selects the agent factory
// and the three query functions for each order of the pair. Both factories are here.
// The swapped agent runs the queries of c_physlib_collection_agent with the two sides exchanged
// and restores the caller's order in the results.
#include "physlib_collision_output.h"
#include "physlib_shape_type_names.h"
#include "physlib_referenced_objects.h"
#include <xmmintrin.h>
#include "physlib_collection_agent.h"
#include "physlib_agent_table.h"
#include "physlib_collection_swapped_agent.h"
#include "physlib_collection_queries.h"
#include "physlib_collection_swapped_cast.h"
#include "physlib_flip_forwarding.h"
#include "port_differences.h"

// Both destructors of c_physlib_collection_agent release the child array if it has outgrown
// the space inside the agent. The deleting destructor can also free the agent itself.
// @retail 0x2ec820 destructor c_physlib_collection_agent
// @retail 0x2eca20 deleting c_physlib_collection_agent

struct s_physlib_collection_query_side;
struct s_physlib_early_out_collector;

static __declspec(align(16)) const unsigned long g_physlib_vector_sign_mask[k_physlib_collection_cast_lanes] =
{
	k_physlib_float_sign_bit_mask,
	k_physlib_float_sign_bit_mask,
	k_physlib_float_sign_bit_mask,
	k_physlib_float_sign_bit_mask
};

// The input of a linear cast, a test along a straight path. displacement is the whole path, not a unit vector.
// The last two words preserve the bits of the floats minimum_approach and extra_tolerance that
// physlib_pair_agent_linear_cast reads.
struct s_physlib_collection_cast_query
{
	s_physlib_collection_cast_header head;
	__m128 displacement;
	long minimum_approach;
	long extra_tolerance;
};

// The agent for another shape as the first side and a shape collection as the second. Each child
// that passes the filter can have its own agent to test against the other shape.
class c_physlib_collection_agent_swapped : public c_physlib_collection_agent
{
public:
	__forceinline c_physlib_collection_agent_swapped(c_physlib_child_dispatch_shape **other, s_physlib_list_parent_body const *collection_body, s_physlib_list_agent_context const *context, long manager) :
		c_physlib_collection_agent(collection_body, other, context, manager)
	{
	}

	virtual void physlib_collection_agent_penetrations(s_physlib_collection_query_side const *other, s_physlib_collection_query_side const *collection_body, void const *input, s_physlib_early_out_collector *collector);
	virtual void physlib_collection_agent_closest_points(s_physlib_collection_query_side const *other, s_physlib_collection_query_side const *collection_body, void const *input, void *collector);
	virtual void physlib_collection_agent_linear_cast(s_physlib_collection_query_side const *other, s_physlib_collection_query_side const *collection_body, s_physlib_collection_cast_query const *query, void *collector, void *start_collector);
	virtual void physlib_collection_agent_collect_contacts(s_physlib_collection_query_side const *other,
		s_physlib_collection_query_side const *collection_body, void const *input, s_physlib_collision_output *contact_output);
	virtual void is_swapped(bool *result) { *result = true; }
	virtual void physlib_collection_agent_update_filter(s_physlib_list_parent_body const *other, c_physlib_child_dispatch_shape **collection_body, s_physlib_list_agent_context const *context);
};

// Both destructors of c_physlib_collection_agent_swapped clean up the same storage as the
// corresponding base class destructors. The swapped agent adds no data.
// @retail 0x2ecb40 deleting c_physlib_collection_agent_swapped
// @retail 0x2ecb70 destructor c_physlib_collection_agent_swapped

// A penetration query checks early_out after each child it tests.
class c_physlib_collection_stop_collector
{
public:
	c_physlib_collection_stop_collector() : early_out(false) {}
	virtual ~c_physlib_collection_stop_collector() {}

	bool early_out;
};

// Passes each pair on to another collector with the two sides swapped back. Nothing copies the other
// collector's early_out, so a query with this collector does not stop early.
class c_physlib_collection_pair_swapper : public c_physlib_collection_stop_collector
{
public:
	c_physlib_collection_pair_swapper(s_physlib_early_out_collector *target) : target(target) {}
	virtual ~c_physlib_collection_pair_swapper() {}
	virtual void add_pair(long first, long second) { PHYSLIB_FORWARD_FLIPPED_PAIR(first, second) }

	s_physlib_early_out_collector *target;
};

// The base of the two hit collectors below. A query can use hit_limit to shorten its search.
// The limit is a distance for closest points and starting contacts, or a path fraction for sweep hits.
// It starts at the largest finite float and follows the target collector's limit after each hit.
class c_physlib_collection_hit_limit_base
{
public:
	c_physlib_collection_hit_limit_base() : hit_limit(k_physlib_collection_maximum_hit_distance) {}
	virtual ~c_physlib_collection_hit_limit_base() {}

	float hit_limit;
};

// The collector swaps the bodies, moves the point along the normal and reverses the normal.
class c_physlib_collection_hit_flipper : public c_physlib_collection_hit_limit_base
{
public:
	c_physlib_collection_hit_flipper(void *target) : target(target) {}
	virtual ~c_physlib_collection_hit_flipper() {}
	virtual void add_hit(void const *hit) { PHYSLIB_FORWARD_FLIPPED_CONTACT(hit) }

	void *target;
};

// The collector swaps the bodies and reverses the normal. To the hit point it adds the original displacement multiplied
// by the hit fraction for a sweep or by the signed separation for a starting contact.
class c_physlib_collection_cast_flipper : public c_physlib_collection_hit_limit_base
{
public:
	c_physlib_collection_cast_flipper(__m128 const &displacement, void *target) : displacement(displacement), target(target) {}
	virtual ~c_physlib_collection_cast_flipper() {}
	PORT_ONLY(virtual void add_hit(void const *hit) { PHYSLIB_FORWARD_FLIPPED_SWEEP_HIT(hit) })

	__m128 displacement;
	void *target;
};

// Tests penetrations with the sides exchanged and swaps each reported pair back.
// The caller's early_out does not stop the query.
// @retail 0x2ec880
void c_physlib_collection_agent_swapped::physlib_collection_agent_penetrations(s_physlib_collection_query_side const *other, s_physlib_collection_query_side const *collection_body, void const *input, s_physlib_early_out_collector *collector)
{
	c_physlib_collection_pair_swapper swapped(collector);
	c_physlib_collection_agent::physlib_collection_agent_penetrations(collection_body, other, input, (s_physlib_early_out_collector *)&swapped);
}

// Finds closest points with the sides exchanged and flips each hit back to the caller's order.
// @retail 0x2ec8e0
void c_physlib_collection_agent_swapped::physlib_collection_agent_closest_points(s_physlib_collection_query_side const *other, s_physlib_collection_query_side const *collection_body, void const *input, void *collector)
{
	c_physlib_collection_hit_flipper flipped(collector);
	c_physlib_collection_agent::physlib_collection_agent_closest_points(collection_body, other, input, &flipped);
}

// Collects contacts. Only the contacts that this query adds behind those already collected get their
// normals reversed.
// @retail 0x2ec940
void c_physlib_collection_agent_swapped::physlib_collection_agent_collect_contacts(
	s_physlib_collection_query_side const *other, s_physlib_collection_query_side const *collection_body,
	void const *input, s_physlib_collision_output *contact_output)
{
	int index = contact_output->points->count;
	c_physlib_collection_agent::physlib_collection_agent_collect_contacts(collection_body, other, input,
		contact_output);
	for (; index < contact_output->points->count; index++)
	{
		__m128 &normal = contact_output->points->data[index].normal;
		normal = _mm_xor_ps(normal, *(const __m128 *)g_physlib_vector_sign_mask);
	}
}

// Brings the child agents into line with the filter. A new entry can hold a null agent.
// The inherited signature expects the collection first, but this agent receives it second.
// The casts let the base function receive the two bodies in the order it expects.
// @retail 0x2ec9a0
void c_physlib_collection_agent_swapped::physlib_collection_agent_update_filter(s_physlib_list_parent_body const *other, c_physlib_child_dispatch_shape **collection_body, s_physlib_list_agent_context const *context)
{
	c_physlib_collection_agent::physlib_collection_agent_update_filter(
		(s_physlib_list_parent_body const *)collection_body, (c_physlib_child_dispatch_shape **)other, context);
}

// Creates the agent for a shape collection and another shape.
// @retail 0x2ec9c0
c_physlib_collection_agent *__cdecl physlib_collection_agent_create(s_physlib_list_parent_body const *collection_body, c_physlib_child_dispatch_shape **other, s_physlib_list_agent_context const *context, long manager)
{
	return new c_physlib_collection_agent(collection_body, other, context, manager);
}

// Casts the other shape forward against the collection and reports hits in the caller's body order.
// It does this by casting the collection backward. The base class casts the first stored child
// once per entry. The optional start_collector receives closest points at the start of the path.
// @retail 0x2eca50
void c_physlib_collection_agent_swapped::physlib_collection_agent_linear_cast(s_physlib_collection_query_side const *other, s_physlib_collection_query_side const *collection_body, s_physlib_collection_cast_query const *query, void *collector, void *start_collector)
{
	s_physlib_collection_cast_query flipped;
	flipped.head = query->head;
	flipped.minimum_approach = query->minimum_approach;
	flipped.extra_tolerance = query->extra_tolerance;
	flipped.displacement = _mm_xor_ps(query->displacement, *(const __m128 *)g_physlib_vector_sign_mask);
	c_physlib_collection_cast_flipper cast_collector(query->displacement, collector);
	if (start_collector)
	{
		c_physlib_collection_cast_flipper flipped_start_collector(query->displacement, start_collector);
		c_physlib_collection_agent::physlib_collection_agent_linear_cast(
			collection_body, other, &flipped, &cast_collector, &flipped_start_collector);
	}
	else
	{
		c_physlib_collection_agent::physlib_collection_agent_linear_cast(collection_body, other, &flipped, &cast_collector, 0);
	}
}

// Creates the agent for another shape and a shape collection.
// @retail 0x2ecb80
c_physlib_collection_agent_swapped *__cdecl physlib_collection_agent_create_swapped(c_physlib_child_dispatch_shape **other, s_physlib_list_parent_body const *collection_body, s_physlib_list_agent_context const *context, long manager)
{
	return new c_physlib_collection_agent_swapped(other, collection_body, context, manager);
}

struct s_physlib_collection_query_input;

// Registers agent creation and collision queries for a collection paired with any shape type
// in either order. Both registrations cover a pair of collections, so the second gives that
// pair the collection-first handlers.
// @retail 0x2ecbf0
void __cdecl physlib_collection_agent_register(s_physlib_collision_dispatcher *dispatcher)
{
	s_physlib_agent_callbacks handlers;
	handlers.handler[_physlib_agent_handler_create] = (s_physlib_agent_callback)physlib_collection_agent_create_swapped;
	handlers.handler[_physlib_agent_handler_penetrations] = (s_physlib_agent_callback)physlib_collection_query_penetrations_swapped;
	handlers.handler[_physlib_agent_handler_closest_points] = (s_physlib_agent_callback)physlib_collection_query_closest_points_swapped;
	handlers.handler[_physlib_agent_handler_linear_cast] = (s_physlib_agent_callback)physlib_collection_query_linear_cast_swapped;
	dispatcher->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_all, _physlib_shape_type_collection);
	handlers.handler[_physlib_agent_handler_create] = (s_physlib_agent_callback)physlib_collection_agent_create;
	handlers.handler[_physlib_agent_handler_penetrations] =
		(s_physlib_agent_callback)physlib_collection_query_penetrations;
	handlers.handler[_physlib_agent_handler_closest_points] = (s_physlib_agent_callback)physlib_collection_query_closest_points;
	handlers.handler[_physlib_agent_handler_linear_cast] =
		(s_physlib_agent_callback)physlib_collection_query_linear_cast;
	dispatcher->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_collection, _physlib_shape_type_all);
}
