// @flags /O2 /GL- /GX
// Havok, the physics library, uses this collision agent when the second shape is a collection.
// An agent tests one pair for contacts. A collection groups several child shapes in one body.
// Start with havok_collection_agent_register at the end of the file. It selects the agent factory
// and the three query functions for each order of the pair. Both factories are here.
// The swapped agent runs the queries of c_havok_collection_agent with the two sides exchanged
// and restores the caller's order in the results.
#include "havok_collision_output.h"
#include "havok_shape_type_names.h"
#include "havok_referenced_objects.h"
#include <xmmintrin.h>
#include "havok_collection_agent.h"
#include "havok_agent_table.h"
#include "havok_collection_swapped_agent.h"
#include "havok_collection_queries.h"
#include "havok_collection_swapped_cast.h"

#if GAME_BUILD // the PC version passes pairs and hits on through these collectors
#include "havok_flip_collectors.h"
#endif

// Both destructors of c_havok_collection_agent release the child array if it has outgrown
// the space inside the agent. The deleting destructor can also free the agent itself.
// @retail 0x2ec820 destructor c_havok_collection_agent
// @retail 0x2eca20 deleting c_havok_collection_agent

struct s_havok_collection_query_side;
struct s_havok_early_out_collector;

static __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[k_havok_collection_cast_lanes] =
{
	k_havok_float_sign_bit_mask,
	k_havok_float_sign_bit_mask,
	k_havok_float_sign_bit_mask,
	k_havok_float_sign_bit_mask
};

// direction is the full displacement. The last two words preserve the bits of the floats
// minimum_approach and extra_tolerance that havok_pair_agent_linear_cast reads.
struct s_havok_collection_cast_query
{
	s_havok_collection_cast_header head;
	__m128 direction;
	long minimum_approach;
	long extra_tolerance;
};

// The agent for another shape as the first side and a shape collection as the second. Each child
// that passes the filter can have its own agent to test against the other shape.
class c_havok_collection_agent_swapped : public c_havok_collection_agent
{
public:
	__forceinline c_havok_collection_agent_swapped(c_havok_child_dispatch_shape **other, s_havok_list_parent_body const *collection_body, s_havok_list_agent_context const *context, long manager) :
		c_havok_collection_agent(collection_body, other, context, manager)
	{
	}

	virtual void havok_collection_agent_penetrations(s_havok_collection_query_side const *other, s_havok_collection_query_side const *collection_body, void const *input, s_havok_early_out_collector *collector);
	virtual void havok_collection_agent_closest_points(s_havok_collection_query_side const *other, s_havok_collection_query_side const *collection_body, void const *input, void *collector);
	virtual void havok_collection_agent_linear_cast(s_havok_collection_query_side const *other, s_havok_collection_query_side const *collection_body, s_havok_collection_cast_query const *query, void *collector, void *start_collector);
	virtual void havok_collection_agent_collect_contacts(s_havok_collection_query_side const *other,
		s_havok_collection_query_side const *collection_body, void const *input, s_havok_collision_output *contact_output);
	virtual void is_swapped(bool *result) { *result = true; }
	virtual void havok_collection_agent_update_filter(s_havok_list_parent_body const *other, c_havok_child_dispatch_shape **collection_body, s_havok_list_agent_context const *context);
};

// Both destructors of c_havok_collection_agent_swapped clean up the same storage as the
// corresponding base class destructors. The swapped agent adds no data.
// @retail 0x2ecb40 deleting c_havok_collection_agent_swapped
// @retail 0x2ecb70 destructor c_havok_collection_agent_swapped

// A penetration query checks early_out after each child it tests.
class c_havok_collection_stop_collector
{
public:
	c_havok_collection_stop_collector() : early_out(false) {}
	virtual ~c_havok_collection_stop_collector() {}

	bool early_out;
};

// Passes each pair on to another collector with the two sides swapped back. Nothing copies the other
// collector's early_out, so a query with this collector does not stop early.
class c_havok_collection_pair_swapper : public c_havok_collection_stop_collector
{
public:
	c_havok_collection_pair_swapper(s_havok_early_out_collector *target) : target(target) {}
	virtual ~c_havok_collection_pair_swapper() {}
#if GAME_BUILD
	/* Forwards the pair with the bodies back in the caller's order.
	   In the original's table this slot is c_havok_flip_body_pair_collector::add.
	   With the empty function below, the PC version would lose the pairs found. */
	virtual void add_pair(long first, long second)
	{
		((c_havok_flip_body_pair_collector *)(void *)this)->c_havok_flip_body_pair_collector::add(
			(s_havok_child_query_body const *)first, (s_havok_child_query_body const *)second);
	}
#else
	virtual void add_pair(long first, long second) {}
#endif

