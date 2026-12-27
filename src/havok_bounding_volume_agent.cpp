// @flags /O2 /GL- /GX
// Havok (third-party physics library): collision between a shape inside a bounding volume and another shape.
// Penetration queries test only the bounding volume. Collision steps, closest-point queries and casts
// test the shape inside only if the volume is hit.
// There are two ways in. c_havok_bounding_volume_agent serves a pair of bodies that stays together.
// Start with process_collision for contacts. Collision steps, closest-point queries and casts create
// the inner agent as needed and release it when the bounding volume misses.
// Penetration queries leave the inner agent alone.
// The havok_bounding_volume_query functions answer a single query without an agent and call the dispatcher's
// handlers for the two shape types directly. The swapped forms take the bounded shape as the second body.
// The dispatcher chooses the handler for each pair of shape types.
// A collector receives hits as they are found. A cast tests for hits along a path.
// The factory takes the address of dispatcher, the first field of the full query input.
// havok_timer_marks.h explains the timer labels.
#include "havok_bounding_volume_agents.h"
#include "sphere_box_contact.h"

// This temporary body represents the bounding volume first. set_shape switches it to the inner shape
// while keeping the parent's key and placement. The parent is set before the placement to match the original's code.
// get_penetrations and update_filter use the shared child body constructor instead.
// Its wrapper reads the same outer shape pointer under the name child.
struct s_havok_bounding_volume_child_side : s_havok_child_query_body
{
	s_havok_bounding_volume_child_side(s_havok_child_query_body const *parent_body, void const *body_placement, s_havok_bounding_volume_shape const *wrapper)
	{
		parent = parent_body;
		placement = body_placement;
		void const *bounding_volume = wrapper->bounding_volume;
		key = parent->key;
		shape = bounding_volume;
	}

	void set_shape(void const *inner)
	{
		key = parent->key;
		shape = inner;
	}
};

static __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4] =
{
	k_havok_float_sign_mask, k_havok_float_sign_mask,
	k_havok_float_sign_mask, k_havok_float_sign_mask
};

// Holds the result of the timing buffer space check. Written this way to match the original's code.
struct s_havok_timer_room_test
{
	bool value;
	s_havok_timer_room_test(bool available) : value(available) {}
};

// Records the start of a timed query if the buffer has room.
// This does the same work as havok_timer_try_append.
static __forceinline void havok_bounding_volume_mark_time(char const *label)
{
	if (s_havok_timer_room_test(g_havok_timing_buffer_cursor < g_havok_timing_buffer_limit).value)
	{
		havok_timer_append_unchecked(label);
	}
}

// Cleans up the agent for the bounding volume and any agent for the shape inside, then deletes itself.
// The child agents' slots are 1 for penetrations, 2 for closest points, 3 for the linear cast, 4 for the
// collision step, 5 for cleanup and 7 for the filter update.
// @retail 0x2e6d40
void c_havok_bounding_volume_agent::cleanup()
{
	bounding_agent->cleanup();
	if (child_agent)
	{
		child_agent->cleanup();
		child_agent = 0;
	}
	delete this;
}

// Makes the child agent for the bounding volume only. The one for the shape inside waits until it is needed.
// @retail 0x2e6d70
c_havok_bounding_volume_agent::c_havok_bounding_volume_agent(s_havok_child_query_body const *bounded_body, s_havok_child_query_body const *other_body, s_havok_dispatch *const *input, void *manager) : c_havok_agent_base(manager)
{
	s_havok_bounding_volume_child_side child(bounded_body, bounded_body->placement, (s_havok_bounding_volume_shape const *)bounded_body->shape);
	s_havok_dispatch *table = *input;
	long bounding_type = ((c_havok_transform_type_view *)child.shape)->type();
	long other_type = ((c_havok_transform_type_view *)other_body->shape)->type();
	havok_create_handler_proc handler = table->create[bounding_type][other_type];
	bounding_agent = handler(&child, other_body, input, manager);
	child_agent = 0;
}

// Creates a collision agent for a pair whose first shape has a bounding volume.
// @retail 0x2e6e30
c_havok_bounding_volume_agent *__cdecl havok_bounding_volume_agent_create(s_havok_child_query_body const *bounded_body, s_havok_child_query_body const *other_body, s_havok_dispatch *const *input, void *manager)
{
	return new c_havok_bounding_volume_agent(bounded_body, other_body, input, manager);
}

