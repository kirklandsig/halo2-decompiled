// @flags /O2 /GL- /GX
// Havok (third-party physics library): destroys an object holding a value and
// an array of 8-byte elements, releasing the storage unless the array does
// not own it.
#include "havok_referenced_objects.h"
#include <xmmintrin.h>
#include "havok_collection_agent.h"
#include "havok_agent_table.h"
#if GAME_BUILD // for the three slots below
#include "havok_flip_collectors.h"
#endif

// the keyed list's destructor and deleting destructor (slot 0 of retail's
// table 0x412b60)
// @retail 0x2ec820 destructor c_havok_collection_agent
// @retail 0x2eca20 deleting c_havok_collection_agent

// the queries of a shape collection (havok_collection_agent_cleanup) run with the two sides given
// the other way round, each through a collector that turns results back

struct s_havok_collection_query_side;
struct s_havok_early_out_collector;

static __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4] = {0x80000000, 0x80000000, 0x80000000, 0x80000000};

// the hits a collector gathers: a point, a normal and two more vectors' worth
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

struct s_havok_collection_cast_header
{
	long field_0;
	long field_4;
	long field_8;
	long field_c;
};

struct s_havok_collection_cast_query
{
	s_havok_collection_cast_header head;
	__m128 direction;
	long minimum_approach;
	long extra_tolerance;
};

// the keyed list of child objects with the two sides the other way round.
// Retail's table 0x412b80 (verified at 0x412b80): the deleting destructor
// (0x2ecb40), the base's four queries with the two sides swapped back
// (0x2ec880, 0x2ec8e0, 0x2eca50, 0x2ec940), the shared release (havok_collection_agent_cleanup),
// the shared "symmetric" answer (havok_pair_agent_is_symmetric) and the refresh (0x2ec9a0).
class c_havok_collection_agent_swapped : public c_havok_collection_agent
{
public:
	__forceinline c_havok_collection_agent_swapped(c_havok_child_dispatch_shape **other, s_havok_list_parent_body const *description, s_havok_list_agent_context const *context, long arg_3) :
		c_havok_collection_agent(description, other, context, arg_3)
	{
	}

	virtual void havok_collection_agent_penetrations(s_havok_collection_query_side const *other, s_havok_collection_query_side const *body, void const *input, s_havok_early_out_collector *collector);
	virtual void havok_collection_agent_closest_points(s_havok_collection_query_side const *other, s_havok_collection_query_side const *body, void const *input, void *collector);
	virtual void havok_collection_agent_linear_cast(s_havok_collection_query_side const *other, s_havok_collection_query_side const *body, s_havok_collection_cast_query const *query, void *collector, void *second_collector);
	virtual void havok_collection_agent_collect_contacts(s_havok_collection_query_side const *other, s_havok_collection_query_side const *body, void const *input, s_havok_collection_contact_output *collector);
	virtual void is_symmetric(bool *result) { *result = true; }
	virtual void havok_collection_agent_update_filter(s_havok_list_parent_body const *other, c_havok_child_dispatch_shape **description, s_havok_list_agent_context const *context);
};

// its destructor (the keyed list's, as it adds nothing) and deleting
// destructor
// @retail 0x2ecb40 deleting c_havok_collection_agent_swapped
// @retail 0x2ecb70 destructor c_havok_collection_agent_swapped

// a collector that stops a query early once its flag is set
class c_havok_collection_stop_collector
{
public:
	c_havok_collection_stop_collector() : early_out(false) {}
	virtual ~c_havok_collection_stop_collector() {}

	bool early_out;
};

// passes each pair on to another collector with the two sides swapped back
class c_havok_collection_pair_swapper : public c_havok_collection_stop_collector
{
public:
	c_havok_collection_pair_swapper(s_havok_early_out_collector *target) : target(target) {}
	virtual ~c_havok_collection_pair_swapper() {}
#if GAME_BUILD
	/* the slot's real function, 0x3018d0: with the checker's empty one the pairs found would be lost.
	   verified at 0x412984 */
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

// a collector that keeps the nearest result, starting from the largest float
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
	/* the slot's real function, 0x3018f0: with the checker's empty one the hits found would be lost.
	   verified at 0x412974 */
	virtual void add_hit(void const *hit)
	{
		((c_havok_flip_point_collector *)(void *)this)->c_havok_flip_point_collector::add((s_havok_collision_point const *)hit);
	}
#else
	virtual void add_hit(void const *hit) {}
#endif

