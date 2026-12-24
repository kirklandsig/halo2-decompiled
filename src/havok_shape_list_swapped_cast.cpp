// @flags /O2 /GL- /GX
// Havok (third-party physics library): a list of child objects' query run
// the other way round: the query's direction is flipped, and the collectors
// (the second one optional) are wrapped in ones that keep the original
// direction.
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
	void havok_shape_list_agent_linear_cast(s_havok_shape_list_side const *description, long arg_1, long arg_2, long arg_3, long arg_4);
	void havok_shape_list_agent_linear_cast_swapped(long arg_1, s_havok_shape_list_side const *description, s_havok_shape_list_cast_query const *query, long arg_3, long arg_4);
};

// Casts through the agent of a shape list given second, reversing the path and turning hits back.
// @retail 0x2ee0a0
void c_havok_shape_list_agent::havok_shape_list_agent_linear_cast_swapped(long arg_1, s_havok_shape_list_side const *description, s_havok_shape_list_cast_query const *query, long arg_3, long arg_4)
{
	s_havok_shape_list_cast_query flipped;
	flipped.head = query->head;
	flipped.minimum_approach = query->minimum_approach;
	flipped.path_length = query->path_length;
	flipped.direction = _mm_xor_ps(query->direction, *(const __m128 *)g_havok_vector_sign_mask);
	c_havok_shape_list_cast_flipper first(query->direction, arg_3);
	if (arg_4)
	{
		c_havok_shape_list_cast_flipper second(query->direction, arg_4);
		havok_shape_list_agent_linear_cast(description, arg_1, (long)&flipped, (long)&first, (long)&second);
	}
	else
	{
		havok_shape_list_agent_linear_cast(description, arg_1, (long)&flipped, (long)&first, 0);
	}
}
