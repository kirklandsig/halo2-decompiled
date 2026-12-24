// @flags /O2 /GL- /GX
// Havok (third-party physics library): a list of child objects' queries with
// a collector of their own: one that stops at the first hit, one that keeps
// the nearest distance, and one that flips the vectors the children added.
#include <xmmintrin.h>
#if GAME_BUILD // for the two slots below
#include "lane_b_flip_collectors.h"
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
	/* the whole game calls this slot, whose function is 0x3018d0, for every pair. verified at 0x412984 */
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
	/* the whole game calls this slot, whose function is 0x3018f0, for every hit. verified at 0x412974 */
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

	void havok_shape_list_agent_collect_contacts(s_havok_shape_list_side const *description, long arg_1, long arg_2, long arg_3);
	void havok_shape_list_agent_closest_points(s_havok_shape_list_side const *description, long arg_1, long arg_2, long arg_3);
	void havok_shape_list_agent_penetrations(s_havok_shape_list_side const *description, long arg_1, long arg_2, c_havok_shape_list_stop_collector *collector);
	void havok_shape_list_agent_penetrations_swapped(long arg_1, s_havok_shape_list_side const *description, long arg_2, long arg_3);
	void havok_shape_list_agent_closest_points_swapped(long arg_1, s_havok_shape_list_side const *description, long arg_2, long arg_3);
	void havok_shape_list_agent_collect_contacts_swapped(long arg_1, s_havok_shape_list_side const *description, long arg_2, s_havok_shape_list_contact_array **hits);
};

// Tests for overlap through the agent of a shape list given second and restores the pair order.
// @retail 0x2eded0
void c_havok_shape_list_agent::havok_shape_list_agent_penetrations_swapped(long arg_1, s_havok_shape_list_side const *description, long arg_2, long arg_3)
{
	c_havok_shape_list_pair_swapper collector(arg_3);
	havok_shape_list_agent_penetrations(description, arg_1, arg_2, &collector);
}

// Finds closest points through the agent of a shape list given second and turns the results back.
// @retail 0x2edf30
void c_havok_shape_list_agent::havok_shape_list_agent_closest_points_swapped(long arg_1, s_havok_shape_list_side const *description, long arg_2, long arg_3)
{
	c_havok_shape_list_hit_flipper nearest(arg_3);
	havok_shape_list_agent_closest_points(description, arg_1, arg_2, (long)&nearest);
}

// Collects contacts through the agent of a shape list given second and flips their normals.
// @retail 0x2edf90
void c_havok_shape_list_agent::havok_shape_list_agent_collect_contacts_swapped(long arg_1, s_havok_shape_list_side const *description, long arg_2, s_havok_shape_list_contact_array **hits)
{
	long first = (*hits)->count;
	havok_shape_list_agent_collect_contacts(description, arg_1, arg_2, (long)hits);
	for (; first < (*hits)->count; first++)
	{
		__m128 &normal = (*hits)->data[first].normal;
		normal = _mm_xor_ps(normal, *(const __m128 *)g_havok_vector_sign_mask);
	}
}