	s_havok_early_out_collector *target;
};

// The hit limit starts at the largest finite float and follows the target collector's limit after each hit.
class c_havok_collection_nearest_base
{
public:
	c_havok_collection_nearest_base() : distance(k_havok_collection_maximum_hit_distance) {}
	virtual ~c_havok_collection_nearest_base() {}

	float distance;
};

// The collector swaps the bodies, moves the point along the normal and reverses the normal.
class c_havok_collection_hit_flipper : public c_havok_collection_nearest_base
{
public:
	c_havok_collection_hit_flipper(void *target) : target(target) {}
	virtual ~c_havok_collection_hit_flipper() {}
#if GAME_BUILD
	/* Moves the point to the other body, reverses the normal and forwards the hit in the caller's order.
	   In the original's table this slot is c_havok_flip_point_collector::add.
	   With the empty function below, the PC version would lose the hits found. */
	virtual void add_hit(void const *hit)
	{
		((c_havok_flip_point_collector *)(void *)this)->c_havok_flip_point_collector::add((s_havok_collision_point const *)hit);
	}
#else
	virtual void add_hit(void const *hit) {}
#endif

	void *target;
};

// The collector swaps the bodies and reverses the normal. It adds the original displacement multiplied
// by the hit fraction for a sweep or by the signed separation for a starting contact.
class c_havok_collection_cast_flipper : public c_havok_collection_nearest_base
{
public:
	c_havok_collection_cast_flipper(__m128 const &direction, void *target) : direction(direction), target(target) {}
	virtual ~c_havok_collection_cast_flipper() {}
#if GAME_BUILD
	/* Moves the hit back into the original cast's frame, reverses the normal and forwards the hit
	   with the bodies swapped back. The queries call this slot for every hit, so the PC version
	   needs it. In the original's table it is c_havok_flip_cast_collector::add. */
	virtual void add_hit(void const *hit)
	{
		((c_havok_flip_cast_collector *)(void *)this)->c_havok_flip_cast_collector::add((s_havok_collision_point const *)hit);
	}
#endif

	__m128 direction;
	void *target;
};

// Tests penetrations with the sides exchanged and swaps each reported pair back.
// The caller's early_out does not stop the query.
// @retail 0x2ec880
void c_havok_collection_agent_swapped::havok_collection_agent_penetrations(s_havok_collection_query_side const *other, s_havok_collection_query_side const *collection_body, void const *input, s_havok_early_out_collector *collector)
{
	c_havok_collection_pair_swapper swapped(collector);
	c_havok_collection_agent::havok_collection_agent_penetrations(collection_body, other, input, (s_havok_early_out_collector *)&swapped);
}

// Finds closest points with the sides exchanged and flips each hit back to the caller's order.
// @retail 0x2ec8e0
void c_havok_collection_agent_swapped::havok_collection_agent_closest_points(s_havok_collection_query_side const *other, s_havok_collection_query_side const *collection_body, void const *input, void *collector)
{
	c_havok_collection_hit_flipper flipped(collector);
	c_havok_collection_agent::havok_collection_agent_closest_points(collection_body, other, input, &flipped);
}

// Collects contacts. Only the contacts that this query adds behind those already collected get their
// normals reversed.
// @retail 0x2ec940
void c_havok_collection_agent_swapped::havok_collection_agent_collect_contacts(
	s_havok_collection_query_side const *other, s_havok_collection_query_side const *collection_body,
	void const *input, s_havok_collision_output *contact_output)
{
	int index = contact_output->points->count;
	c_havok_collection_agent::havok_collection_agent_collect_contacts(collection_body, other, input, contact_output);
	for (; index < contact_output->points->count; index++)
	{
		__m128 &normal = contact_output->points->data[index].normal;
		normal = _mm_xor_ps(normal, *(const __m128 *)g_havok_vector_sign_mask);
	}
}

