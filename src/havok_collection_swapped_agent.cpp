// @flags /O2 /GL- /GX
// Havok (third-party physics library): the collision agent of a pair whose second shape is a shape
// collection. It runs the queries of c_havok_collection_agent with the two sides exchanged and turns the
// results back. The functions that create the agents for both orders and register them with the dispatcher
// are here as well.
#include "havok_referenced_objects.h"
#include <xmmintrin.h>
#include "havok_collection_agent.h"
#include "havok_agent_table.h"
#if GAME_BUILD // the PC version passes pairs and hits on through these collectors
#include "havok_flip_collectors.h"
#endif

// The destructor and the deleting destructor of c_havok_collection_agent. They free the memory of the array
// of children if it has outgrown the room inside the agent.
// @retail 0x2ec820 destructor c_havok_collection_agent
// @retail 0x2eca20 deleting c_havok_collection_agent

struct s_havok_collection_query_side;
struct s_havok_early_out_collector;

static __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4] = {0x80000000, 0x80000000, 0x80000000, 0x80000000};

// a contact that a query collects
struct s_havok_collection_contact
{
	__m128 point;
	__m128 normal;
	__m128 extra;
};

struct s_havok_collection_contact_array
{
	s_havok_collection_contact *data;
	int count;
};

struct s_havok_collection_contact_output
{
	s_havok_collection_contact_array *hits;
};

// the start of the input of a cast: the dispatcher, the filter, the tolerance and the settings of casts
struct s_havok_collection_cast_header
{
	long field_0;
	long field_4;
	long field_8;
	long field_c;
};

// A cast along direction, whose length is the length of the path. The last two members are real numbers that
// this file only copies.
struct s_havok_collection_cast_query
{
	s_havok_collection_cast_header head;
	__m128 direction;
	long minimum_approach;
	long extra_tolerance;
};

// The agent for another shape as the first side and a shape collection as the second. In its functions body
// and description are the collection, and other is the other shape.
class c_havok_collection_agent_swapped : public c_havok_collection_agent
{
public:
	__forceinline c_havok_collection_agent_swapped(c_havok_child_dispatch_shape **other, s_havok_list_parent_body const *description, s_havok_list_agent_context const *context, long manager) :
		c_havok_collection_agent(description, other, context, manager)
	{
	}

	virtual void havok_collection_agent_penetrations(s_havok_collection_query_side const *other, s_havok_collection_query_side const *body, void const *input, s_havok_early_out_collector *collector);
	virtual void havok_collection_agent_closest_points(s_havok_collection_query_side const *other, s_havok_collection_query_side const *body, void const *input, void *collector);
	virtual void havok_collection_agent_linear_cast(s_havok_collection_query_side const *other, s_havok_collection_query_side const *body, s_havok_collection_cast_query const *query, void *collector, void *second_collector);
	virtual void havok_collection_agent_collect_contacts(s_havok_collection_query_side const *other, s_havok_collection_query_side const *body, void const *input, s_havok_collection_contact_output *collector);
	virtual void is_symmetric(bool *result) { *result = true; }
	virtual void havok_collection_agent_update_filter(s_havok_list_parent_body const *other, c_havok_child_dispatch_shape **description, s_havok_list_agent_context const *context);
};

// Its deleting destructor and its destructor. The class adds no data, so they do what those of the base do.
// @retail 0x2ecb40 deleting c_havok_collection_agent_swapped
// @retail 0x2ecb70 destructor c_havok_collection_agent_swapped

// a collector of penetrations, whose flag stops the query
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
	/* In the original's table this slot is c_havok_flip_body_pair_collector::add. With the empty function
	   below, the PC version would lose the pairs found. */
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

// a collector of hits; distance is how near a hit must be to be of use, at the start any distance
class c_havok_collection_nearest_base
{
public:
	c_havok_collection_nearest_base() : distance(3.40282347e+38f) {}
	virtual ~c_havok_collection_nearest_base() {}

	float distance;
};

