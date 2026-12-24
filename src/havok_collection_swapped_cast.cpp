// @flags /O2 /GL- /GX
// Havok (third-party physics library): the query of havok_collection_query_linear_cast run with the two
// sides the other way round: the query's direction is flipped, and the
// collectors (the second one optional) are wrapped in ones that keep the
// original direction.
#include <xmmintrin.h>
#if GAME_BUILD // for the slot below
#include "havok_flip_collectors.h"
#endif

static __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4] = {0x80000000, 0x80000000, 0x80000000, 0x80000000};

struct s_havok_collection_query_side;
struct s_havok_collection_query_input;

void __cdecl havok_collection_query_linear_cast(s_havok_collection_query_side const *a, s_havok_collection_query_side const *b, s_havok_collection_query_input const *input, void *arg_3, void *arg_4);

// the query's head (its dispatcher and filter, then two more values), its
// direction and two values after it
struct s_havok_cast_query_header
{
	long field_0;
	long field_4;
	long field_8;
	long field_c;
};

struct s_havok_cast_query
{
	s_havok_cast_query_header head;
	__m128 direction;
	long minimum_approach;
	long extra_tolerance;
};

// a collector that keeps the nearest result, starting from the largest float
class c_havok_cast_nearest_base
{
public:
	c_havok_cast_nearest_base() : distance(3.40282347e+38f) {}
	virtual ~c_havok_cast_nearest_base() {}

	float distance;
};

// passes each result on to another collector with the query's original
// direction
class c_havok_cast_flip_collector : public c_havok_cast_nearest_base
{
public:
	c_havok_cast_flip_collector(__m128 const &direction, void *target) : direction(direction), target(target) {}
	virtual ~c_havok_cast_flip_collector() {}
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

// Casts with a shape collection as the second shape, reversing the path and turning hits back.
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
