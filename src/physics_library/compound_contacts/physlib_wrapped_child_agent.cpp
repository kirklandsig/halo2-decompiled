// @flags /O2 /GL- /GX
// The physics library tests a wrapper, a shape that holds one child shape, for collisions by substituting the child at
// the same placement and shape key. The shape key identifies a child inside a compound shape.
// Start at physlib_wrapped_child_agent_register at the end. It selects the functions for each body order.
// An agent handles collision tests for a pair of shapes. The wrapper's agent keeps the child's agent
// for later tests. A single query asks the dispatcher to select a test from the two shape types.
// If only the second body is a wrapper, the query swaps the bodies and reports hits in the caller's order.
// If both bodies are wrappers, the last registration makes the query unwrap the first body first.

#include "physlib_shape_type_names.h"
#include "physlib_wrapper_agents.h"
#include "physlib_wrapped_child_agent.h"

// Build the child body for agent creation with the wrapper as its parent and the same shape key.
// Agent creation sets the parent before the placement to match the original's code.
// The query body constructor stores them in the opposite order.
struct s_physlib_wrapped_child_side : s_physlib_child_query_body
{
	s_physlib_wrapped_child_side(s_physlib_child_query_body const *parent_, void const *placement_,
		s_physlib_child_shape_wrapper const *wrapper)
	{
		parent = parent_;
		placement = placement_;
		void const *child = wrapper->child;
		key = parent->key;
		shape = child;
	}
};

static __declspec(align(16)) const unsigned long g_physlib_vector_sign_mask[4] = {0x80000000, 0x80000000, 0x80000000, 0x80000000};

// @retail 0x2e6380 destructor c_physlib_collision_point_collector

// @retail 0x2e6390 destructor c_physlib_collision_body_pair_collector

// @retail 0x2e7a50 deleting c_physlib_flip_body_pair_collector

// @retail 0x2e7a80 deleting c_physlib_flip_point_collector

// Creates the collision agent for the wrapped child and the other body from their shape types.
// The swapped constructor also puts the wrapper first.
// @retail 0x2e63a0
c_physlib_wrapper_agent::c_physlib_wrapper_agent(
	s_physlib_child_query_body const *wrapped_body, s_physlib_child_query_body const *other_body,
	s_physlib_dispatch *const *input, void *manager)
	: c_physlib_agent_base(manager)
{
	s_physlib_wrapped_child_side child(wrapped_body, wrapped_body->placement,
		(s_physlib_child_shape_wrapper const *)wrapped_body->shape);
	s_physlib_dispatch *table = *input;
	long first = ((c_physlib_shape_type_view *)child.shape)->type();
	long second = ((c_physlib_shape_type_view *)other_body->shape)->type();
	physlib_create_handler_proc handler = table->create[first][second];
	agent = handler(&child, other_body, input, manager);
}

// @retail 0x2e6450
void c_physlib_wrapper_agent::get_penetrations(
	s_physlib_child_query_body const *wrapped_body, void const *other_body, void const *input, void *collector)
{
	s_physlib_child_query_body child(wrapped_body, wrapped_body->placement,
		(s_physlib_child_shape_wrapper const *)wrapped_body->shape);
	agent->get_penetrations(&child, other_body, input, collector);
}

// @retail 0x2e64a0
void __cdecl physlib_wrapped_child_query_penetrations(
	s_physlib_child_query_body const *wrapped_body, s_physlib_child_query_body const *other_body,
	s_physlib_dispatch *const *input, void *collector)
{
	s_physlib_child_query_body child;
	child.placement = wrapped_body->placement;
	child.parent = wrapped_body;
	void const *shape = ((s_physlib_child_shape_wrapper const *)wrapped_body->shape)->child;
	child.key = wrapped_body->key;
	child.shape = shape;
	long second = ((c_physlib_shape_type_view *)other_body->shape)->type();
	long first = ((c_physlib_shape_type_view *)shape)->type();
	(*input)->penetration[first][second](&child, other_body, input, collector);
}

// @retail 0x2e6510
void c_physlib_wrapper_agent::get_closest_points(
	s_physlib_child_query_body const *wrapped_body, void const *other_body, void const *input, void *collector)
{
	s_physlib_child_query_body child(wrapped_body, wrapped_body->placement,
		(s_physlib_child_shape_wrapper const *)wrapped_body->shape);
	agent->get_closest_points(&child, other_body, input, collector);
}