// passes each hit on to another collector as seen from the other side
class c_havok_collection_hit_flipper : public c_havok_collection_nearest_base
{
public:
	c_havok_collection_hit_flipper(void *target) : target(target) {}
	virtual ~c_havok_collection_hit_flipper() {}
#if GAME_BUILD
	/* In the original's table this slot is c_havok_flip_point_collector::add. With the empty function below,
	   the PC version would lose the hits found. */
	virtual void add_hit(void const *hit)
	{
		((c_havok_flip_point_collector *)(void *)this)->c_havok_flip_point_collector::add((s_havok_collision_point const *)hit);
	}
#else
	virtual void add_hit(void const *hit) {}
#endif

	void *target;
};

// passes each hit on to another collector as seen from the other side, along the query's original direction
class c_havok_collection_cast_flipper : public c_havok_collection_nearest_base
{
public:
	c_havok_collection_cast_flipper(__m128 const &direction, void *target) : direction(direction), target(target) {}
	virtual ~c_havok_collection_cast_flipper() {}
#if GAME_BUILD
	/* The queries call this slot for every hit, so the PC version needs it. In the original's table it is
	   c_havok_flip_cast_collector::add. */
	virtual void add_hit(void const *hit)
	{
		((c_havok_flip_cast_collector *)(void *)this)->c_havok_flip_cast_collector::add((s_havok_collision_point const *)hit);
	}
#endif

	__m128 direction;
	void *target;
};

// Looks for penetrations between the other shape and the collection.
// @retail 0x2ec880
void c_havok_collection_agent_swapped::havok_collection_agent_penetrations(s_havok_collection_query_side const *other, s_havok_collection_query_side const *body, void const *input, s_havok_early_out_collector *collector)
{
	c_havok_collection_pair_swapper swapped(collector);
	c_havok_collection_agent::havok_collection_agent_penetrations(body, other, input, (s_havok_early_out_collector *)&swapped);
}

// Finds the closest points of the other shape and the collection.
// @retail 0x2ec8e0
void c_havok_collection_agent_swapped::havok_collection_agent_closest_points(s_havok_collection_query_side const *other, s_havok_collection_query_side const *body, void const *input, void *collector)
{
	c_havok_collection_hit_flipper flipped(collector);
	c_havok_collection_agent::havok_collection_agent_closest_points(body, other, input, &flipped);
}

// Collects contacts. Only the contacts that this query adds behind those already collected get their
// normals reversed.
// @retail 0x2ec940
void c_havok_collection_agent_swapped::havok_collection_agent_collect_contacts(s_havok_collection_query_side const *other, s_havok_collection_query_side const *body, void const *input, s_havok_collection_contact_output *collector)
{
	int index = collector->hits->count;
	c_havok_collection_agent::havok_collection_agent_collect_contacts(body, other, input, collector);
	for (; index < collector->hits->count; index++)
	{
		__m128 &normal = collector->hits->data[index].normal;
		normal = _mm_xor_ps(normal, *(const __m128 *)g_havok_vector_sign_mask);
	}
}

// Brings the child agents into line with the filter. The types of the parameters come from the base class,
// so the collection and the other shape are cast to each other's type.
// @retail 0x2ec9a0
void c_havok_collection_agent_swapped::havok_collection_agent_update_filter(s_havok_list_parent_body const *other, c_havok_child_dispatch_shape **description, s_havok_list_agent_context const *context)
{
	c_havok_collection_agent::havok_collection_agent_update_filter((s_havok_list_parent_body const *)description, (c_havok_child_dispatch_shape **)other, context);
}

// Creates the agent for a shape collection and another shape.
// @retail 0x2ec9c0
c_havok_collection_agent *__cdecl havok_collection_agent_create(s_havok_list_parent_body const *description, c_havok_child_dispatch_shape **other, s_havok_list_agent_context const *context, long manager)
{
	return new c_havok_collection_agent(description, other, context, manager);
}

