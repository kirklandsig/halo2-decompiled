// @flags /O2 /GL-
// Registers the swept pair agent and answers its two contact queries. find_contact searches for a
// contact and process_contacts updates the stored ones. Both first work out how far each shape sweeps.
// The agent tracks contacts for one pair of bodies.
// Above the speed threshold, the agent extends each swept shape by one step of its body's motion.
// An object that a moving platform carries, or carried last tick, does not sweep while that platform
// is in g_object_carrier_list. A shape that does not sweep gets a zero local offset.
#include "physlib_shape_type_names.h"
#include "physlib_agent_table.h"
#include "physlib_convex_pair.h"
#include "physlib_timer_marks.h"
#include "physlib_swept_pair_queries.h"
#include "physlib_swept_pair_create.h"
#include "physlib_dispatcher_convex_test.h"
#include "physlib_convex_pair_queries.h"
#include "physlib_pair_linear_cast.h"
#include "physlib_collision_listeners.h"

// Contact welding calls this test to learn whether the agent of two shape types answers find_contact.
// Registration extends the test to recognize the swept agent as well.
typedef s_physlib_pair_test_result (__cdecl *t_physlib_pair_test_callback)(s_physlib_pair_create_table const *dispatcher, long first, long second);
t_physlib_pair_test_callback g_physlib_convex_pair_test_callback = physlib_dispatcher_uses_convex_agent;

// Returns true if the swept agent or the ordinary convex agent handles this pair of shape types.
// @retail 0x2daec0
s_physlib_pair_test_result __cdecl physlib_shape_kinds_use_convex_pair(s_physlib_pair_create_table const *dispatcher, long first, long second)
{
	if (dispatcher->functions[first][second] == physlib_swept_pair_agent_create)
	{
		return true;
	}
	return physlib_dispatcher_uses_convex_agent(dispatcher, first, second);
}

// Registers the swept shape against convex shapes in either order and against itself.
// The swept agent has its own factory. The three direct queries use the ordinary convex pair handlers.
// The convex pair test also recognizes the swept agent.
// @retail 0x2daf00
void __cdecl physlib_swept_pair_register(s_physlib_collision_dispatcher *table)
{
	// The table stores the factory and all three queries as generic function pointers.
	s_physlib_agent_callbacks handlers;
	handlers.handler[_physlib_agent_handler_create] = (s_physlib_agent_callback)physlib_swept_pair_agent_create;
	handlers.handler[_physlib_agent_handler_penetrations] = (s_physlib_agent_callback)physlib_convex_query_penetrations;
	handlers.handler[_physlib_agent_handler_closest_points] =
		(s_physlib_agent_callback)physlib_convex_query_closest_points;
	handlers.handler[_physlib_agent_handler_linear_cast] = (s_physlib_agent_callback)physlib_pair_linear_cast;
	table->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_convex_sweep, _physlib_shape_type_convex);
	table->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_convex, _physlib_shape_type_convex_sweep);
	table->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_convex_sweep,
		_physlib_shape_type_convex_sweep);
	g_physlib_convex_pair_test_callback = physlib_shape_kinds_use_convex_pair;
}

// The root entity points to a motion state whose rotation precedes its linear velocity.
struct s_physlib_swept_motion_view
{
	char motion_header_through_rotation[0x40];
	__m128 velocity;
};

// This view of c_physlib_entity_view stops at the motion pointer. physlib_entity_can_sweep uses the full entity to
// check whether a listed platform carries the object this tick or carried it last tick.
struct s_physlib_swept_entity_view
{
	char entity_fields_before_motion[0x3c];
	s_physlib_swept_motion_view const *motion;
};

// Only the root of the parent chain supplies the entity whose velocity drives the sweep.
struct s_physlib_root_collidable
{
	s_physlib_convex_query_body body;
	char sweep_link_id_type_and_filter[0x20 - 0x10];
	s_physlib_swept_entity_view *entity;
};

// The input of a simulation step, which adds the step's length to s_physlib_convex_motion_input.
// keep_separation points to the caller's switch that lets a search without a contact save its gap for the next step.
// When the sides that sweep change, the swept agent turns that switch off for one query.
struct s_physlib_swept_pair_input
{
	long dispatcher;
	long filter;
	float tolerance; // World units.
	bool *keep_separation;
	float step_length; // Seconds.
};

// Repeats one scale factor across all four components.
inline __m128 physlib_vector_repeat_number(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_pair_shuffle_splat_x);
}

// Returns the squared speed using only the three spatial components of the velocity.
__forceinline float physlib_sweep_length_squared(__m128 const &v)
{
	__m128 const squares = _mm_mul_ps(v, v);
	float result;
	_mm_store_ss(&result, _mm_add_ss(_mm_shuffle_ps(squares, squares, k_pair_shuffle_splat_z),
		_mm_add_ss(_mm_shuffle_ps(squares, squares, k_pair_shuffle_splat_y), squares)));
	return result;
}