// @retail 0x2e6560
void __cdecl physlib_wrapped_child_query_closest_points(
	s_physlib_child_query_body const *wrapped_body, s_physlib_child_query_body const *other_body,
	s_physlib_dispatch *const *input, void *collector)
{
	s_physlib_child_query_body child;
	child.placement = wrapped_body->placement;
	child.parent = wrapped_body;
	void const *shape = ((s_physlib_child_shape_wrapper const *)wrapped_body->shape)->child;
	child.key = wrapped_body->key;
	child.shape = shape;
	long second = ((c_physlib_shape_type_view *)other_body->shape)->type();
	long first = ((c_physlib_shape_type_view *)shape)->type();
	(*input)->closest[first][second](&child, other_body, input, collector);
}

// @retail 0x2e65d0
void c_physlib_wrapper_agent::linear_cast(
	s_physlib_child_query_body const *wrapped_body, void const *other_body, void const *input, void *collector,
	void *start_collector)
{
	s_physlib_child_query_body child(wrapped_body, wrapped_body->placement,
		(s_physlib_child_shape_wrapper const *)wrapped_body->shape);
	agent->linear_cast(&child, other_body, input, collector, start_collector);
}

// @retail 0x2e6620
void __cdecl physlib_wrapped_child_query_linear_cast(
	s_physlib_child_query_body const *wrapped_body, s_physlib_child_query_body const *other_body,
	s_physlib_dispatch *const *input, void *collector, void *start_collector)
{
	s_physlib_child_query_body child;
	child.placement = wrapped_body->placement;
	child.parent = wrapped_body;
	void const *shape = ((s_physlib_child_shape_wrapper const *)wrapped_body->shape)->child;
	child.key = wrapped_body->key;
	child.shape = shape;
	long second = ((c_physlib_shape_type_view *)other_body->shape)->type();
	long first = ((c_physlib_shape_type_view *)shape)->type();
	(*input)->linear_cast[first][second](&child, other_body, input, collector, start_collector);
}

// @retail 0x2e6690
void c_physlib_wrapper_agent::process_collision(
	s_physlib_child_query_body const *wrapped_body, void const *other_body, void const *input, void *contact_output)
{
	s_physlib_child_query_body child(wrapped_body, wrapped_body->placement,
		(s_physlib_child_shape_wrapper const *)wrapped_body->shape);
	agent->process_collision(&child, other_body, input, contact_output);
}

void c_physlib_wrapper_agent::cleanup()
{
	agent->cleanup();
	delete this;
}

void c_physlib_wrapper_agent::is_swapped(bool *result)
{
	*result = false;
}

// @retail 0x2e66e0
c_physlib_wrapper_agent *__cdecl physlib_wrapped_child_agent_create(
	s_physlib_child_query_body const *wrapped_body, s_physlib_child_query_body const *other_body,
	s_physlib_dispatch *const *input, void *manager)
{
	return new c_physlib_wrapper_agent(wrapped_body, other_body, input, manager);
}

// @retail 0x2e6740
void c_physlib_wrapper_agent::update_filter(
	s_physlib_child_query_body const *wrapped_body, void const *other_body, void const *input)
{
	s_physlib_child_query_body child(wrapped_body, wrapped_body->placement,
		(s_physlib_child_shape_wrapper const *)wrapped_body->shape);
	agent->update_filter(&child, other_body, input);
}

// Test the first body for overlap with the child of the second body.
// The collector swaps each overlapping pair back before passing it to the caller.
// @retail 0x2e6780
void __cdecl physlib_wrapped_child_query_penetrations_swapped(
	s_physlib_child_query_body const *other_body, s_physlib_child_query_body const *wrapped_body,
	s_physlib_dispatch *const *input, c_physlib_collision_body_pair_collector *collector)
{
	c_physlib_flip_body_pair_collector flipped(collector);
	physlib_wrapped_child_query_penetrations(wrapped_body, other_body, input, &flipped);
}

