// @flags /O2 /GL- /GX
// When the list is the second shape, the agent reverses the cast so it can test the list first.
#include "havok_flip_collectors.h"
#include <xmmintrin.h>

extern __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4];

struct s_havok_shape_list_side;

struct s_havok_shape_list_cast_header
{
	long field_0;
	long field_4;
	long field_8;
	long field_c;
};

struct s_havok_shape_list_cast_query
{
	s_havok_shape_list_cast_header head;
	__m128 direction;
	long minimum_approach;
	long path_length;
};

typedef c_havok_flip_cast_collector c_havok_shape_list_cast_flipper;

class c_havok_shape_list_agent
{
public:
	void havok_shape_list_agent_linear_cast(s_havok_shape_list_side const *description, long other, long query, long collector, long start_collector);
	void havok_shape_list_agent_linear_cast_swapped(long other, s_havok_shape_list_side const *description, s_havok_shape_list_cast_query const *query, long collector, long start_collector);
};

// Both collectors shift hits along the original displacement. The optional start collector
// scales it by the contact's signed separation instead of a cast fraction.
// @retail 0x2ee0a0
void c_havok_shape_list_agent::havok_shape_list_agent_linear_cast_swapped(
	long other, s_havok_shape_list_side const *description, s_havok_shape_list_cast_query const *query,
	long collector, long start_collector)
{
	s_havok_shape_list_cast_query flipped;
	flipped.head = query->head;
	flipped.minimum_approach = query->minimum_approach;
	flipped.path_length = query->path_length;
	flipped.direction = _mm_xor_ps(query->direction, *(const __m128 *)g_havok_vector_sign_mask);
	c_havok_shape_list_cast_flipper cast_collector(query->direction, collector);
	if (start_collector)
	{
		c_havok_shape_list_cast_flipper flipped_start_collector(query->direction, start_collector);
		havok_shape_list_agent_linear_cast(description, other, (long)&flipped, (long)&cast_collector, (long)&flipped_start_collector);
	}
	else
	{
		havok_shape_list_agent_linear_cast(description, other, (long)&flipped, (long)&cast_collector, 0);
	}
}
