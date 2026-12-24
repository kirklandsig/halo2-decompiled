// @flags /O2 /GL- /GX
// Havok (third-party physics library): destroys an object holding a value and
// an array of 8-byte elements, releasing the storage unless the array does
// not own it.
#include "reference_counted_2d88a0.h"
#include <xmmintrin.h>
#include "keyed_list_2ec680.h"
#include "agent_table_2e5d50.h"
#if GAME_BUILD // for the three slots below
#include "lane_b_flip_collectors.h"
#endif

// the keyed list's destructor and deleting destructor (slot 0 of retail's
// table 0x412b60)
// @retail 0x2ec820 destructor keyed_list_2ec680
// @retail 0x2eca20 deleting keyed_list_2ec680

// the queries of a shape collection (0x2ebc50) run with the two sides given
// the other way round, each through a collector that turns results back

struct body_2ebc80;
struct collector_2ebc80;

static __declspec(align(16)) const unsigned long g_4124a0[4] = {0x80000000, 0x80000000, 0x80000000, 0x80000000};

// the hits a collector gathers: a point, a normal and two more vectors' worth
struct hit_2ec940
{
	__m128 point;
	__m128 normal;
	__m128 extra;
};

struct hit_array_2ec940
{
	hit_2ec940 *data;
	int count;
};

struct hit_list_2ec940
{
	hit_array_2ec940 *hits;
};

struct head_2eca50
{
	long field_0;
	long field_4;
	long field_8;
	long field_c;
};

struct query_2eca50
{
	head_2eca50 head;
	__m128 direction;
	long field_20;
	long field_24;
};

// the keyed list of child objects with the two sides the other way round.
// Retail's table 0x412b80 (verified at 0x412b80): the deleting destructor
// (0x2ecb40), the base's four queries with the two sides swapped back
// (0x2ec880, 0x2ec8e0, 0x2eca50, 0x2ec940), the shared release (0x2ebc50),
// the shared "symmetric" answer (0x31bc80) and the refresh (0x2ec9a0).
class swapped_keyed_list_2ecb80 : public keyed_list_2ec680
{
public:
	__forceinline swapped_keyed_list_2ecb80(typed_2edd00 **other, description_2edd00 const *description, context_2edd00 const *context, long arg_3) :
		keyed_list_2ec680(description, other, context, arg_3)
	{
	}

	virtual void function_2ec130(body_2ebc80 const *other, body_2ebc80 const *body, void const *input, collector_2ebc80 *collector);
	virtual void function_2ebd60(body_2ebc80 const *other, body_2ebc80 const *body, void const *input, void *collector);
	virtual void function_2ebf50(body_2ebc80 const *other, body_2ebc80 const *body, query_2eca50 const *query, void *collector, void *second_collector);
	virtual void function_2ebc80(body_2ebc80 const *other, body_2ebc80 const *body, void const *input, hit_list_2ec940 *collector);
	virtual void is_symmetric(bool *result) { *result = true; }
	virtual void function_2ec3d0(description_2edd00 const *other, typed_2edd00 **description, context_2edd00 const *context);
};

// its destructor (the keyed list's, as it adds nothing) and deleting
// destructor
// @retail 0x2ecb40 deleting swapped_keyed_list_2ecb80
// @retail 0x2ecb70 destructor swapped_keyed_list_2ecb80

// a collector that stops a query early once its flag is set
class stopping_collector_2ec880
{
public:
	stopping_collector_2ec880() : early_out(false) {}
	virtual ~stopping_collector_2ec880() {}

	bool early_out;
};

// passes each pair on to another collector with the two sides swapped back
class swapped_collector_2ec880 : public stopping_collector_2ec880
{
public:
	swapped_collector_2ec880(collector_2ebc80 *target) : target(target) {}
	virtual ~swapped_collector_2ec880() {}
#if GAME_BUILD
	/* the slot's real function, 0x3018d0: with the checker's empty one the pairs found would be lost.
	   verified at 0x412984 */
	virtual void add_pair(long first, long second)
	{
		((lane_b_flip_body_pair_collector *)(void *)this)->lane_b_flip_body_pair_collector::add(
			(body_2ea940 const *)first, (body_2ea940 const *)second);
	}
#else
	virtual void add_pair(long first, long second) {}
#endif

	collector_2ebc80 *target;
};

// a collector that keeps the nearest result, starting from the largest float
class nearest_collector_2ec8e0
{
public:
	nearest_collector_2ec8e0() : distance(3.40282347e+38f) {}
	virtual ~nearest_collector_2ec8e0() {}

	float distance;
};

// passes each hit on to another collector as seen from the other side
class flipped_hit_collector_2ec8e0 : public nearest_collector_2ec8e0
{
public:
	flipped_hit_collector_2ec8e0(void *target) : target(target) {}
	virtual ~flipped_hit_collector_2ec8e0() {}
#if GAME_BUILD
	/* the slot's real function, 0x3018f0: with the checker's empty one the hits found would be lost.
	   verified at 0x412974 */
	virtual void add_hit(void const *hit)
	{
		((lane_b_flip_point_collector *)(void *)this)->lane_b_flip_point_collector::add((lane_b_cd_point const *)hit);
	}
#else
	virtual void add_hit(void const *hit) {}
#endif

	void *target;
};

