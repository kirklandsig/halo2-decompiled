// @flags /O2 /GL- /GX
// Havok (third-party physics library): the agent for a shape that wraps a
// child shape. Each query is passed on to the agent made for the wrapped
// child, with the wrapping side replaced by its child at the same key and
// placement; the kind used with the two bodies the other way round turns what
// it finds back.
// Construction resolves the child pair once; later queries reuse that agent.
#include "havok_wrapper_agents.h"

// Construction establishes the parent before copying its placement. Query
// forwarding below retains the shared body's placement-first construction.
struct s_havok_wrapped_child_side : s_havok_child_query_body
{
	s_havok_wrapped_child_side(s_havok_child_query_body const *p, void const *where, s_havok_child_shape_wrapper const *wrapper)
	{
		parent = p;
		placement = where;
		void const *inner = wrapper->child;
		key = parent->key;
		shape = inner;
	}
};

static __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4] = {0x80000000, 0x80000000, 0x80000000, 0x80000000};

// @retail 0x2e6380 destructor c_havok_collision_point_collector

// @retail 0x2e6390 destructor c_havok_collision_body_pair_collector

// @retail 0x2e7a50 deleting c_havok_flip_body_pair_collector

// @retail 0x2e7a80 deleting c_havok_flip_point_collector

// @retail 0x2e63a0
c_havok_wrapper_agent::c_havok_wrapper_agent(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *manager) : c_havok_agent_base(manager)
{
	s_havok_wrapped_child_side child(a, a->placement, (s_havok_child_shape_wrapper const *)a->shape);
	s_havok_dispatch *table = *input;
	long first = ((c_havok_transform_type_view *)child.shape)->type();
	long second = ((c_havok_transform_type_view *)b->shape)->type();
	havok_create_handler_proc handler = table->create[first][second];
	agent = handler(&child, b, input, manager);
}

// @retail 0x2e6450
void c_havok_wrapper_agent::get_penetrations(s_havok_child_query_body const *a, void const *b, void const *input, void *collector)
{
	s_havok_child_query_body child(a, a->placement, (s_havok_child_shape_wrapper const *)a->shape);
	agent->slot_1(&child, b, input, collector);
}

// Tests a shape that wraps one child for overlap with another shape without a kept agent.
// @retail 0x2e64a0
void __cdecl havok_wrapped_child_query_penetrations(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *collector)
{
	s_havok_child_query_body child;
	child.placement = a->placement;
	child.parent = a;
	void const *shape = ((s_havok_child_shape_wrapper const *)a->shape)->child;
	child.key = a->key;
	child.shape = shape;
	long second = ((c_havok_transform_type_view *)b->shape)->type();
	long first = ((c_havok_transform_type_view *)shape)->type();
	(*input)->penetration[first][second](&child, b, input, collector);
}

// @retail 0x2e6510
void c_havok_wrapper_agent::get_closest_points(s_havok_child_query_body const *a, void const *b, void const *input, void *collector)
{
	s_havok_child_query_body child(a, a->placement, (s_havok_child_shape_wrapper const *)a->shape);
	agent->slot_2(&child, b, input, collector);
}

// Finds closest points between a shape that wraps one child and another shape without a kept agent.
// @retail 0x2e6560
void __cdecl havok_wrapped_child_query_closest_points(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *collector)
{
	s_havok_child_query_body child;
	child.placement = a->placement;
	child.parent = a;
	void const *shape = ((s_havok_child_shape_wrapper const *)a->shape)->child;
	child.key = a->key;
	child.shape = shape;
	long second = ((c_havok_transform_type_view *)b->shape)->type();
	long first = ((c_havok_transform_type_view *)shape)->type();
	(*input)->closest[first][second](&child, b, input, collector);
}

// @retail 0x2e65d0
void c_havok_wrapper_agent::linear_cast(s_havok_child_query_body const *a, void const *b, void const *input, void *collector, void *start_collector)
{
	s_havok_child_query_body child(a, a->placement, (s_havok_child_shape_wrapper const *)a->shape);
	agent->slot_3(&child, b, input, collector, start_collector);
}

