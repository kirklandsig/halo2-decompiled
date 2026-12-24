// @flags /O2 /GL- /GX
// Havok (third-party physics library): the agent for a shape inside a
// bounding volume. The bounding volume is queried first; only while it is
// found overlapping is the shape inside queried, its agent made when first
// needed and dropped when the volume stops overlapping. The kind used with
// the two bodies the other way round turns what it finds back.
// Child-agent lifetime follows the bounding query: create on entry, reuse
// while overlapping, and release when the bounding query stops reporting hits.
#include "havok_bounding_volume_agents.h"

// These query bodies establish the parent before taking its placement.
// Keep this construction local: other wrapped-body callers use the opposite order.
struct s_havok_bounding_volume_child_side : s_havok_child_query_body
{
	s_havok_bounding_volume_child_side(s_havok_child_query_body const *p, void const *where, s_havok_child_shape_wrapper const *wrapper)
	{
		parent = p;
		placement = where;
		void const *inner = wrapper->child;
		key = parent->key;
		shape = inner;
	}

	void set_shape(void const *inner)
	{
		key = parent->key;
		shape = inner;
	}
};

static __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4] = {0x80000000, 0x80000000, 0x80000000, 0x80000000};

// The entry mark materializes its space predicate before the timer helper.
struct s_havok_timer_room_test
{
 bool value;
 s_havok_timer_room_test(bool available) : value(available) {}
};
static __forceinline void havok_bounding_volume_mark_time(char const *label)
{
 if (s_havok_timer_room_test(g_havok_timing_buffer_cursor < g_havok_timing_buffer_limit).value)
  havok_timer_append_unchecked(label);
}

// @retail 0x2e6d40
void c_havok_bounding_volume_agent::cleanup()
{
	bounding_agent->slot_5();
	if (child_agent)
	{
		child_agent->slot_5();
		child_agent = 0;
	}
	delete this;
}

// @retail 0x2e6d70
c_havok_bounding_volume_agent::c_havok_bounding_volume_agent(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *manager) : c_havok_agent_base(manager)
{
	s_havok_bounding_volume_child_side child(a, a->placement, (s_havok_child_shape_wrapper const *)a->shape);
	s_havok_dispatch *table = *input;
	long first = ((c_havok_transform_type_view *)child.shape)->type();
	long second = ((c_havok_transform_type_view *)b->shape)->type();
	havok_create_handler_proc handler = table->create[first][second];
	bounding_agent = handler(&child, b, input, manager);
	child_agent = 0;
}

// Creates the agent for a shape inside a bounding volume against another shape.
// @retail 0x2e6e30
c_havok_bounding_volume_agent *__cdecl havok_bounding_volume_agent_create(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *manager)
{
	return new c_havok_bounding_volume_agent(a, b, input, manager);
}

// @retail 0x2e6e90
void c_havok_bounding_volume_agent::process_collision(s_havok_child_query_body const *a, void const *b, void const *input, void *collector)
{
	havok_bounding_volume_mark_time("LthkBvAgent");
	s_havok_bounding_volume_shape const *shape = (s_havok_bounding_volume_shape const *)a->shape;
	s_havok_bounding_volume_child_side child(a, a->placement, (s_havok_child_shape_wrapper const *)shape);
	c_havok_flag_body_pair_collector overlap;
	bounding_agent->slot_1(&child, b, input, &overlap);
	if (overlap.early_out)
	{
		havok_timer_try_append("Stchild");
		child.set_shape(shape->child);
		if (!child_agent)
		{
			void *manager = contact_manager;
			s_havok_dispatch *table = *(s_havok_dispatch *const *)input;
			long first = ((c_havok_transform_type_view *)child.shape)->type();
			long second = ((c_havok_transform_type_view *)((s_havok_child_query_body const *)b)->shape)->type();
			havok_create_handler_proc handler = table->create[first][second];
			child_agent = handler(&child, (s_havok_child_query_body const *)b, (s_havok_dispatch *const *)input, manager);
		}
		child_agent->slot_4(&child, b, input, collector);
	}
	else if (child_agent)
	{
		child_agent->slot_5();
		child_agent = 0;
	}
	havok_timer_try_append("lt");
}

// @retail 0x2e7030
void c_havok_bounding_volume_agent::linear_cast(s_havok_child_query_body const *a, void const *b, void const *input, void *collector, void *start_collector)
{
	havok_bounding_volume_mark_time("LthkBvAgent");
	s_havok_bounding_volume_shape const *shape = (s_havok_bounding_volume_shape const *)a->shape;
	s_havok_bounding_volume_child_side child(a, a->placement, (s_havok_child_shape_wrapper const *)shape);
	c_havok_closest_point_collector closest;
	bounding_agent->slot_3(&child, b, input, &closest, &closest);
	if (closest.has_hit)
	{
		havok_timer_try_append("Stchild");
		child.set_shape(shape->child);
		if (!child_agent)
		{
			void *manager = contact_manager;
			s_havok_dispatch *table = *(s_havok_dispatch *const *)input;
			long first = ((c_havok_transform_type_view *)child.shape)->type();
			long second = ((c_havok_transform_type_view *)((s_havok_child_query_body const *)b)->shape)->type();
			havok_create_handler_proc handler = table->create[first][second];
			child_agent = handler(&child, (s_havok_child_query_body const *)b, (s_havok_dispatch *const *)input, manager);
		}
		child_agent->slot_3(&child, b, input, collector, start_collector);
	}
	else if (child_agent)
	{
		child_agent->slot_5();
		child_agent = 0;
	}
	havok_timer_try_append("lt");
}

