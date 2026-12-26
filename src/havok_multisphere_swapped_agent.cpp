// @flags /O2 /GL- /GX
// The swapped agent handles pairs with the multisphere second. It swaps the bodies for the
// sphere tests and returns contacts in the caller's order.

#include "havok_multisphere_agents.h"
#include "layout_checks.h"

extern __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4];

struct s_havok_collection_agent_entry;
class c_havok_keyed_agent_owner
{
public:
	virtual void slot0(int flags) = 0;
	long field_4;
	long field_8;
	s_havok_collection_agent_entry *entries;
	int count;
	void havok_collection_agent_cleanup();
};

CHECK_LAYOUT(offsetof(c_havok_multisphere_agent, agents) == offsetof(c_havok_keyed_agent_owner, entries) &&
	offsetof(c_havok_multisphere_agent, agents) + offsetof(s_havok_entry_storage, entry_count) ==
		offsetof(c_havok_keyed_agent_owner, count) &&
	sizeof(s_havok_sphere_entry) == 8 && offsetof(s_havok_sphere_entry, agent) == 4);

// The sphere entries share the collection layout, so collection cleanup can release the child
// agents and then delete their owner.
void c_havok_multisphere_agent::cleanup()
{
	((c_havok_keyed_agent_owner *)this)->havok_collection_agent_cleanup();
}

// @retail 0x2e8c80 destructor c_havok_multisphere_agent

// @retail 0x2e8e60 deleting c_havok_multisphere_agent

// The base agent checks the flip collector's stop flag. Forwarding a pair does not copy
// the caller's stop flag back, so the caller cannot stop the sphere loop early.
// @retail 0x2e8ce0
void c_havok_multisphere_agent_swapped::havok_multisphere_agent_penetrations(s_havok_child_query_body const *other_body, void const *multisphere_body, void const *input, void *collector)
{
	c_havok_flip_body_pair_collector flipped((c_havok_collision_body_pair_collector *)collector);
	c_havok_multisphere_agent::havok_multisphere_agent_penetrations(
		(s_havok_child_query_body const *)multisphere_body, other_body, input, &flipped);
}

// @retail 0x2e8d40
void c_havok_multisphere_agent_swapped::havok_multisphere_agent_closest_points(s_havok_child_query_body const *other_body, void const *multisphere_body, void const *input, void *collector)
{
	c_havok_flip_point_collector flipped((c_havok_collision_point_collector *)collector);
	c_havok_multisphere_agent::havok_multisphere_agent_closest_points(
		(s_havok_child_query_body const *)multisphere_body, other_body, input, &flipped);
}

// Only contacts added by this pair need their normals reversed.
// @retail 0x2e8da0
void c_havok_multisphere_agent_swapped::havok_multisphere_agent_collect_contacts(s_havok_child_query_body const *other_body, void const *multisphere_body, void const *input, void *collector)
{
	s_havok_collision_output *output = (s_havok_collision_output *)collector;
	long i = output->points->count;
	c_havok_multisphere_agent::havok_multisphere_agent_collect_contacts(
		(s_havok_child_query_body const *)multisphere_body, other_body, input, collector);
	for (; i < output->points->count; ++i)
	{
		__m128 &normal = output->points->data[i].normal;
		normal = _mm_xor_ps(normal, *(const __m128 *)g_havok_vector_sign_mask);
	}
}

// @retail 0x2e8e00
c_havok_multisphere_agent *__cdecl havok_multisphere_agent_create(s_havok_child_query_body const *multisphere_body, s_havok_child_query_body const *other_body, s_havok_dispatch *const *input, void *manager)
{
	return new c_havok_multisphere_agent(multisphere_body, other_body, input, manager);
}

// Reversing the path preserves relative motion when the bodies swap places. The base agent
// uses the first stored agent for every sphere in the cast, even if some spheres lack agents.
// @retail 0x2e8e90
void c_havok_multisphere_agent_swapped::havok_multisphere_agent_linear_cast(s_havok_child_query_body const *other_body, void const *multisphere_body, void const *input, void *collector, void *start_collector)
{
	s_havok_linear_cast_query const *cast_input = (s_havok_linear_cast_query const *)input;
	s_havok_linear_cast_query flipped_input;
	flipped_input.collision = cast_input->collision;
	flipped_input.minimum_approach = cast_input->minimum_approach;
	flipped_input.path_length = cast_input->path_length;
	flipped_input.path = _mm_xor_ps(cast_input->path, *(const __m128 *)g_havok_vector_sign_mask);
	c_havok_flip_cast_collector flipped(cast_input->path, (c_havok_collision_point_collector *)collector);
	if (start_collector)
	{
		c_havok_flip_cast_collector flipped_start(cast_input->path, (c_havok_collision_point_collector *)start_collector);
		c_havok_multisphere_agent::havok_multisphere_agent_linear_cast(
			(s_havok_child_query_body const *)multisphere_body, other_body, &flipped_input, &flipped, &flipped_start);
	}
	else
	{
		c_havok_multisphere_agent::havok_multisphere_agent_linear_cast(
			(s_havok_child_query_body const *)multisphere_body, other_body, &flipped_input, &flipped, 0);
	}
}

// @retail 0x2e8fb0 destructor c_havok_multisphere_agent_swapped

// @retail 0x2e8f80 deleting c_havok_multisphere_agent_swapped

// @retail 0x2e8fc0
c_havok_multisphere_agent *__cdecl havok_multisphere_agent_create_swapped(s_havok_child_query_body const *other_body, s_havok_child_query_body const *multisphere_body, s_havok_dispatch *const *input, void *manager)
{
	return new c_havok_multisphere_agent_swapped(other_body, multisphere_body, input, manager);
}