// Adds contacts of the shape inside only while its bounding volume overlaps the other shape.
// The first overlapping pair sets early_out. Only the inner agent writes contacts to the caller's output.
// @retail 0x2e6e90
void c_havok_bounding_volume_agent::process_collision(s_havok_child_query_body const *bounded_body, void const *other_body, void const *input, void *collision_output)
{
	havok_bounding_volume_mark_time("LthkBvAgent");
	s_havok_bounding_volume_shape const *shape = (s_havok_bounding_volume_shape const *)bounded_body->shape;
	s_havok_bounding_volume_child_side child(bounded_body, bounded_body->placement, shape);
	c_havok_flag_body_pair_collector overlap;
	bounding_agent->get_penetrations(&child, other_body, input, &overlap);
	if (overlap.early_out)
	{
		havok_timer_try_append("Stchild");
		child.set_shape(shape->inner_shape);
		if (!child_agent)
		{
			void *manager = contact_manager;
			s_havok_dispatch *table = ((s_havok_collision_input const *)input)->dispatcher;
			long child_type = ((c_havok_transform_type_view *)child.shape)->type();
			long other_type = ((c_havok_transform_type_view *)((s_havok_child_query_body const *)other_body)->shape)->type();
			havok_create_handler_proc handler = table->create[child_type][other_type];
			child_agent = handler(&child, (s_havok_child_query_body const *)other_body,
				&((s_havok_collision_input const *)input)->dispatcher, manager);
		}
		child_agent->process_collision(&child, other_body, input, collision_output);
	}
	else if (child_agent)
	{
		child_agent->cleanup();
		child_agent = 0;
	}
	havok_timer_try_append("lt");
}

// Casts the inner shape only if the bounding volume hits the other shape at the start or along the path.
// One collector takes both kinds of hit from the bounding volume. Only the inner cast reports to the caller.
// @retail 0x2e7030
void c_havok_bounding_volume_agent::linear_cast(s_havok_child_query_body const *bounded_body, void const *other_body, void const *input, void *collector, void *start_collector)
{
	havok_bounding_volume_mark_time("LthkBvAgent");
	s_havok_bounding_volume_shape const *shape = (s_havok_bounding_volume_shape const *)bounded_body->shape;
	s_havok_bounding_volume_child_side child(bounded_body, bounded_body->placement, shape);
	c_havok_closest_point_collector closest;
	bounding_agent->linear_cast(&child, other_body, input, &closest, &closest);
	if (closest.has_hit)
	{
		havok_timer_try_append("Stchild");
		child.set_shape(shape->inner_shape);
		if (!child_agent)
		{
			void *manager = contact_manager;
			s_havok_dispatch *table = ((s_havok_linear_cast_query const *)input)->header.dispatcher;
			long child_type = ((c_havok_transform_type_view *)child.shape)->type();
			long other_type = ((c_havok_transform_type_view *)((s_havok_child_query_body const *)other_body)->shape)->type();
			havok_create_handler_proc handler = table->create[child_type][other_type];
			child_agent = handler(&child, (s_havok_child_query_body const *)other_body,
				&((s_havok_linear_cast_query const *)input)->header.dispatcher, manager);
		}
		child_agent->linear_cast(&child, other_body, input, collector, start_collector);
	}
	else if (child_agent)
	{
		child_agent->cleanup();
		child_agent = 0;
	}
	havok_timer_try_append("lt");
}