// Brings the child agents into line with the filter. A new entry can hold a null agent.
// The inherited signature expects the collection first, but this agent receives it second.
// The casts let the base function receive the two bodies in the order it expects.
// @retail 0x2ec9a0
void c_havok_collection_agent_swapped::havok_collection_agent_update_filter(s_havok_list_parent_body const *other, c_havok_child_dispatch_shape **collection_body, s_havok_list_agent_context const *context)
{
	c_havok_collection_agent::havok_collection_agent_update_filter(
		(s_havok_list_parent_body const *)collection_body, (c_havok_child_dispatch_shape **)other, context);
}

// Creates the agent for a shape collection and another shape.
// @retail 0x2ec9c0
c_havok_collection_agent *__cdecl havok_collection_agent_create(s_havok_list_parent_body const *collection_body, c_havok_child_dispatch_shape **other, s_havok_list_agent_context const *context, long manager)
{
	return new c_havok_collection_agent(collection_body, other, context, manager);
}

// Casts the other shape forward against the collection and reports hits in the caller's body order.
// It does this by casting the collection backward. The base class casts the first stored child
// once per entry. The optional start_collector receives closest points at the start of the path.
// @retail 0x2eca50
void c_havok_collection_agent_swapped::havok_collection_agent_linear_cast(s_havok_collection_query_side const *other, s_havok_collection_query_side const *collection_body, s_havok_collection_cast_query const *query, void *collector, void *start_collector)
{
	s_havok_collection_cast_query flipped;
	flipped.head = query->head;
	flipped.minimum_approach = query->minimum_approach;
	flipped.extra_tolerance = query->extra_tolerance;
	flipped.direction = _mm_xor_ps(query->direction, *(const __m128 *)g_havok_vector_sign_mask);
	c_havok_collection_cast_flipper cast_collector(query->direction, collector);
	if (start_collector)
	{
		c_havok_collection_cast_flipper flipped_start_collector(query->direction, start_collector);
		c_havok_collection_agent::havok_collection_agent_linear_cast(
			collection_body, other, &flipped, &cast_collector, &flipped_start_collector);
	}
	else
	{
		c_havok_collection_agent::havok_collection_agent_linear_cast(collection_body, other, &flipped, &cast_collector, 0);
	}
}

// Creates the agent for another shape and a shape collection.
// @retail 0x2ecb80
c_havok_collection_agent_swapped *__cdecl havok_collection_agent_create_swapped(c_havok_child_dispatch_shape **other, s_havok_list_parent_body const *collection_body, s_havok_list_agent_context const *context, long manager)
{
	return new c_havok_collection_agent_swapped(other, collection_body, context, manager);
}

struct s_havok_collection_query_input;

// Registers agent creation and collision queries for a collection paired with any shape type
// in either order. Both registrations cover a pair of collections, so the second gives that
// pair the collection-first handlers.
// @retail 0x2ecbf0
void __cdecl havok_collection_agent_register(s_havok_collision_dispatcher *dispatcher)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[_havok_agent_handler_create] = (s_havok_agent_callback)havok_collection_agent_create_swapped;
	handlers.handler[_havok_agent_handler_penetrations] = (s_havok_agent_callback)havok_collection_query_penetrations_swapped;
	handlers.handler[_havok_agent_handler_closest_points] = (s_havok_agent_callback)havok_collection_query_closest_points_swapped;
	handlers.handler[_havok_agent_handler_linear_cast] = (s_havok_agent_callback)havok_collection_query_linear_cast_swapped;
	dispatcher->havok_agent_table_register_pair(&handlers, _havok_shape_type_all, _havok_shape_type_collection);
	handlers.handler[_havok_agent_handler_create] = (s_havok_agent_callback)havok_collection_agent_create;
	handlers.handler[_havok_agent_handler_penetrations] = (s_havok_agent_callback)havok_collection_query_penetrations;
	handlers.handler[_havok_agent_handler_closest_points] = (s_havok_agent_callback)havok_collection_query_closest_points;
	handlers.handler[_havok_agent_handler_linear_cast] = (s_havok_agent_callback)havok_collection_query_linear_cast;
	dispatcher->havok_agent_table_register_pair(&handlers, _havok_shape_type_collection, _havok_shape_type_all);
}
