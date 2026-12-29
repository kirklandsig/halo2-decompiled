// @flags /O2 /GL- /GX
// Casting a shape along a path against a shape collection. The cast is done by physlib_collection_query_linear_cast
// with the two sides exchanged and the path reversed, and its hits are turned back.
#include <xmmintrin.h>
#include "physlib_collection_swapped_cast.h"
#include "physlib_collection_queries.h"
#include "physlib_flip_forwarding.h"
#include "port_differences.h"

static __declspec(align(16)) const unsigned long g_physlib_vector_sign_mask[k_physlib_collection_cast_lanes] =
{
	k_physlib_float_sign_bit_mask,
	k_physlib_float_sign_bit_mask,
	k_physlib_float_sign_bit_mask,
	k_physlib_float_sign_bit_mask
};

struct s_physlib_collection_query_side;
struct s_physlib_collection_query_input;

// The input of the cast, with the same fields as s_physlib_collection_cast_query in
// physlib_collection_swapped_agent.cpp. displacement is the whole path, not a unit vector. The last two words preserve
// the bits of the floats minimum_approach and extra_tolerance that physlib_pair_linear_cast reads.
struct s_physlib_cast_query
{
	s_physlib_collection_cast_header head;
	__m128 displacement;
	long minimum_approach;
	long extra_tolerance;
};

// The base of the cast collector below. hit_limit is a path fraction for sweep hits
// or a signed separation for starting contacts.
// It starts at the largest finite float and follows the target collector's limit after each hit.
class c_physlib_cast_hit_limit_base
{
public:
	c_physlib_cast_hit_limit_base() : hit_limit(k_physlib_collection_maximum_hit_distance) {}
	virtual ~c_physlib_cast_hit_limit_base() {}

	float hit_limit;
};

// The collector swaps the bodies and reverses the normal. To the hit point it adds the original displacement multiplied
// by the hit fraction for a sweep or by the signed separation for a starting contact.
class c_physlib_cast_flip_collector : public c_physlib_cast_hit_limit_base
{
public:
	c_physlib_cast_flip_collector(__m128 const &displacement, void *target) : displacement(displacement), target(target) {}
	virtual ~c_physlib_cast_flip_collector() {}
	PORT_ONLY(virtual void add_hit(void const *hit) { PHYSLIB_FORWARD_FLIPPED_SWEEP_HIT(hit) })

	__m128 displacement;
	void *target;
};

// Casts other_body against collection_body. The sweep uses the original displacement times the hit
// fraction to restore hit positions. The optional start_collector gets points shifted by the displacement
// times the signed separation.
// @retail 0x2ec580
void __cdecl physlib_collection_query_linear_cast_swapped(s_physlib_collection_query_side const *other_body, s_physlib_collection_query_side const *collection_body, s_physlib_cast_query const *query, void *collector, void *start_collector)
{
	// The collection query reads the dispatcher and filter at the start of the copied header.
	s_physlib_cast_query flipped;
	flipped.head = query->head;
	flipped.minimum_approach = query->minimum_approach;
	flipped.extra_tolerance = query->extra_tolerance;
	flipped.displacement = _mm_xor_ps(query->displacement, *(const __m128 *)g_physlib_vector_sign_mask);
	c_physlib_cast_flip_collector cast_collector(query->displacement, collector);
	if (start_collector)
	{
		c_physlib_cast_flip_collector flipped_start_collector(query->displacement, start_collector);
		physlib_collection_query_linear_cast(collection_body, other_body,
			(s_physlib_collection_query_input const *)&flipped, &cast_collector, &flipped_start_collector);
	}
	else
	{
		physlib_collection_query_linear_cast(collection_body, other_body,
			(s_physlib_collection_query_input const *)&flipped, &cast_collector, 0);
	}
}
