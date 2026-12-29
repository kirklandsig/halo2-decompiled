// @flags /O2 /GL- /GX
// The factories here create a collision agent for a multisphere (a shape made of up to eight spheres)
// and another body, in either order. An agent is the object that finds the contacts of one pair of shapes.
// The multisphere's agent keeps each child agent the dispatcher creates for a sphere
// and releases them all.
// When the multisphere comes second, the swapped agent exchanges the bodies for the sphere tests
// and returns contacts in the caller's order.

#include "physlib_keyed_child_agent.h"
#include "physlib_multisphere_agents.h"
#include "layout_checks.h"

extern __declspec(align(16)) const unsigned long g_physlib_vector_sign_mask[4];

// cleanup reads this agent as a c_physlib_keyed_agent_owner, so the child agents must lie in the same places.
CHECK_LAYOUT(offsetof(c_physlib_multisphere_agent, agents) == offsetof(c_physlib_keyed_agent_owner, entries) &&
	offsetof(c_physlib_multisphere_agent, agents) + offsetof(s_physlib_entry_storage, entry_count) ==
		offsetof(c_physlib_keyed_agent_owner, count) &&
	sizeof(s_physlib_sphere_entry) == sizeof(s_physlib_keyed_child_agent) &&
	offsetof(s_physlib_sphere_entry, agent) == offsetof(s_physlib_keyed_child_agent, child));

// Releases the child agents and deletes this agent. The sphere entries share the layout of a collection
// agent's entries, so the collection cleanup does both.
void c_physlib_multisphere_agent::cleanup()
{
	((c_physlib_keyed_agent_owner *)this)->physlib_collection_agent_cleanup();
}

// The compiler supplies the destructors of both agents.
// @retail 0x2e8c80 destructor c_physlib_multisphere_agent

// @retail 0x2e8e60 deleting c_physlib_multisphere_agent

// Reports overlapping pairs in the caller's order through a collector, a callback object.
// The flip collector exchanges the two bodies of each pair before it forwards the pair to the caller's collector.
// The base agent checks the flip collector's stop flag. Forwarding a pair does not copy
// the caller's stop flag back, so the caller cannot stop the sphere loop early.
// @retail 0x2e8ce0
void c_physlib_multisphere_agent_swapped::physlib_multisphere_agent_penetrations(s_physlib_transform_agent_side const *other_body,
	s_physlib_transform_agent_side const *multisphere_body, void const *input, void *collector)
{
	c_physlib_flip_body_pair_collector flipped((c_physlib_collision_body_pair_collector *)collector);
	c_physlib_multisphere_agent::physlib_multisphere_agent_penetrations(multisphere_body, other_body, input, &flipped);
}

// Reports closest points with the bodies and normals in the caller's order.
// @retail 0x2e8d40
void c_physlib_multisphere_agent_swapped::physlib_multisphere_agent_closest_points(s_physlib_transform_agent_side const *other_body,
	s_physlib_transform_agent_side const *multisphere_body, void const *input, void *collector)
{
	c_physlib_flip_point_collector flipped((c_physlib_collision_point_collector *)collector);
	c_physlib_multisphere_agent::physlib_multisphere_agent_closest_points(multisphere_body, other_body, input,
		&flipped);
}

// Updates the contacts of the stored spheres and reverses their normals for the caller's order.
// Only contacts added by this pair need their normals reversed.
// @retail 0x2e8da0
void c_physlib_multisphere_agent_swapped::physlib_multisphere_agent_collect_contacts(s_physlib_transform_agent_side const *other_body,
	s_physlib_transform_agent_side const *multisphere_body, void const *input, void *collision_output)
{
	s_physlib_collision_output *output = (s_physlib_collision_output *)collision_output;
	long i = output->points->count;
	c_physlib_multisphere_agent::physlib_multisphere_agent_collect_contacts(multisphere_body, other_body, input, collision_output);
	for (; i < output->points->count; ++i)
	{
		__m128 &normal = output->points->data[i].normal;
		normal = _mm_xor_ps(normal, *(const __m128 *)g_physlib_vector_sign_mask);
	}
}

// Creates the agent for a pair with the multisphere first.
// @retail 0x2e8e00
c_physlib_multisphere_agent *__cdecl physlib_multisphere_agent_create(s_physlib_transform_agent_side const *multisphere_body,
	s_physlib_child_query_body const *other_body, s_physlib_dispatch *const *input, void *manager)
{
	return new c_physlib_multisphere_agent(multisphere_body, other_body, input, manager);
}

// Casts the other body against the multisphere by moving the multisphere along the reverse path.
// The base agent uses the first stored agent for every sphere it tests.
// The flip collectors move the results back into the caller's frame. A hit shifts by the original displacement
// times its fraction of the path. A starting contact shifts by the displacement times its signed separation.
// @retail 0x2e8e90
void c_physlib_multisphere_agent_swapped::physlib_multisphere_agent_linear_cast(s_physlib_transform_agent_side const *other_body,
	s_physlib_transform_agent_side const *multisphere_body, void const *input, void *collector, void *start_collector)
{
	s_physlib_linear_cast_query const *cast_input = (s_physlib_linear_cast_query const *)input;
	s_physlib_linear_cast_query flipped_input;
	flipped_input.header = cast_input->header;
	flipped_input.minimum_approach = cast_input->minimum_approach;
	flipped_input.extra_tolerance = cast_input->extra_tolerance;
	flipped_input.displacement = _mm_xor_ps(cast_input->displacement, *(const __m128 *)g_physlib_vector_sign_mask);
	c_physlib_flip_cast_collector flipped(cast_input->displacement, (c_physlib_collision_point_collector *)collector);
	if (start_collector)
	{
		c_physlib_flip_cast_collector flipped_start(cast_input->displacement, (c_physlib_collision_point_collector *)start_collector);
		c_physlib_multisphere_agent::physlib_multisphere_agent_linear_cast(
			multisphere_body, other_body, &flipped_input, &flipped, &flipped_start);
	}
	else
	{
		c_physlib_multisphere_agent::physlib_multisphere_agent_linear_cast(
			multisphere_body, other_body, &flipped_input, &flipped, 0);
	}
}

// @retail 0x2e8fb0 destructor c_physlib_multisphere_agent_swapped

// @retail 0x2e8f80 deleting c_physlib_multisphere_agent_swapped

// Creates the agent for a pair with the multisphere second.
// @retail 0x2e8fc0
c_physlib_multisphere_agent *__cdecl physlib_multisphere_agent_create_swapped(s_physlib_child_query_body const *other_body,
	s_physlib_transform_agent_side const *multisphere_body, s_physlib_dispatch *const *input, void *manager)
{
	return new c_physlib_multisphere_agent_swapped(other_body, multisphere_body, input, manager);
}