	void *target;
};

// passes each result on to another collector with the query's original
// direction
class c_havok_collection_cast_flipper : public c_havok_collection_nearest_base
{
public:
	c_havok_collection_cast_flipper(__m128 const &direction, void *target) : direction(direction), target(target) {}
	virtual ~c_havok_collection_cast_flipper() {}
#if GAME_BUILD
	/* the whole game calls this slot, whose function is 0x301970, for every hit. verified at 0x41297c */
	virtual void add_hit(void const *hit)
	{
		((c_havok_flip_cast_collector *)(void *)this)->c_havok_flip_cast_collector::add((s_havok_collision_point const *)hit);
	}
#endif

	__m128 direction;
	void *target;
};

// Tests a shape collection for overlap through its child agents until the collector has enough.
// @retail 0x2ec880
void c_havok_collection_agent_swapped::havok_collection_agent_penetrations(s_havok_collection_query_side const *other, s_havok_collection_query_side const *body, void const *input, s_havok_early_out_collector *collector)
{
	c_havok_collection_pair_swapper swapped(collector);
	c_havok_collection_agent::havok_collection_agent_penetrations(body, other, input, (s_havok_early_out_collector *)&swapped);
}

// Finds closest points to a shape collection through its child agents.
// @retail 0x2ec8e0
void c_havok_collection_agent_swapped::havok_collection_agent_closest_points(s_havok_collection_query_side const *other, s_havok_collection_query_side const *body, void const *input, void *collector)
{
	c_havok_collection_hit_flipper flipped(collector);
	c_havok_collection_agent::havok_collection_agent_closest_points(body, other, input, &flipped);
}

// the hits the query adds get their normals flipped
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

// brings the list up to date with the two sides swapped back
// @retail 0x2ec9a0
void c_havok_collection_agent_swapped::havok_collection_agent_update_filter(s_havok_list_parent_body const *other, c_havok_child_dispatch_shape **description, s_havok_list_agent_context const *context)
{
	c_havok_collection_agent::havok_collection_agent_update_filter((s_havok_list_parent_body const *)description, (c_havok_child_dispatch_shape **)other, context);
}

// creates the keyed list of child objects for a pair
// @retail 0x2ec9c0
c_havok_collection_agent *__cdecl havok_collection_agent_create(s_havok_list_parent_body const *description, c_havok_child_dispatch_shape **other, s_havok_list_agent_context const *context, long arg_3)
{
	return new c_havok_collection_agent(description, other, context, arg_3);
}
// Casts through the agent of the first child once per child, since the entry never advances.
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

// creates the keyed list for a pair with the two sides the other way round
// @retail 0x2ecb80
c_havok_collection_agent_swapped *__cdecl havok_collection_agent_create_swapped(c_havok_child_dispatch_shape **other, s_havok_list_parent_body const *description, s_havok_list_agent_context const *context, long arg_3)
{
	return new c_havok_collection_agent_swapped(other, description, context, arg_3);
}

struct s_havok_collection_query_input;
struct s_havok_cast_query;
void __cdecl havok_collection_query_penetrations_swapped(s_havok_collection_query_side const *b, s_havok_collection_query_side const *a, s_havok_collection_query_input const *input, s_havok_early_out_collector *collector);
void __cdecl havok_collection_query_closest_points_swapped(s_havok_collection_query_side const *b, s_havok_collection_query_side const *a, s_havok_collection_query_input const *input, void *collector);
void __cdecl havok_collection_query_linear_cast_swapped(s_havok_collection_query_side const *b, s_havok_collection_query_side const *a, s_havok_cast_query const *query, void *collector, void *second_collector);
void __cdecl havok_collection_query_penetrations(s_havok_collection_query_side const *a, s_havok_collection_query_side const *b, s_havok_collection_query_input const *input, s_havok_early_out_collector *collector);
void __cdecl havok_collection_query_closest_points(s_havok_collection_query_side const *a, s_havok_collection_query_side const *b, s_havok_collection_query_input const *input, void *collector);
void __cdecl havok_collection_query_linear_cast(s_havok_collection_query_side const *a, s_havok_collection_query_side const *b, s_havok_collection_query_input const *input, void *arg_3, void *arg_4);

// registers the keyed-list handlers for shape type 2 against any type, both ways round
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
