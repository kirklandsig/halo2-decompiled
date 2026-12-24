// @flags /O2 /GL- /GX
// Havok (third-party physics library): casting a shape along a path against a shape collection. The cast is
// done by havok_collection_query_linear_cast with the two sides exchanged and the path reversed, and its hits
// are turned back.
#include <xmmintrin.h>
#if GAME_BUILD // the PC version passes hits on through this collector
#include "havok_flip_collectors.h"
#endif

static __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4] = {0x80000000, 0x80000000, 0x80000000, 0x80000000};

struct s_havok_collection_query_side;
struct s_havok_collection_query_input;

void __cdecl havok_collection_query_linear_cast(s_havok_collection_query_side const *a, s_havok_collection_query_side const *b, s_havok_collection_query_input const *input, void *collector, void *start_collector);

// the start of the query's input: the dispatcher, the filter, the tolerance and the settings of casts
struct s_havok_cast_query_header
{
	long field_0;
	long field_4;
	long field_8;
	long field_c;
};

// A cast along direction, whose length is the length of the path. The last two members are real numbers that
// this file only copies.
struct s_havok_cast_query
{
	s_havok_cast_query_header head;
	__m128 direction;
	long minimum_approach;
	long extra_tolerance;
};

// The hit limit starts at the largest finite float and follows the target collector's limit after each hit.
class c_havok_cast_nearest_base
{
public:
	c_havok_cast_nearest_base() : distance(3.40282347e+38f) {}
	virtual ~c_havok_cast_nearest_base() {}

	float distance;
};

// The collector swaps the bodies and reverses the normal. It adds the original displacement multiplied
// by the hit fraction for a sweep or by the signed separation for a starting contact.
class c_havok_cast_flip_collector : public c_havok_cast_nearest_base
{
public:
	c_havok_cast_flip_collector(__m128 const &direction, void *target) : direction(direction), target(target) {}
	virtual ~c_havok_cast_flip_collector() {}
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

// Casts b against collection a. Both collectors use the original direction to restore hit positions.
// The optional second_collector receives closest points at the start of the path.
// @retail 0x2ec580
void __cdecl havok_collection_query_linear_cast_swapped(s_havok_collection_query_side const *b, s_havok_collection_query_side const *a, s_havok_cast_query const *query, void *collector, void *second_collector)
{
	s_havok_cast_query flipped;
	flipped.head = query->head;
	flipped.minimum_approach = query->minimum_approach;
	flipped.extra_tolerance = query->extra_tolerance;
	flipped.direction = _mm_xor_ps(query->direction, *(const __m128 *)g_havok_vector_sign_mask);
	c_havok_cast_flip_collector first(query->direction, collector);
	if (second_collector)
	{
		c_havok_cast_flip_collector second(query->direction, second_collector);
		havok_collection_query_linear_cast(a, b, (s_havok_collection_query_input const *)&flipped, &first, &second);
	}
	else
	{
		havok_collection_query_linear_cast(a, b, (s_havok_collection_query_input const *)&flipped, &first, 0);
	}
}