// Find the closest points between the first body and the child of the second body.
// The collector moves each point to the opposite surface and reverses its normal.
// @retail 0x2e67e0
void __cdecl physlib_wrapped_child_query_closest_points_swapped(
	s_physlib_child_query_body const *other_body, s_physlib_child_query_body const *wrapped_body,
	s_physlib_dispatch *const *input, c_physlib_collision_point_collector *collector)
{
	c_physlib_flip_point_collector flipped(collector);
	physlib_wrapped_child_query_closest_points(wrapped_body, other_body, input, &flipped);
}

// @retail 0x2e6840
void c_physlib_wrapper_agent_swapped::get_penetrations(
	s_physlib_child_query_body const *other_body, void const *wrapped_body, void const *input, void *collector)
{
	c_physlib_flip_body_pair_collector flipped((c_physlib_collision_body_pair_collector *)collector);
	s_physlib_child_query_body const *side = (s_physlib_child_query_body const *)wrapped_body;
	s_physlib_child_query_body child(side, side->placement, (s_physlib_child_shape_wrapper const *)side->shape);
	agent->get_penetrations(&child, other_body, input, &flipped);
}

// @retail 0x2e68c0
void c_physlib_wrapper_agent_swapped::get_closest_points(
	s_physlib_child_query_body const *other_body, void const *wrapped_body, void const *input, void *collector)
{
	c_physlib_flip_point_collector flipped((c_physlib_collision_point_collector *)collector);
	s_physlib_child_query_body const *side = (s_physlib_child_query_body const *)wrapped_body;
	s_physlib_child_query_body child(side, side->placement, (s_physlib_child_shape_wrapper const *)side->shape);
	agent->get_closest_points(&child, other_body, input, &flipped);
}

// Append the child's contacts in the caller's body order.
// The output may already contain contacts. Reverse the normals only for points added by this child.
// @retail 0x2e6950
void c_physlib_wrapper_agent_swapped::process_collision(
	s_physlib_child_query_body const *other_body, void const *wrapped_body, void const *input, void *contact_output)
{
	s_physlib_collision_output *output = (s_physlib_collision_output *)contact_output;
	long i = output->points->count;
	s_physlib_child_query_body const *side = (s_physlib_child_query_body const *)wrapped_body;
	s_physlib_child_query_body child(side, side->placement, (s_physlib_child_shape_wrapper const *)side->shape);
	agent->process_collision(&child, other_body, input, contact_output);
	for (; i < output->points->count; ++i)
	{
		output->points->data[i].normal = _mm_xor_ps(output->points->data[i].normal, *(const __m128 *)g_physlib_vector_sign_mask);
	}
}

// @retail 0x2e69e0
void c_physlib_wrapper_agent_swapped::update_filter(
	s_physlib_child_query_body const *other_body, void const *wrapped_body, void const *input)
{
	s_physlib_child_query_body const *side = (s_physlib_child_query_body const *)wrapped_body;
	s_physlib_child_query_body child(side, side->placement, (s_physlib_child_shape_wrapper const *)side->shape);
	agent->update_filter(&child, other_body, input);
}

void c_physlib_wrapper_agent_swapped::is_swapped(bool *result)
{
	*result = true;
}

// Sweep the first body against the child of the second body.
// Swapping the bodies reverses the cast path. Both the hit collector and the optional collector
// for contacts at the start use the original path to convert hit positions back.
// @retail 0x2e6a20
void __cdecl physlib_wrapped_child_query_linear_cast_swapped(
	s_physlib_child_query_body const *other_body, s_physlib_child_query_body const *wrapped_body,
	s_physlib_linear_cast_query const *input, c_physlib_collision_point_collector *collector,
	c_physlib_collision_point_collector *start_collector)
{
	s_physlib_linear_cast_query flipped_input;
	flipped_input.header = input->header;
	flipped_input.minimum_approach = input->minimum_approach;
	flipped_input.extra_tolerance = input->extra_tolerance;
	flipped_input.displacement = _mm_xor_ps(input->displacement, *(const __m128 *)g_physlib_vector_sign_mask);
	c_physlib_flip_cast_collector flipped(input->displacement, collector);
	if (start_collector)
	{
		c_physlib_flip_cast_collector flipped_start(input->displacement, start_collector);
		physlib_wrapped_child_query_linear_cast(wrapped_body, other_body,
			&flipped_input.header.dispatcher, &flipped, &flipped_start);
	}
	else
	{
		physlib_wrapped_child_query_linear_cast(wrapped_body, other_body,
			&flipped_input.header.dispatcher, &flipped, 0);
	}
}