// Casts along a path between a shape that wraps one child and another shape without a kept agent.
// @retail 0x2e6620
void __cdecl havok_wrapped_child_query_linear_cast(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *collector, void *start_collector)
{
	s_havok_child_query_body child;
	child.placement = a->placement;
	child.parent = a;
	void const *shape = ((s_havok_child_shape_wrapper const *)a->shape)->child;
	child.key = a->key;
	child.shape = shape;
	long second = ((c_havok_transform_type_view *)b->shape)->type();
	long first = ((c_havok_transform_type_view *)shape)->type();
	(*input)->linear_cast[first][second](&child, b, input, collector, start_collector);
}

// @retail 0x2e6690
void c_havok_wrapper_agent::process_collision(s_havok_child_query_body const *a, void const *b, void const *input, void *collector)
{
	s_havok_child_query_body child(a, a->placement, (s_havok_child_shape_wrapper const *)a->shape);
	agent->slot_4(&child, b, input, collector);
}

void c_havok_wrapper_agent::cleanup()
{
	agent->slot_5();
	delete this;
}

void c_havok_wrapper_agent::is_symmetric(bool *result)
{
	*result = false;
}

// Creates the agent for a shape that wraps one child against another shape.
// @retail 0x2e66e0
c_havok_wrapper_agent *__cdecl havok_wrapped_child_agent_create(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *manager)
{
	return new c_havok_wrapper_agent(a, b, input, manager);
}

// @retail 0x2e6740
void c_havok_wrapper_agent::update_filter(s_havok_child_query_body const *a, void const *b, void const *input)
{
	s_havok_child_query_body child(a, a->placement, (s_havok_child_shape_wrapper const *)a->shape);
	agent->slot_7(&child, b, input);
}

// Tests for overlap with a shape that wraps one child as the second shape and restores the pair order.
// @retail 0x2e6780
void __cdecl havok_wrapped_child_query_penetrations_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, c_havok_collision_body_pair_collector *collector)
{
	c_havok_flip_body_pair_collector flipped(collector);
	havok_wrapped_child_query_penetrations(b, a, input, &flipped);
}

// Finds closest points with a shape that wraps one child as the second shape and turns the results back.
// @retail 0x2e67e0
void __cdecl havok_wrapped_child_query_closest_points_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, c_havok_collision_point_collector *collector)
{
	c_havok_flip_point_collector flipped(collector);
	havok_wrapped_child_query_closest_points(b, a, input, &flipped);
}

// @retail 0x2e6840
void c_havok_symmetric_wrapper_agent::get_penetrations(s_havok_child_query_body const *a, void const *b, void const *input, void *collector)
{
	c_havok_flip_body_pair_collector flipped((c_havok_collision_body_pair_collector *)collector);
	s_havok_child_query_body const *side = (s_havok_child_query_body const *)b;
	s_havok_child_query_body child(side, side->placement, (s_havok_child_shape_wrapper const *)side->shape);
	agent->slot_1(&child, a, input, &flipped);
}

// @retail 0x2e68c0
void c_havok_symmetric_wrapper_agent::get_closest_points(s_havok_child_query_body const *a, void const *b, void const *input, void *collector)
{
	c_havok_flip_point_collector flipped((c_havok_collision_point_collector *)collector);
	s_havok_child_query_body const *side = (s_havok_child_query_body const *)b;
	s_havok_child_query_body child(side, side->placement, (s_havok_child_shape_wrapper const *)side->shape);
	agent->slot_2(&child, a, input, &flipped);
}

// @retail 0x2e6950
void c_havok_symmetric_wrapper_agent::process_collision(s_havok_child_query_body const *a, void const *b, void const *input, void *collector)
{
	s_havok_collision_output *output = (s_havok_collision_output *)collector;
	long i = output->points->count;
	s_havok_child_query_body const *side = (s_havok_child_query_body const *)b;
	s_havok_child_query_body child(side, side->placement, (s_havok_child_shape_wrapper const *)side->shape);
	agent->slot_4(&child, a, input, collector);
	for (; i < output->points->count; ++i)
	{
		output->points->data[i].normal = _mm_xor_ps(output->points->data[i].normal, *(const __m128 *)g_havok_vector_sign_mask);
	}
}

// @retail 0x2e69e0
void c_havok_symmetric_wrapper_agent::update_filter(s_havok_child_query_body const *a, void const *b, void const *input)
{
	s_havok_child_query_body const *side = (s_havok_child_query_body const *)b;
	s_havok_child_query_body child(side, side->placement, (s_havok_child_shape_wrapper const *)side->shape);
	agent->slot_7(&child, a, input);
}

