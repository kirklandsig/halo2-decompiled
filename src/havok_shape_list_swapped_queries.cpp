// @flags /O2 /GL- /GX
// Shape list queries expect the list first. When it comes second, these wrappers
// reverse the inputs and report the results in the caller's body order.

#include <xmmintrin.h>
#if GAME_BUILD
#include "havok_flip_collectors.h"
#endif

static __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4] = {0x80000000, 0x80000000, 0x80000000, 0x80000000};

struct s_havok_shape_list_side;

struct c_havok_shape_list_stop_collector
{
	virtual ~c_havok_shape_list_stop_collector() {}

	bool done;

	c_havok_shape_list_stop_collector() : done(false) {}
};

class c_havok_shape_list_pair_swapper : public c_havok_shape_list_stop_collector
{
public:
	virtual ~c_havok_shape_list_pair_swapper() {}
#if GAME_BUILD
	// The PC build needs this virtual slot so child queries can report each pair in reverse order.
	virtual void add_pair(void const *first, void const *second)
	{
		((c_havok_flip_body_pair_collector *)(void *)this)->c_havok_flip_body_pair_collector::add(
			(s_havok_child_query_body const *)first, (s_havok_child_query_body const *)second);
	}
#endif

	long target;

	c_havok_shape_list_pair_swapper(long target_) : target(target_) {}
};

class c_havok_shape_list_nearest_base
{
public:
	virtual ~c_havok_shape_list_nearest_base() {}

	float distance;

	c_havok_shape_list_nearest_base() : distance(3.40282347e+38f) {}
};

class c_havok_shape_list_hit_flipper : public c_havok_shape_list_nearest_base
{
public:
	virtual ~c_havok_shape_list_hit_flipper() {}
#if GAME_BUILD
	// The PC build needs this virtual slot so child queries can report hits from the other body.
	virtual void add_hit(void const *hit)
	{
		((c_havok_flip_point_collector *)(void *)this)->c_havok_flip_point_collector::add((s_havok_collision_point const *)hit);
	}
#endif

	long target;

	c_havok_shape_list_hit_flipper(long target_) : target(target_) {}
};

struct s_havok_shape_list_contact
{
	char field_0[0x10];
	__m128 normal;
	char field_20[0x10];
};

struct s_havok_shape_list_contact_array
{
	s_havok_shape_list_contact *data;
	long count;
};

class c_havok_shape_list_agent
{
public:
	char unknown0[0xc];
	void *children;
	long count;

	void havok_shape_list_agent_collect_contacts(s_havok_shape_list_side const *description, long other_body, long input, long hits);
	void havok_shape_list_agent_closest_points(s_havok_shape_list_side const *description, long other_body, long input, long output_collector);
	void havok_shape_list_agent_penetrations(s_havok_shape_list_side const *description, long other_body, long input, c_havok_shape_list_stop_collector *collector);
	void havok_shape_list_agent_penetrations_swapped(long other_body, s_havok_shape_list_side const *description, long input, long output_collector);
	void havok_shape_list_agent_closest_points_swapped(long other_body, s_havok_shape_list_side const *description, long input, long output_collector);
	void havok_shape_list_agent_collect_contacts_swapped(long other_body, s_havok_shape_list_side const *description, long input, s_havok_shape_list_contact_array **hits);
};

// The collector swaps each overlapping pair back before forwarding it.
// It ignores the caller's request to stop early.
// @retail 0x2eded0
void c_havok_shape_list_agent::havok_shape_list_agent_penetrations_swapped(long other_body, s_havok_shape_list_side const *description, long input, long output_collector)
{
	c_havok_shape_list_pair_swapper collector(output_collector);
	havok_shape_list_agent_penetrations(description, other_body, input, &collector);
}

// The collector moves each point to the other body, reverses the normal and keeps the distance.
// @retail 0x2edf30
void c_havok_shape_list_agent::havok_shape_list_agent_closest_points_swapped(long other_body, s_havok_shape_list_side const *description, long input, long output_collector)
{
	c_havok_shape_list_hit_flipper nearest(output_collector);
	havok_shape_list_agent_closest_points(description, other_body, input, (long)&nearest);
}

// Only contacts appended by this query need their normals reversed.
// @retail 0x2edf90
void c_havok_shape_list_agent::havok_shape_list_agent_collect_contacts_swapped(long other_body, s_havok_shape_list_side const *description, long input, s_havok_shape_list_contact_array **hits)
{
	long contact_index = (*hits)->count;
	havok_shape_list_agent_collect_contacts(description, other_body, input, (long)hits);
	for (; contact_index < (*hits)->count; contact_index++)
	{
		__m128 &normal = (*hits)->data[contact_index].normal;
		normal = _mm_xor_ps(normal, *(const __m128 *)g_havok_vector_sign_mask);
	}
}