// Casts the bounding volume along the path and, if it hits, casts the shape inside it.
// @retail 0x2e71f0
void __cdecl havok_bounding_volume_query_linear_cast(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *collector, void *start_collector)
{
	havok_bounding_volume_mark_time("LthkBvAgent");
	s_havok_bounding_volume_shape const *shape = (s_havok_bounding_volume_shape const *)a->shape;
	s_havok_bounding_volume_child_side child(a, a->placement, (s_havok_child_shape_wrapper const *)shape);
	long first = ((c_havok_transform_type_view *)child.shape)->type();
	long second = ((c_havok_transform_type_view *)b->shape)->type();
	havok_cast_handler_proc handler = (*input)->linear_cast[first][second];
	c_havok_closest_point_collector closest;
	handler(&child, b, input, &closest, &closest);
	if (closest.has_hit)
	{
		havok_timer_try_append("Stchild");
		child.set_shape(shape->child);
		long inner = ((c_havok_transform_type_view *)child.shape)->type();
		(*input)->linear_cast[inner][second](&child, b, input, collector, start_collector);
	}
	havok_timer_try_append("lt");
}

// @retail 0x2e7370
void c_havok_bounding_volume_agent::get_closest_points(s_havok_child_query_body const *a, void const *b, void const *input, void *collector)
{
	havok_bounding_volume_mark_time("LthkBvAgent");
	{
		s_havok_bounding_volume_shape const *shape = (s_havok_bounding_volume_shape const *)a->shape;
		s_havok_bounding_volume_child_side child(a, a->placement, (s_havok_child_shape_wrapper const *)shape);
		c_havok_flag_body_pair_collector overlap;
		bounding_agent->slot_1(&child, b, input, &overlap);
		if (overlap.early_out)
		{
			havok_timer_try_append("Stchild");
			child.set_shape(shape->child);
			if (!child_agent)
			{
				void *manager = contact_manager;
				s_havok_dispatch *table = *(s_havok_dispatch *const *)input;
				long first = ((c_havok_transform_type_view *)child.shape)->type();
				long second = ((c_havok_transform_type_view *)((s_havok_child_query_body const *)b)->shape)->type();
				havok_create_handler_proc handler = table->create[first][second];
				child_agent = handler(&child, (s_havok_child_query_body const *)b, (s_havok_dispatch *const *)input, manager);
			}
			child_agent->slot_2(&child, b, input, collector);
		}
		else if (child_agent)
		{
			child_agent->slot_5();
			child_agent = 0;
		}
		havok_timer_try_append("lt");
	}
}

// Finds closest points to the shape inside if its bounding volume overlaps the other shape.
// @retail 0x2e7510
void __cdecl havok_bounding_volume_query_closest_points(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *collector)
{
	havok_bounding_volume_mark_time("LthkBvAgent");
	{
		s_havok_bounding_volume_shape const *shape = (s_havok_bounding_volume_shape const *)a->shape;
		s_havok_bounding_volume_child_side child(a, a->placement, (s_havok_child_shape_wrapper const *)shape);
		long first = ((c_havok_transform_type_view *)child.shape)->type();
		long second = ((c_havok_transform_type_view *)b->shape)->type();
		havok_query_handler_proc handler = (*input)->penetration[first][second];
		c_havok_flag_body_pair_collector overlap;
		handler(&child, b, input, &overlap);
		if (overlap.early_out)
		{
			havok_timer_try_append("Stchild");
			child.set_shape(shape->child);
			long inner = ((c_havok_transform_type_view *)child.shape)->type();
			(*input)->closest[inner][second](&child, b, input, collector);
		}
		havok_timer_try_append("lt");
	}
}

// @retail 0x2e7670
void c_havok_bounding_volume_agent::get_penetrations(s_havok_child_query_body const *a, void const *b, void const *input, void *collector)
{
	havok_timer_try_append("TthkBvAgent");
	s_havok_child_query_body child(a, a->placement, (s_havok_child_shape_wrapper const *)a->shape);
	bounding_agent->slot_1(&child, b, input, collector);
	havok_timer_try_append("Et");
}

