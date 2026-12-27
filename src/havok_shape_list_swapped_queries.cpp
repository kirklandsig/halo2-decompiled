// @flags /O2 /GL- /GX
// Shape list queries expect the list first. When it comes second, these wrappers
// reverse the inputs and report the results in the caller's body order.
// The list-first methods take collector and contact array addresses as words.

#include "havok_shape_list_swapped.h"
#include "havok_collision_output.h"
#include "havok_collection_queries.h"
#include <float.h>
#include <xmmintrin.h>
#if GAME_BUILD
#include "havok_flip_collectors.h"
#endif

// Each word flips the sign of one float when the mask is read as a vector.
static __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[k_havok_collection_cast_lanes] =
{
	k_havok_float_sign_bit_mask, k_havok_float_sign_bit_mask,
	k_havok_float_sign_bit_mask, k_havok_float_sign_bit_mask
};

// Both wrappers store the receiving collector at the same offset as the corresponding flip collector.
class c_havok_shape_list_pair_swapper : public c_havok_shape_list_stop_collector
{
public:
	virtual ~c_havok_shape_list_pair_swapper() {}
#if GAME_BUILD
	// Forwards each overlapping pair to the caller's collector in reverse order.
	// The PC build needs this virtual slot for child queries.
	virtual void add_pair(void const *first, void const *second)
	{
		((c_havok_flip_body_pair_collector *)(void *)this)->c_havok_flip_body_pair_collector::add(
			(s_havok_child_query_body const *)first, (s_havok_child_query_body const *)second);
	}
#endif

	long output_collector;

	c_havok_shape_list_pair_swapper(long output_collector_) : output_collector(output_collector_) {}
};

class c_havok_shape_list_nearest_base
{
public:
	virtual ~c_havok_shape_list_nearest_base() {}

	// A closer hit can lower this distance limit for the remaining children.
	float distance;

	c_havok_shape_list_nearest_base() : distance(FLT_MAX) {}
};

class c_havok_shape_list_hit_flipper : public c_havok_shape_list_nearest_base
{
public:
	virtual ~c_havok_shape_list_hit_flipper() {}
#if GAME_BUILD
	// Moves the hit to the other body, reverses its normal and forwards it to the caller's collector.
	// The PC build needs this virtual slot for child queries.
	virtual void add_hit(void const *hit)
	{
		((c_havok_flip_point_collector *)(void *)this)->c_havok_flip_point_collector::add((s_havok_collision_point const *)hit);
	}
#endif

	long output_collector;

	c_havok_shape_list_hit_flipper(long output_collector_) : output_collector(output_collector_) {}
};

// Each contact holds a position and signed distance, a normal and a contact ID.
struct s_havok_shape_list_contact_array
{
	s_havok_agent_contact_point *data;
	long count;
};

// Tests the list's children for overlap with the other body and reports pairs in the caller's order.
// The collector ignores the caller's request to stop early.
// @retail 0x2eded0
void c_havok_shape_list_agent::havok_shape_list_agent_penetrations_swapped(long other_body, s_havok_shape_list_side const *list_body, long input, long output_collector)
{
	c_havok_shape_list_pair_swapper collector(output_collector);
	havok_shape_list_agent_penetrations(list_body, other_body, input, &collector);
}

// Finds the closest points on the children and the other body and reports them in the caller's order.
// The collector moves each point from the other body to the list child.
// It reverses the normal and keeps the distance.
// @retail 0x2edf30
void c_havok_shape_list_agent::havok_shape_list_agent_closest_points_swapped(long other_body, s_havok_shape_list_side const *list_body, long input, long output_collector)
{
	c_havok_shape_list_hit_flipper nearest(output_collector);
	havok_shape_list_agent_closest_points(list_body, other_body, input, (long)&nearest);
}

// Appends contacts between the list's children and the other body.
// Only contacts appended by this query need their normals reversed.
// @retail 0x2edf90
void c_havok_shape_list_agent::havok_shape_list_agent_collect_contacts_swapped(long other_body, s_havok_shape_list_side const *list_body, long input, s_havok_shape_list_contact_array **hits)
{
	long contact_index = (*hits)->count;
	havok_shape_list_agent_collect_contacts(list_body, other_body, input, (long)hits);
	for (; contact_index < (*hits)->count; contact_index++)
	{
		__m128 &normal = (*hits)->data[contact_index].normal;
		normal = _mm_xor_ps(normal, *(const __m128 *)g_havok_vector_sign_mask);
	}
}