// Casts the inner shape only if the bounding volume hits the other shape at the start or along the path.
// The pair has no agent, so the dispatcher supplies both cast handlers.
// @retail 0x2e71f0
void __cdecl havok_bounding_volume_query_linear_cast(s_havok_child_query_body const *bounded_body, s_havok_child_query_body const *other_body, s_havok_dispatch *const *input, void *collector, void *start_collector)
{
	havok_bounding_volume_mark_time("LthkBvAgent");
	s_havok_bounding_volume_shape const *shape = (s_havok_bounding_volume_shape const *)bounded_body->shape;
	s_havok_bounding_volume_child_side child(bounded_body, bounded_body->placement, shape);
	long bounding_type = ((c_havok_transform_type_view *)child.shape)->type();
	long other_type = ((c_havok_transform_type_view *)other_body->shape)->type();
	havok_cast_handler_proc handler = (*input)->linear_cast[bounding_type][other_type];
	c_havok_closest_point_collector closest;
	handler(&child, other_body, input, &closest, &closest);
	if (closest.has_hit)
	{
		havok_timer_try_append("Stchild");
		child.set_shape(shape->inner_shape);
		long child_type = ((c_havok_transform_type_view *)child.shape)->type();
		(*input)->linear_cast[child_type][other_type](&child, other_body, input, collector, start_collector);
	}
	havok_timer_try_append("lt");
}

// Finds the closest points of the shape inside, but only while its bounding volume overlaps the other shape.
// @retail 0x2e7370
void c_havok_bounding_volume_agent::get_closest_points(s_havok_child_query_body const *bounded_body, void const *other_body, void const *input, void *collector)
{
	havok_bounding_volume_mark_time("LthkBvAgent");
	{
		s_havok_bounding_volume_shape const *shape = (s_havok_bounding_volume_shape const *)bounded_body->shape;
		s_havok_bounding_volume_child_side child(bounded_body, bounded_body->placement, shape);
		c_havok_flag_body_pair_collector overlap;
		bounding_agent->get_penetrations(&child, other_body, input, &overlap);
		if (overlap.early_out)
		{
			havok_timer_try_append("Stchild");
			child.set_shape(shape->inner_shape);
			if (!child_agent)
			{
				void *manager = contact_manager;
				s_havok_dispatch *table = ((s_havok_collision_input const *)input)->dispatcher;
				long child_type = ((c_havok_transform_type_view *)child.shape)->type();
				long other_type = ((c_havok_transform_type_view *)((s_havok_child_query_body const *)other_body)->shape)->type();
				havok_create_handler_proc handler = table->create[child_type][other_type];
				child_agent = handler(&child, (s_havok_child_query_body const *)other_body,
					&((s_havok_collision_input const *)input)->dispatcher, manager);
			}
			child_agent->get_closest_points(&child, other_body, input, collector);
		}
		else if (child_agent)
		{
			child_agent->cleanup();
			child_agent = 0;
		}
		havok_timer_try_append("lt");
	}
}

// Finds the closest points between the inner shape and the other body only if the bounding volume
// overlaps that body. The pair has no agent, so the dispatcher supplies both handlers.
// @retail 0x2e7510
void __cdecl havok_bounding_volume_query_closest_points(s_havok_child_query_body const *bounded_body, s_havok_child_query_body const *other_body, s_havok_dispatch *const *input, void *collector)
{
	havok_bounding_volume_mark_time("LthkBvAgent");
	{
		s_havok_bounding_volume_shape const *shape = (s_havok_bounding_volume_shape const *)bounded_body->shape;
		s_havok_bounding_volume_child_side child(bounded_body, bounded_body->placement, shape);
		long bounding_type = ((c_havok_transform_type_view *)child.shape)->type();
		long other_type = ((c_havok_transform_type_view *)other_body->shape)->type();
		havok_query_handler_proc handler = (*input)->penetration[bounding_type][other_type];
		c_havok_flag_body_pair_collector overlap;
		handler(&child, other_body, input, &overlap);
		if (overlap.early_out)
		{
			havok_timer_try_append("Stchild");
			child.set_shape(shape->inner_shape);
			long child_type = ((c_havok_transform_type_view *)child.shape)->type();
			(*input)->closest[child_type][other_type](&child, other_body, input, collector);
		}
		havok_timer_try_append("lt");
	}
}

// Tests the bounding volume alone: a hit does not mean that the shape inside is touched.
// @retail 0x2e7670
void c_havok_bounding_volume_agent::get_penetrations(s_havok_child_query_body const *bounded_body, void const *other_body, void const *input, void *collector)
{
	havok_timer_try_append("TthkBvAgent");
	s_havok_child_query_body child(bounded_body, bounded_body->placement, (s_havok_child_shape_wrapper const *)bounded_body->shape);
	bounding_agent->get_penetrations(&child, other_body, input, collector);
	havok_timer_try_append("Et");
}

