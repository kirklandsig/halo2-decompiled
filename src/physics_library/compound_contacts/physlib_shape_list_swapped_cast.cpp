// @flags /O2 /GL- /GX
// When the list is the second shape, the agent reverses the cast so it can test the list first.
#include "physlib_reversed_cast.h"
#include "physlib_shape_list_swapped.h"
#include <xmmintrin.h>

// The input of a linear cast, with the same fields as s_physlib_swapped_cast_query in physlib_reversed_cast.h.
// Reversal copies the dispatcher, collision filter, tolerance and cast settings address as four words.
// Both distance limits also travel as float bits.
struct s_physlib_shape_list_cast_query
{
	s_physlib_swapped_cast_header header;
	__m128 displacement;
	long minimum_approach;
	long extra_tolerance;
};

typedef c_physlib_flip_cast_collector c_physlib_shape_list_cast_flipper;

// Reverses the cast to test the shape list first and reports hits in the caller's frame.
// Both collectors shift hits along the original displacement. The optional start collector
// scales it by the contact's signed separation instead of a cast fraction.
// @retail 0x2ee0a0
void c_physlib_shape_list_agent::physlib_shape_list_agent_linear_cast_swapped(
	long other, s_physlib_shape_list_body const *list_body, s_physlib_shape_list_cast_query const *query,
	long collector, long start_collector)
{
	s_physlib_shape_list_cast_query flipped;
	flipped.header = query->header;
	flipped.minimum_approach = query->minimum_approach;
	flipped.extra_tolerance = query->extra_tolerance;
	// The four sign bits reverse the displacement in one vector operation.
	flipped.displacement = _mm_xor_ps(query->displacement, *(const __m128 *)g_physlib_vector_sign_mask);
	c_physlib_shape_list_cast_flipper cast_collector(query->displacement, collector);
	// The list-first cast takes the query and collector addresses as words.
	if (start_collector)
	{
		c_physlib_shape_list_cast_flipper flipped_start_collector(query->displacement, start_collector);
		physlib_shape_list_agent_linear_cast(list_body, other, (long)&flipped, (long)&cast_collector, (long)&flipped_start_collector);
	}
	else
	{
		physlib_shape_list_agent_linear_cast(list_body, other, (long)&flipped, (long)&cast_collector, 0);
	}
}