// The inverse rotation expresses world velocity in the local frame of the shape.
// The shuffles group x and y, then z and w. Even and odd lanes give the transposed rows.
struct s_physlib_local_sweep_vector
{
	__m128 value;

	__forceinline void rotate_inverse(c_query_transform const *matrix, __m128 const &direction)
	{
		__m128 c0 = matrix->axes[0];
		__m128 c1 = matrix->axes[1];
		__m128 c2 = matrix->axes[2];
		__m128 t0 = _mm_shuffle_ps(c0, c1, k_pair_shuffle_xy_pair);
		__m128 t2 = _mm_shuffle_ps(c0, c1, k_pair_shuffle_zw_pair);
		__m128 t1 = _mm_shuffle_ps(c2, c2, k_pair_shuffle_xy_pair);
		__m128 t3 = _mm_shuffle_ps(c2, c2, k_pair_shuffle_zw_pair);
		__m128 row_0 = _mm_shuffle_ps(t0, t1, k_pair_shuffle_even_lanes);
		__m128 row_1 = _mm_shuffle_ps(t0, t1, k_pair_shuffle_odd_lanes);
		__m128 row_2 = _mm_shuffle_ps(t2, t3, k_pair_shuffle_even_lanes);
		value = _mm_add_ps(_mm_add_ps(
			_mm_mul_ps(row_0, _mm_shuffle_ps(direction, direction, k_pair_shuffle_splat_x)),
			_mm_mul_ps(row_1, _mm_shuffle_ps(direction, direction, k_pair_shuffle_splat_y))),
			_mm_mul_ps(row_2, _mm_shuffle_ps(direction, direction, k_pair_shuffle_splat_z)));
	}

	__forceinline void scale(float factor)
	{
		value = _mm_mul_ps(physlib_vector_repeat_number(factor), value);
	}
};

// This view of c_physlib_swept_shape gives its sweep_offset the rotation and scaling methods above.
// The offset is the displacement over one step in the child's local frame.
struct s_physlib_swept_shape_motion
{
	char shape_header_and_radius[0x10];
	s_physlib_local_sweep_vector sweep_offset;
	float speed_threshold_squared;
};

enum
{
	k_physlib_first_sweep_flag = 1,
	k_physlib_second_sweep_flag = 2
};

// Writes the contact to out and returns true if the surface gap is below the input tolerance.
// The search uses each body's permitted sweep.
// Restarts the search without reusing the cached separation while either side sweeps and when the last sweep stops.
// The fourth lane of separation is separation_distance, the cached gap.
// Only a positive gap lets the convex agent skip the search, so -1 forces one.
// A change in moving_sides also prevents the query from caching a new separation on a miss.
// @retail 0x2daf70
s_physlib_convex_contact_result c_physlib_swept_pair_agent::find_contact(s_physlib_convex_query_body const *first_body, s_physlib_convex_query_body const *second_body, void const *input_, s_physlib_convex_contact_candidate *out)
{
	s_physlib_swept_pair_input const *input = (s_physlib_swept_pair_input const *)input_;
	s_physlib_convex_contact_result sweep_active(false);
	bool const keep_separation = *input->keep_separation;
	long now_moving = 0; // The new moving_sides. Bit 0 for the first shape, bit 1 for the second.
	// The first shape takes its velocity from the root body.
	if (first_body->shape->type() == _physlib_shape_type_convex_sweep)
	{
		s_physlib_swept_shape_motion *shape = (s_physlib_swept_shape_motion *)first_body->shape;
		s_physlib_convex_query_body const *root = first_body;
		while (root->parent)
		{
			root = root->parent;
		}
		s_physlib_swept_entity_view *entity = ((s_physlib_root_collidable const *)root)->entity;
		if (physlib_sweep_length_squared(entity->motion->velocity) > shape->speed_threshold_squared && physlib_entity_can_sweep((c_physlib_entity_view *)entity))
		{
			shape->sweep_offset.rotate_inverse(&first_body->placement->transform, entity->motion->velocity);
			shape->sweep_offset.scale(input->step_length);
			now_moving = k_physlib_first_sweep_flag;
			sweep_active.value = true;
		}
		else
		{
			shape->sweep_offset.value = _mm_setzero_ps();
		}
	}
	// The second shape can sweep independently of the first.
	if (second_body->shape->type() == _physlib_shape_type_convex_sweep)
	{
		s_physlib_swept_shape_motion *shape = (s_physlib_swept_shape_motion *)second_body->shape;
		s_physlib_convex_query_body const *root = second_body;
		while (root->parent)
		{
			root = root->parent;
		}
		s_physlib_swept_entity_view *entity = ((s_physlib_root_collidable const *)root)->entity;
		if (physlib_sweep_length_squared(entity->motion->velocity) > shape->speed_threshold_squared && physlib_entity_can_sweep((c_physlib_entity_view *)entity))
		{
			shape->sweep_offset.rotate_inverse(&second_body->placement->transform, entity->motion->velocity);
			shape->sweep_offset.scale(input->step_length);
			now_moving += k_physlib_second_sweep_flag;
			sweep_active.value = true;
		}
		else
		{
			shape->sweep_offset.value = _mm_setzero_ps();
		}
	}
	// A sweep now or last time forces a fresh search.
	if (now_moving != moving_sides)
	{
		*input->keep_separation = false;
	}
	else if (!sweep_active.value)
	{
		goto query;
	}
	{
		c_physlib_pair_support_shape const *first = first_body->shape;
		c_physlib_pair_support_shape const *second = second_body->shape;
		c_query_transform transform;
		transform.inverse_product(&first_body->placement->transform, &second_body->placement->transform);
		// A triangle on the second side contributes all three corners.
		if (second->type() == _physlib_shape_type_triangle)
		{
			state.physlib_convex_start_triangle_search(first, (s_physlib_pair_search_triangle const *)second,
				&transform);
		}
		else
		{
			state.start(first, second, &transform);
		}
		separation_distance = -1.0f;
	}
query:
	s_physlib_convex_contact_result found = physlib_convex_find_contact(first_body, second_body, input, out);
	moving_sides = now_moving;
	*input->keep_separation = keep_separation;
	return found;
}