// Tests the bounding volume alone for overlap with the other body. The pair has no agent.
// A hit does not mean that the other body touches the inner shape.
// @retail 0x2e7710
void __cdecl havok_bounding_volume_query_penetrations(s_havok_child_query_body const *bounded_body, s_havok_child_query_body const *other_body, s_havok_dispatch *const *input, void *collector)
{
	havok_timer_try_append("TthkBvAgent");
	s_havok_bounding_volume_child_side child(bounded_body, bounded_body->placement, (s_havok_bounding_volume_shape const *)bounded_body->shape);
	long bounding_type = ((c_havok_transform_type_view *)child.shape)->type();
	long other_type = ((c_havok_transform_type_view *)other_body->shape)->type();
	(*input)->penetration[bounding_type][other_type](&child, other_body, input, collector);
	havok_timer_try_append("Et");
}

// Updates the collision filter on the outer agent and any existing inner agent.
// @retail 0x2e77d0
void c_havok_bounding_volume_agent::update_filter(s_havok_child_query_body const *bounded_body, void const *other_body, void const *input)
{
	s_havok_bounding_volume_shape const *shape = (s_havok_bounding_volume_shape const *)bounded_body->shape;
	s_havok_child_query_body child(bounded_body, bounded_body->placement, (s_havok_child_shape_wrapper const *)shape);
	// Update both existing agents. A filter change alone never creates the inner agent.
	bounding_agent->update_filter(&child, other_body, input);
	if (child_agent)
	{
		long key = child.parent->key;
		void const *child_shape = shape->inner_shape;
		child.key = key;
		child.shape = child_shape;
		child_agent->update_filter(&child, other_body, input);
	}
}

// Reports that the agent takes the bounded body first.
void c_havok_bounding_volume_agent::is_swapped(bool *result)
{
	*result = false;
}

// Tests only the second body's bounding volume and reports overlaps in the original pair order.
// @retail 0x2e7850
void __cdecl havok_bounding_volume_query_penetrations_swapped(s_havok_child_query_body const *other_body, s_havok_child_query_body const *bounded_body, s_havok_dispatch *const *input, c_havok_collision_body_pair_collector *collector)
{
	c_havok_flip_body_pair_collector flipped(collector);
	havok_bounding_volume_query_penetrations(bounded_body, other_body, input, &flipped);
}

// Finds closest points with a shape inside a bounding volume as the second shape and turns the results back.
// @retail 0x2e78b0
void __cdecl havok_bounding_volume_query_closest_points_swapped(s_havok_child_query_body const *other_body, s_havok_child_query_body const *bounded_body, s_havok_dispatch *const *input, c_havok_collision_point_collector *collector)
{
	c_havok_flip_point_collector flipped(collector);
	havok_bounding_volume_query_closest_points(bounded_body, other_body, input, &flipped);
}

// Tests the second body's bounding volume and reports overlaps in the caller's order.
// @retail 0x2e7910
void c_havok_bounding_volume_agent_swapped::get_penetrations(s_havok_child_query_body const *other_body, void const *bounded_body, void const *input, void *collector)
{
	c_havok_flip_body_pair_collector flipped((c_havok_collision_body_pair_collector *)collector);
	c_havok_bounding_volume_agent::get_penetrations((s_havok_child_query_body const *)bounded_body, other_body, input, &flipped);
}

// Finds closest points with the bounded body second and returns them in the caller's order.
// @retail 0x2e7970
void c_havok_bounding_volume_agent_swapped::get_closest_points(s_havok_child_query_body const *other_body, void const *bounded_body, void const *input, void *collector)
{
	c_havok_flip_point_collector flipped((c_havok_collision_point_collector *)collector);
	c_havok_bounding_volume_agent::get_closest_points((s_havok_child_query_body const *)bounded_body, other_body, input, &flipped);
}

// Processes the collision with the second body's bounded shape first. Reverses the normals
// of the contacts this call adds and leaves all earlier contacts unchanged.
// @retail 0x2e79d0
void c_havok_bounding_volume_agent_swapped::process_collision(s_havok_child_query_body const *other_body, void const *bounded_body, void const *input, void *collision_output)
{
	s_havok_collision_output *output = (s_havok_collision_output *)collision_output;
	long contact_index = output->points->count;
	c_havok_bounding_volume_agent::process_collision((s_havok_child_query_body const *)bounded_body, other_body, input, collision_output);
	for (; contact_index < output->points->count; ++contact_index)
	{
		__m128 &normal = output->points->data[contact_index].normal;
		normal = _mm_xor_ps(normal, *(const __m128 *)g_havok_vector_sign_mask);
	}
}

