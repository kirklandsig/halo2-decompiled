// @flags /O2 /GL- /GX
// Havok (third-party physics library): destroying and creating the
// multisphere agent, and its kind used with the two bodies the other way round.
#include "havok_multisphere_agents.h"
#include <stddef.h>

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

typedef char assert_multisphere_children[
	offsetof(c_havok_multisphere_agent, agents) == offsetof(c_havok_keyed_agent_owner, entries) &&
	offsetof(c_havok_multisphere_agent, agents) + offsetof(s_havok_entry_storage, entry_count) == offsetof(c_havok_keyed_agent_owner, count) &&
	sizeof(s_havok_sphere_entry) == 8 && offsetof(s_havok_sphere_entry, agent) == 4 ? 1 : -1];

// Both sphere tables use the collection operation that releases every child,
// then destroys the collection through its own deleting slot.
void c_havok_multisphere_agent::cleanup()
{
	((c_havok_keyed_agent_owner *)this)->havok_collection_agent_cleanup();
}

// Tests each sphere for overlap through the agent kept for it until the collector has enough.
// @retail 0x2e8c80 destructor c_havok_multisphere_agent

// Tests each sphere for overlap through the agent kept for it until the collector has enough.
// @retail 0x2e8e60 deleting c_havok_multisphere_agent

// Tests each sphere for overlap through the agent kept for it until the collector has enough.
// @retail 0x2e8ce0
void c_havok_symmetric_multisphere_agent::havok_multisphere_agent_penetrations(s_havok_child_query_body const *a, void const *b, void const *input, void *collector)
{
	c_havok_flip_body_pair_collector flipped((c_havok_collision_body_pair_collector *)collector);
	c_havok_multisphere_agent::havok_multisphere_agent_penetrations((s_havok_child_query_body const *)b, a, input, &flipped);
}

// Finds the closest points of each sphere through the agent kept for it.
// @retail 0x2e8d40
void c_havok_symmetric_multisphere_agent::havok_multisphere_agent_closest_points(s_havok_child_query_body const *a, void const *b, void const *input, void *collector)
{
	c_havok_flip_point_collector flipped((c_havok_collision_point_collector *)collector);
	c_havok_multisphere_agent::havok_multisphere_agent_closest_points((s_havok_child_query_body const *)b, a, input, &flipped);
}

// Collects the contacts of each sphere through the agent kept for it.
// @retail 0x2e8da0
void c_havok_symmetric_multisphere_agent::havok_multisphere_agent_collect_contacts(s_havok_child_query_body const *a, void const *b, void const *input, void *collector)
{
	s_havok_collision_output *output = (s_havok_collision_output *)collector;
	long i = output->points->count;
	c_havok_multisphere_agent::havok_multisphere_agent_collect_contacts((s_havok_child_query_body const *)b, a, input, collector);
	for (; i < output->points->count; ++i)
	{
		__m128 &normal = output->points->data[i].normal;
		normal = _mm_xor_ps(normal, *(const __m128 *)g_havok_vector_sign_mask);
	}
}

// Creates the agent for a multisphere against another shape.
// @retail 0x2e8e00
c_havok_multisphere_agent *__cdecl havok_multisphere_agent_create(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *manager)
{
	return new c_havok_multisphere_agent(a, b, input, manager);
}

// Casts each sphere along the path, always through the agent kept for the first sphere.
// @retail 0x2e8e90
void c_havok_symmetric_multisphere_agent::havok_multisphere_agent_linear_cast(s_havok_child_query_body const *a, void const *b, void const *input, void *collector, void *start_collector)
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
		c_havok_multisphere_agent::havok_multisphere_agent_linear_cast((s_havok_child_query_body const *)b, a, &flipped_input, &flipped, &flipped_start);
	}
	else
	{
		c_havok_multisphere_agent::havok_multisphere_agent_linear_cast((s_havok_child_query_body const *)b, a, &flipped_input, &flipped, 0);
	}
}

// Creates the agent for a shape pair with a multisphere as the second shape.
// @retail 0x2e8fb0 destructor c_havok_symmetric_multisphere_agent

// Creates the agent for a shape pair with a multisphere as the second shape.
// @retail 0x2e8f80 deleting c_havok_symmetric_multisphere_agent

// Creates the agent for a shape pair with a multisphere as the second shape.
// @retail 0x2e8fc0
c_havok_multisphere_agent *__cdecl havok_multisphere_agent_create_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *manager)
{
	return new c_havok_symmetric_multisphere_agent(a, b, input, manager);
}