void c_havok_symmetric_wrapper_agent::is_symmetric(bool *result)
{
	*result = true;
}

// Casts with a shape that wraps one child as the second shape, reversing the path and turning hits back.
// @retail 0x2e6a20
void __cdecl havok_wrapped_child_query_linear_cast_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_linear_cast_query const *input, c_havok_collision_point_collector *collector, c_havok_collision_point_collector *start_collector)
{
	s_havok_linear_cast_query flipped_input;
	flipped_input.collision = input->collision;
	flipped_input.minimum_approach = input->minimum_approach;
	flipped_input.path_length = input->path_length;
	flipped_input.path = _mm_xor_ps(input->path, *(const __m128 *)g_havok_vector_sign_mask);
	c_havok_flip_cast_collector flipped(input->path, collector);
	if (start_collector)
	{
		c_havok_flip_cast_collector flipped_start(input->path, start_collector);
		havok_wrapped_child_query_linear_cast(b, a, &flipped_input.collision.dispatcher, &flipped, &flipped_start);
	}
	else
	{
		havok_wrapped_child_query_linear_cast(b, a, &flipped_input.collision.dispatcher, &flipped, 0);
	}
}

// @retail 0x2e6b20
void c_havok_symmetric_wrapper_agent::linear_cast(s_havok_child_query_body const *a, void const *b, void const *input, void *collector, void *start_collector)
{
	s_havok_linear_cast_query const *cast_input = (s_havok_linear_cast_query const *)input;
	s_havok_linear_cast_query flipped_input;
	flipped_input.collision = cast_input->collision;
	flipped_input.minimum_approach = cast_input->minimum_approach;
	flipped_input.path_length = cast_input->path_length;
	flipped_input.path = _mm_xor_ps(cast_input->path, *(const __m128 *)g_havok_vector_sign_mask);
	c_havok_flip_cast_collector flipped(cast_input->path, (c_havok_collision_point_collector *)collector);
	s_havok_child_query_body const *side = (s_havok_child_query_body const *)b;
	if (start_collector)
	{
		c_havok_flip_cast_collector flipped_start(cast_input->path, (c_havok_collision_point_collector *)start_collector);
		s_havok_child_query_body child(side, side->placement, (s_havok_child_shape_wrapper const *)side->shape);
		agent->slot_3(&child, a, &flipped_input, &flipped, &flipped_start);
	}
	else
	{
		s_havok_child_query_body child(side, side->placement, (s_havok_child_shape_wrapper const *)side->shape);
		agent->slot_3(&child, a, &flipped_input, &flipped, 0);
	}
}

// Creates the agent for a shape pair with a shape that wraps one child as the second shape.
// @retail 0x2e6c60
c_havok_wrapper_agent *__cdecl havok_wrapped_child_agent_create_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *manager)
{
	return new c_havok_symmetric_wrapper_agent(a, b, input, manager);
}

// Registers the collision routines for a shape that wraps one child against any shape, both ways round.
// @retail 0x2e6cd0
void __cdecl havok_wrapped_child_agent_register(s_havok_collision_dispatcher *table)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[0] = (s_havok_agent_callback)havok_wrapped_child_agent_create_swapped;
	handlers.handler[1] = (s_havok_agent_callback)havok_wrapped_child_query_penetrations_swapped;
	handlers.handler[2] = (s_havok_agent_callback)havok_wrapped_child_query_closest_points_swapped;
	handlers.handler[3] = (s_havok_agent_callback)havok_wrapped_child_query_linear_cast_swapped;
	table->havok_agent_table_register_pair(&handlers, -1, 0x14);
	handlers.handler[0] = (s_havok_agent_callback)havok_wrapped_child_agent_create;
	handlers.handler[1] = (s_havok_agent_callback)havok_wrapped_child_query_penetrations;
	handlers.handler[2] = (s_havok_agent_callback)havok_wrapped_child_query_closest_points;
	handlers.handler[3] = (s_havok_agent_callback)havok_wrapped_child_query_linear_cast;
	table->havok_agent_table_register_pair(&handlers, 0x14, -1);
}