// passes each result on to another collector with the query's original
// direction
class flipped_collector_2eca50 : public nearest_collector_2ec8e0
{
public:
	flipped_collector_2eca50(__m128 const &direction, void *target) : direction(direction), target(target) {}
	virtual ~flipped_collector_2eca50() {}
#if GAME_BUILD
	/* the whole game calls this slot, whose function is 0x301970, for every hit. verified at 0x41297c */
	virtual void add_hit(void const *hit)
	{
		((lane_b_flip_cast_collector *)(void *)this)->lane_b_flip_cast_collector::add((lane_b_cd_point const *)hit);
	}
#endif

	__m128 direction;
	void *target;
};

// @retail 0x2ec880
void swapped_keyed_list_2ecb80::function_2ec130(body_2ebc80 const *other, body_2ebc80 const *body, void const *input, collector_2ebc80 *collector)
{
	swapped_collector_2ec880 swapped(collector);
	keyed_list_2ec680::function_2ec130(body, other, input, (collector_2ebc80 *)&swapped);
}

// @retail 0x2ec8e0
void swapped_keyed_list_2ecb80::function_2ebd60(body_2ebc80 const *other, body_2ebc80 const *body, void const *input, void *collector)
{
	flipped_hit_collector_2ec8e0 flipped(collector);
	keyed_list_2ec680::function_2ebd60(body, other, input, &flipped);
}

// the hits the query adds get their normals flipped
// @retail 0x2ec940
void swapped_keyed_list_2ecb80::function_2ebc80(body_2ebc80 const *other, body_2ebc80 const *body, void const *input, hit_list_2ec940 *collector)
{
	int index = collector->hits->count;
	keyed_list_2ec680::function_2ebc80(body, other, input, collector);
	for (; index < collector->hits->count; index++)
	{
		__m128 &normal = collector->hits->data[index].normal;
		normal = _mm_xor_ps(normal, *(const __m128 *)g_4124a0);
	}
}

// brings the list up to date with the two sides swapped back
// @retail 0x2ec9a0
void swapped_keyed_list_2ecb80::function_2ec3d0(description_2edd00 const *other, typed_2edd00 **description, context_2edd00 const *context)
{
	keyed_list_2ec680::function_2ec3d0((description_2edd00 const *)description, (typed_2edd00 **)other, context);
}

// creates the keyed list of child objects for a pair
// @retail 0x2ec9c0
keyed_list_2ec680 *__cdecl function_2ec9c0(description_2edd00 const *description, typed_2edd00 **other, context_2edd00 const *context, long arg_3)
{
	return new keyed_list_2ec680(description, other, context, arg_3);
}
// @retail 0x2eca50
void swapped_keyed_list_2ecb80::function_2ebf50(body_2ebc80 const *other, body_2ebc80 const *body, query_2eca50 const *query, void *collector, void *second_collector)
{
	query_2eca50 flipped;
	flipped.head = query->head;
	flipped.field_20 = query->field_20;
	flipped.field_24 = query->field_24;
	flipped.direction = _mm_xor_ps(query->direction, *(const __m128 *)g_4124a0);
	flipped_collector_2eca50 first(query->direction, collector);
	if (second_collector)
	{
		flipped_collector_2eca50 second(query->direction, second_collector);
		keyed_list_2ec680::function_2ebf50(body, other, &flipped, &first, &second);
	}
	else
	{
		keyed_list_2ec680::function_2ebf50(body, other, &flipped, &first, 0);
	}
}

// creates the keyed list for a pair with the two sides the other way round
// @retail 0x2ecb80
swapped_keyed_list_2ecb80 *__cdecl function_2ecb80(typed_2edd00 **other, description_2edd00 const *description, context_2edd00 const *context, long arg_3)
{
	return new swapped_keyed_list_2ecb80(other, description, context, arg_3);
}

struct input_2ebe40;
struct query_2ec580;
void __cdecl function_2ec310(body_2ebc80 const *b, body_2ebc80 const *a, input_2ebe40 const *input, collector_2ebc80 *collector);
void __cdecl function_2ec370(body_2ebc80 const *b, body_2ebc80 const *a, input_2ebe40 const *input, void *collector);
void __cdecl function_2ec580(body_2ebc80 const *b, body_2ebc80 const *a, query_2ec580 const *query, void *collector, void *second_collector);
void __cdecl function_2ec200(body_2ebc80 const *a, body_2ebc80 const *b, input_2ebe40 const *input, collector_2ebc80 *collector);
void __cdecl function_2ebe40(body_2ebc80 const *a, body_2ebc80 const *b, input_2ebe40 const *input, void *collector);
void __cdecl function_2ec020(body_2ebc80 const *a, body_2ebc80 const *b, input_2ebe40 const *input, void *arg_3, void *arg_4);

// registers the keyed-list handlers for shape type 2 against any type, both ways round
// @retail 0x2ecbf0
void __cdecl function_2ecbf0(s_1c3a40 *table)
{
	handlers_2e5d50 handlers;
	handlers.handler[0] = (handler_2e5d50)function_2ecb80;
	handlers.handler[1] = (handler_2e5d50)function_2ec310;
	handlers.handler[2] = (handler_2e5d50)function_2ec370;
	handlers.handler[3] = (handler_2e5d50)function_2ec580;
	table->function_2e5d50(&handlers, -1, 2);
	handlers.handler[0] = (handler_2e5d50)function_2ec9c0;
	handlers.handler[1] = (handler_2e5d50)function_2ec200;
	handlers.handler[2] = (handler_2e5d50)function_2ebe40;
	handlers.handler[3] = (handler_2e5d50)function_2ec020;
	table->function_2e5d50(&handlers, 2, -1);
}