// Use the existing child agent to sweep the other body against the wrapped child.
// The wrapper comes second, so the child agent casts along the reversed path.
// The collectors use the original path to return hits in the caller's frame.
// @retail 0x2e6b20
void c_physlib_wrapper_agent_swapped::linear_cast(
	s_physlib_child_query_body const *other_body, void const *wrapped_body, void const *input, void *collector,
	void *start_collector)
{
	s_physlib_linear_cast_query const *cast_input = (s_physlib_linear_cast_query const *)input;
	s_physlib_linear_cast_query flipped_input;
	flipped_input.header = cast_input->header;
	flipped_input.minimum_approach = cast_input->minimum_approach;
	flipped_input.extra_tolerance = cast_input->extra_tolerance;
	flipped_input.displacement = _mm_xor_ps(cast_input->displacement, *(const __m128 *)g_physlib_vector_sign_mask);
	c_physlib_flip_cast_collector flipped(cast_input->displacement, (c_physlib_collision_point_collector *)collector);
	s_physlib_child_query_body const *side = (s_physlib_child_query_body const *)wrapped_body;
	if (start_collector)
	{
		c_physlib_flip_cast_collector flipped_start(cast_input->displacement, (c_physlib_collision_point_collector *)start_collector);
		s_physlib_child_query_body child(side, side->placement, (s_physlib_child_shape_wrapper const *)side->shape);
		agent->linear_cast(&child, other_body, &flipped_input, &flipped, &flipped_start);
	}
	else
	{
		s_physlib_child_query_body child(side, side->placement, (s_physlib_child_shape_wrapper const *)side->shape);
		agent->linear_cast(&child, other_body, &flipped_input, &flipped, 0);
	}
}

// @retail 0x2e6c60
c_physlib_wrapper_agent *__cdecl physlib_wrapped_child_agent_create_swapped(
	s_physlib_child_query_body const *other_body, s_physlib_child_query_body const *wrapped_body,
	s_physlib_dispatch *const *input, void *manager)
{
	return new c_physlib_wrapper_agent_swapped(other_body, wrapped_body, input, manager);
}

// Registers the wrapper (type 0x14) on either side. The wildcard -1 covers types 1 through 31.
// When the other shape is convex or a sphere, a later registration puts a welder in place of these handlers.
// A welder is an agent for a wrapped tree of many shapes. It discards the edge and vertex contacts that
// contacts on neighboring shapes hide.
// @retail 0x2e6cd0
void __cdecl physlib_wrapped_child_agent_register(s_physlib_collision_dispatcher *table)
{
	s_physlib_agent_callbacks handlers;
	handlers.handler[_physlib_agent_handler_create] =
		(s_physlib_agent_callback)physlib_wrapped_child_agent_create_swapped;
	handlers.handler[_physlib_agent_handler_penetrations] = (s_physlib_agent_callback)physlib_wrapped_child_query_penetrations_swapped;
	handlers.handler[_physlib_agent_handler_closest_points] = (s_physlib_agent_callback)physlib_wrapped_child_query_closest_points_swapped;
	handlers.handler[_physlib_agent_handler_linear_cast] = (s_physlib_agent_callback)physlib_wrapped_child_query_linear_cast_swapped;
	table->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_all, _physlib_shape_type_child_wrapper);
	handlers.handler[_physlib_agent_handler_create] = (s_physlib_agent_callback)physlib_wrapped_child_agent_create;
	handlers.handler[_physlib_agent_handler_penetrations] = (s_physlib_agent_callback)physlib_wrapped_child_query_penetrations;
	handlers.handler[_physlib_agent_handler_closest_points] = (s_physlib_agent_callback)physlib_wrapped_child_query_closest_points;
	handlers.handler[_physlib_agent_handler_linear_cast] =
		(s_physlib_agent_callback)physlib_wrapped_child_query_linear_cast;
	table->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_child_wrapper, _physlib_shape_type_all);
}