// Updates the pair's stored contacts and writes the surviving contacts to out.
// It uses the same sweep offsets and restart rules as find_contact. From the timer mark to the query label
// the statements are the same as there.
// Both queries restore the caller's separation setting but leave the sweep offsets on the shapes.
// A separation_distance of -1 forces a fresh search even if the last query found a gap.
// @retail 0x2db2b0
void c_physlib_swept_pair_agent::process_contacts(s_physlib_convex_query_body const *first_body, s_physlib_convex_query_body const *second_body, void const *input_, void *out)
{
	s_physlib_swept_pair_input const *input = (s_physlib_swept_pair_input const *)input_;
	physlib_timer_try_append("TtConvexSweep");
	s_physlib_convex_contact_result sweep_active(false);
	bool const keep_separation = *input->keep_separation;
	long now_moving = 0; // The new moving_sides. Bit 0 for the first shape, bit 1 for the second.
	// The first shape takes its velocity from the root body.
	if (first_body->shape->type() == _physlib_shape_type_convex_sweep)
	{
		s_physlib_swept_shape_motion *shape = (s_physlib_swept_shape_motion *)first_body->shape;
		s_physlib_convex_query_body const *root = first_body;
		while (root->parent)
		{
			root = root->parent;
		}
		s_physlib_swept_entity_view *entity = ((s_physlib_root_collidable const *)root)->entity;
		if (physlib_sweep_length_squared(entity->motion->velocity) > shape->speed_threshold_squared && physlib_entity_can_sweep((c_physlib_entity_view *)entity))
		{
			shape->sweep_offset.rotate_inverse(&first_body->placement->transform, entity->motion->velocity);
			shape->sweep_offset.scale(input->step_length);
			now_moving = k_physlib_first_sweep_flag;
			sweep_active.value = true;
		}
		else
		{
			shape->sweep_offset.value = _mm_setzero_ps();
		}
	}
	// The second shape can sweep independently of the first.
	if (second_body->shape->type() == _physlib_shape_type_convex_sweep)
	{
		s_physlib_swept_shape_motion *shape = (s_physlib_swept_shape_motion *)second_body->shape;
		s_physlib_convex_query_body const *root = second_body;
		while (root->parent)
		{
			root = root->parent;
		}
		s_physlib_swept_entity_view *entity = ((s_physlib_root_collidable const *)root)->entity;
		if (physlib_sweep_length_squared(entity->motion->velocity) > shape->speed_threshold_squared && physlib_entity_can_sweep((c_physlib_entity_view *)entity))
		{
			shape->sweep_offset.rotate_inverse(&second_body->placement->transform, entity->motion->velocity);
			shape->sweep_offset.scale(input->step_length);
			now_moving += k_physlib_second_sweep_flag;
			sweep_active.value = true;
		}
		else
		{
			shape->sweep_offset.value = _mm_setzero_ps();
		}
	}
	// A sweep now or last time forces a fresh search.
	if (now_moving != moving_sides)
	{
		*input->keep_separation = false;
	}
	else if (!sweep_active.value)
	{
		goto query;
	}
	{
		c_physlib_pair_support_shape const *first = first_body->shape;
		c_physlib_pair_support_shape const *second = second_body->shape;
		c_query_transform transform;
		transform.inverse_product(&first_body->placement->transform, &second_body->placement->transform);
		// A triangle on the second side contributes all three corners.
		if (second->type() == _physlib_shape_type_triangle)
		{
			state.physlib_convex_start_triangle_search(first, (s_physlib_pair_search_triangle const *)second,
				&transform);
		}
		else
		{
			state.start(first, second, &transform);
		}
		separation_distance = -1.0f;
	}
query:
	physlib_convex_update_contacts(first_body, second_body, input, out);
	moving_sides = now_moving;
	*input->keep_separation = keep_separation;
	physlib_timer_try_append("Et");
}
