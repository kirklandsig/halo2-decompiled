// @flags /O2 /GL- /GX
// Shape list queries expect the list first. When it comes second, these wrappers
// reverse the inputs and report the results in the caller's body order.
// The list-first methods take the other body and input addresses as words.
// They also take the closest-point collector and the address of the contact array pointer as words.

#include "physlib_shape_list_swapped.h"
#include "physlib_collision_output.h"
#include "physlib_collection_queries.h"
#include "physlib_flip_forwarding.h"
#include "port_differences.h"
#include <float.h>
#include <xmmintrin.h>

// Each word flips the sign of one float when the mask is read as a vector.
static __declspec(align(16)) const unsigned long g_physlib_vector_sign_mask[k_physlib_collection_cast_lanes] =
{
	k_physlib_float_sign_bit_mask, k_physlib_float_sign_bit_mask,
	k_physlib_float_sign_bit_mask, k_physlib_float_sign_bit_mask
};

// The two collectors below swap the bodies of each result and pass it on to output_collector.
// In the original, the add methods of c_physlib_flip_body_pair_collector and c_physlib_flip_point_collector
// do the work. The matching build leaves those methods out here. The PC version forwards to them.
// Both wrappers store the receiving collector at the same offset as the corresponding flip collector.
class c_physlib_shape_list_pair_swapper : public c_physlib_shape_list_stop_collector
{
public:
	virtual ~c_physlib_shape_list_pair_swapper() {}
	PORT_ONLY(virtual void add_pair(void const *first, void const *second) { PHYSLIB_FORWARD_FLIPPED_PAIR(first, second) })

	long output_collector;

	c_physlib_shape_list_pair_swapper(long output_collector_) : output_collector(output_collector_) {}
};

class c_physlib_shape_list_nearest_base
{
public:
	virtual ~c_physlib_shape_list_nearest_base() {}

	// A closer hit can lower this distance limit for the remaining children.
	float distance;

	c_physlib_shape_list_nearest_base() : distance(FLT_MAX) {}
};

class c_physlib_shape_list_hit_flipper : public c_physlib_shape_list_nearest_base
{
public:
	virtual ~c_physlib_shape_list_hit_flipper() {}
	PORT_ONLY(virtual void add_hit(void const *hit) { PHYSLIB_FORWARD_FLIPPED_CONTACT(hit) })

	long output_collector;

	c_physlib_shape_list_hit_flipper(long output_collector_) : output_collector(output_collector_) {}
};

// Each contact holds a position and signed distance, a normal and a contact ID.
struct s_physlib_shape_list_contact_array
{
	s_physlib_agent_contact_point *data;
	long count;
};

// Tests the list's children for overlap with the other body and reports pairs in the caller's order.
// The collector ignores the caller's request to stop early.
// @retail 0x2eded0
void c_physlib_shape_list_agent::physlib_shape_list_agent_penetrations_swapped(long other_body, s_physlib_shape_list_body const *list_body, long input, long output_collector)
{
	c_physlib_shape_list_pair_swapper collector(output_collector);
	physlib_shape_list_agent_penetrations(list_body, other_body, input, &collector);
}

// Finds the closest points on the children and the other body and reports them in the caller's order.
// The collector moves each point from the other body to the list child.
// It reverses the normal and keeps the distance.
// @retail 0x2edf30
void c_physlib_shape_list_agent::physlib_shape_list_agent_closest_points_swapped(long other_body, s_physlib_shape_list_body const *list_body, long input, long output_collector)
{
	c_physlib_shape_list_hit_flipper nearest(output_collector);
	physlib_shape_list_agent_closest_points(list_body, other_body, input, (long)&nearest);
}

// Appends contacts between the list's children and the other body.
// Only contacts appended by this query need their normals reversed.
// @retail 0x2edf90
void c_physlib_shape_list_agent::physlib_shape_list_agent_collect_contacts_swapped(long other_body, s_physlib_shape_list_body const *list_body, long input, s_physlib_shape_list_contact_array **hits)
{
	long contact_index = (*hits)->count;
	physlib_shape_list_agent_collect_contacts(list_body, other_body, input, (long)hits);
	for (; contact_index < (*hits)->count; contact_index++)
	{
		__m128 &normal = (*hits)->data[contact_index].normal;
		normal = _mm_xor_ps(normal, *(const __m128 *)g_physlib_vector_sign_mask);
	}
}