// Tests the bounding volume alone for overlap with the other shape.
// @retail 0x2e7710
void __cdecl havok_bounding_volume_query_penetrations(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *collector)
{
	havok_timer_try_append("TthkBvAgent");
	s_havok_bounding_volume_child_side child(a, a->placement, (s_havok_child_shape_wrapper const *)a->shape);
	long first = ((c_havok_transform_type_view *)child.shape)->type();
	long second = ((c_havok_transform_type_view *)b->shape)->type();
	(*input)->penetration[first][second](&child, b, input, collector);
	havok_timer_try_append("Et");
}

// @retail 0x2e77d0
void c_havok_bounding_volume_agent::update_filter(s_havok_child_query_body const *a, void const *b, void const *input)
{
	s_havok_bounding_volume_shape const *shape = (s_havok_bounding_volume_shape const *)a->shape;
	s_havok_child_query_body child(a, a->placement, (s_havok_child_shape_wrapper const *)shape);
	bounding_agent->slot_7(&child, b, input);
	if (child_agent)
	{
		long key = child.parent->key;
		void const *inner = shape->child;
		child.key = key;
		child.shape = inner;
		child_agent->slot_7(&child, b, input);
	}
}

void c_havok_bounding_volume_agent::is_symmetric(bool *result)
{
	*result = false;
}

// Tests for overlap with a shape inside a bounding volume as the second shape and restores the pair order.
// @retail 0x2e7850
void __cdecl havok_bounding_volume_query_penetrations_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, c_havok_collision_body_pair_collector *collector)
{
	c_havok_flip_body_pair_collector flipped(collector);
	havok_bounding_volume_query_penetrations(b, a, input, &flipped);
}

// Finds closest points with a shape inside a bounding volume as the second shape and turns the results back.
// @retail 0x2e78b0
void __cdecl havok_bounding_volume_query_closest_points_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, c_havok_collision_point_collector *collector)
{
	c_havok_flip_point_collector flipped(collector);
	havok_bounding_volume_query_closest_points(b, a, input, &flipped);
}

// @retail 0x2e7910
void c_havok_symmetric_bounding_volume_agent::get_penetrations(s_havok_child_query_body const *a, void const *b, void const *input, void *collector)
{
	c_havok_flip_body_pair_collector flipped((c_havok_collision_body_pair_collector *)collector);
	c_havok_bounding_volume_agent::get_penetrations((s_havok_child_query_body const *)b, a, input, &flipped);
}

// @retail 0x2e7970
void c_havok_symmetric_bounding_volume_agent::get_closest_points(s_havok_child_query_body const *a, void const *b, void const *input, void *collector)
{
	c_havok_flip_point_collector flipped((c_havok_collision_point_collector *)collector);
	c_havok_bounding_volume_agent::get_closest_points((s_havok_child_query_body const *)b, a, input, &flipped);
}

// @retail 0x2e79d0
void c_havok_symmetric_bounding_volume_agent::process_collision(s_havok_child_query_body const *a, void const *b, void const *input, void *collector)
{
	s_havok_collision_output *output = (s_havok_collision_output *)collector;
	long i = output->points->count;
	c_havok_bounding_volume_agent::process_collision((s_havok_child_query_body const *)b, a, input, collector);
	for (; i < output->points->count; ++i)
	{
		__m128 &normal = output->points->data[i].normal;
		normal = _mm_xor_ps(normal, *(const __m128 *)g_havok_vector_sign_mask);
	}
}

// @retail 0x2e7a30
void c_havok_symmetric_bounding_volume_agent::update_filter(s_havok_child_query_body const *a, void const *b, void const *input)
{
	c_havok_bounding_volume_agent::update_filter((s_havok_child_query_body const *)b, a, input);
}

void c_havok_symmetric_bounding_volume_agent::is_symmetric(bool *result)
{
	*result = true;
}

// Casts with a shape inside a bounding volume as the second shape, reversing the path and turning hits back.
// @retail 0x2e7ab0
void __cdecl havok_bounding_volume_query_linear_cast_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_linear_cast_query const *input, c_havok_collision_point_collector *collector, c_havok_collision_point_collector *start_collector)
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
		havok_bounding_volume_query_linear_cast(b, a, &flipped_input.collision.dispatcher, &flipped, &flipped_start);
	}
	else
	{
		havok_bounding_volume_query_linear_cast(b, a, &flipped_input.collision.dispatcher, &flipped, 0);
	}
}

// @retail 0x2e7bb0
void c_havok_symmetric_bounding_volume_agent::linear_cast(s_havok_child_query_body const *a, void const *b, void const *input, void *collector, void *start_collector)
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
		c_havok_bounding_volume_agent::linear_cast((s_havok_child_query_body const *)b, a, &flipped_input, &flipped, &flipped_start);
	}
	else
	{
		c_havok_bounding_volume_agent::linear_cast((s_havok_child_query_body const *)b, a, &flipped_input, &flipped, 0);
	}
}

// Creates the agent for a shape pair with a shape inside a bounding volume as the second shape.
// @retail 0x2e7ca0
c_havok_bounding_volume_agent *__cdecl havok_bounding_volume_agent_create_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *manager)
{
	return new c_havok_symmetric_bounding_volume_agent(a, b, input, manager);
}