// Updates the filters for a pair whose bounded body comes second.
// It exchanges the bodies before calling the base agent.
// @retail 0x2e7a30
void c_havok_bounding_volume_agent_swapped::update_filter(s_havok_child_query_body const *other_body, void const *bounded_body, void const *input)
{
	c_havok_bounding_volume_agent::update_filter((s_havok_child_query_body const *)bounded_body, other_body, input);
}

// Reports that the agent takes the bounded body second.
void c_havok_bounding_volume_agent_swapped::is_swapped(bool *result)
{
	*result = true;
}

// Casts against a shape inside a bounding volume by swapping the bodies and reversing the path.
// The flip collectors reverse the normal and shift each point along the original path by the hit fraction,
// or by the signed separation for a starting contact.
// @retail 0x2e7ab0
void __cdecl havok_bounding_volume_query_linear_cast_swapped(s_havok_child_query_body const *other_body, s_havok_child_query_body const *bounded_body, s_havok_linear_cast_query const *input, c_havok_collision_point_collector *collector, c_havok_collision_point_collector *start_collector)
{
	s_havok_linear_cast_query flipped_input;
	flipped_input.header = input->header;
	flipped_input.minimum_approach = input->minimum_approach;
	flipped_input.extra_tolerance = input->extra_tolerance;
	flipped_input.displacement = _mm_xor_ps(input->displacement, *(const __m128 *)g_havok_vector_sign_mask);
	c_havok_flip_cast_collector flipped(input->displacement, collector);
	if (start_collector)
	{
		c_havok_flip_cast_collector flipped_start(input->displacement, start_collector);
		havok_bounding_volume_query_linear_cast(bounded_body, other_body,
			&flipped_input.header.dispatcher, &flipped, &flipped_start);
	}
	else
	{
		havok_bounding_volume_query_linear_cast(bounded_body, other_body, &flipped_input.header.dispatcher, &flipped, 0);
	}
}

// Casts against the second body's bounded shape through the agent. It swaps the bodies and reverses
// the path. The collectors put hits and any starting contacts back in the caller's body order.
// @retail 0x2e7bb0
void c_havok_bounding_volume_agent_swapped::linear_cast(s_havok_child_query_body const *other_body, void const *bounded_body, void const *input, void *collector, void *start_collector)
{
	s_havok_linear_cast_query const *cast_input = (s_havok_linear_cast_query const *)input;
	s_havok_linear_cast_query flipped_input;
	flipped_input.header = cast_input->header;
	flipped_input.minimum_approach = cast_input->minimum_approach;
	flipped_input.extra_tolerance = cast_input->extra_tolerance;
	flipped_input.displacement = _mm_xor_ps(cast_input->displacement, *(const __m128 *)g_havok_vector_sign_mask);
	c_havok_flip_cast_collector flipped(cast_input->displacement, (c_havok_collision_point_collector *)collector);
	if (start_collector)
	{
		c_havok_flip_cast_collector flipped_start(cast_input->displacement, (c_havok_collision_point_collector *)start_collector);
		c_havok_bounding_volume_agent::linear_cast((s_havok_child_query_body const *)bounded_body,
			other_body, &flipped_input, &flipped, &flipped_start);
	}
	else
	{
		c_havok_bounding_volume_agent::linear_cast((s_havok_child_query_body const *)bounded_body,
			other_body, &flipped_input, &flipped, 0);
	}
}

// Creates the agent for a shape pair with a shape inside a bounding volume as the second shape.
// @retail 0x2e7ca0
c_havok_bounding_volume_agent *__cdecl havok_bounding_volume_agent_create_swapped(s_havok_child_query_body const *other_body, s_havok_child_query_body const *bounded_body, s_havok_dispatch *const *input, void *manager)
{
	return new c_havok_bounding_volume_agent_swapped(other_body, bounded_body, input, manager);
}