// Casts the other shape along the path against the collection, by casting the collection along the reversed
// path. As in the base class, only the agent of the first child is used. second_collector may be 0; it takes
// the closest points at the start of the path.
// @retail 0x2eca50
void c_havok_collection_agent_swapped::havok_collection_agent_linear_cast(s_havok_collection_query_side const *other, s_havok_collection_query_side const *body, s_havok_collection_cast_query const *query, void *collector, void *second_collector)
{
	s_havok_collection_cast_query flipped;
	flipped.head = query->head;
	flipped.minimum_approach = query->minimum_approach;
	flipped.extra_tolerance = query->extra_tolerance;
	flipped.direction = _mm_xor_ps(query->direction, *(const __m128 *)g_havok_vector_sign_mask);
	c_havok_collection_cast_flipper first(query->direction, collector);
	if (second_collector)
	{
		c_havok_collection_cast_flipper second(query->direction, second_collector);
		c_havok_collection_agent::havok_collection_agent_linear_cast(body, other, &flipped, &first, &second);
	}
	else
	{
		c_havok_collection_agent::havok_collection_agent_linear_cast(body, other, &flipped, &first, 0);
	}
}

// Creates the agent for another shape and a shape collection.
// @retail 0x2ecb80
c_havok_collection_agent_swapped *__cdecl havok_collection_agent_create_swapped(c_havok_child_dispatch_shape **other, s_havok_list_parent_body const *description, s_havok_list_agent_context const *context, long manager)
{
	return new c_havok_collection_agent_swapped(other, description, context, manager);
}

struct s_havok_collection_query_input;
struct s_havok_cast_query;
void __cdecl havok_collection_query_penetrations_swapped(s_havok_collection_query_side const *b, s_havok_collection_query_side const *a, s_havok_collection_query_input const *input, s_havok_early_out_collector *collector);
void __cdecl havok_collection_query_closest_points_swapped(s_havok_collection_query_side const *b, s_havok_collection_query_side const *a, s_havok_collection_query_input const *input, void *collector);
void __cdecl havok_collection_query_linear_cast_swapped(s_havok_collection_query_side const *b, s_havok_collection_query_side const *a, s_havok_cast_query const *query, void *collector, void *second_collector);
void __cdecl havok_collection_query_penetrations(s_havok_collection_query_side const *a, s_havok_collection_query_side const *b, s_havok_collection_query_input const *input, s_havok_early_out_collector *collector);
void __cdecl havok_collection_query_closest_points(s_havok_collection_query_side const *a, s_havok_collection_query_side const *b, s_havok_collection_query_input const *input, void *collector);
void __cdecl havok_collection_query_linear_cast(s_havok_collection_query_side const *a, s_havok_collection_query_side const *b, s_havok_collection_query_input const *input, void *collector, void *start_collector);

// Registers the handlers for shape type 2, which all shape collections are handled as, with any type (-1) in
// both orders. The four handlers create the agent, look for penetrations, find closest points and cast.
// @retail 0x2ecbf0
void __cdecl havok_collection_agent_register(s_havok_collision_dispatcher *table)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[0] = (s_havok_agent_callback)havok_collection_agent_create_swapped;
	handlers.handler[1] = (s_havok_agent_callback)havok_collection_query_penetrations_swapped;
	handlers.handler[2] = (s_havok_agent_callback)havok_collection_query_closest_points_swapped;
	handlers.handler[3] = (s_havok_agent_callback)havok_collection_query_linear_cast_swapped;
	table->havok_agent_table_register_pair(&handlers, -1, 2);
	handlers.handler[0] = (s_havok_agent_callback)havok_collection_agent_create;
	handlers.handler[1] = (s_havok_agent_callback)havok_collection_query_penetrations;
	handlers.handler[2] = (s_havok_agent_callback)havok_collection_query_closest_points;
	handlers.handler[3] = (s_havok_agent_callback)havok_collection_query_linear_cast;
	table->havok_agent_table_register_pair(&handlers, 2, -1);
}
