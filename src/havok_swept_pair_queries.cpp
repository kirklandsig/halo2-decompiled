// @flags /O2 /GL-
// The swept pair agent extends a swept shape along its motion only when the body's speed
// exceeds the threshold and havok_can_apply_shape_velocity allows it. Otherwise the agent
// clears the shape's local offset before the convex contact query.
#include "havok_agent_table.h"
#include "havok_convex_pair.h"
#include "havok_timer_marks.h"

struct s_havok_pair_test_result
{
	char value;

	s_havok_pair_test_result(bool value_) : value((char)value_) {}
};

typedef void *(__cdecl *t_havok_pair_create_callback)(long first_side, long second_side, long collision_input, long value);

void *__cdecl havok_swept_pair_agent_create(long first_side, long second_side, long collision_input, long value);

struct s_havok_pair_create_table
{
	char unknown0[0x18c];
	t_havok_pair_create_callback functions[32][32];
};

s_havok_pair_test_result __cdecl havok_dispatcher_uses_convex_agent(s_havok_pair_create_table const *dispatcher, long first, long second);

// Registration extends the convex pair test to recognize the swept agent as well.
typedef s_havok_pair_test_result (__cdecl *t_havok_pair_test_callback)(s_havok_pair_create_table const *dispatcher, long first, long second);
t_havok_pair_test_callback g_havok_convex_pair_test_callback = havok_dispatcher_uses_convex_agent;

// @retail 0x2daec0
s_havok_pair_test_result __cdecl havok_shape_kinds_use_convex_pair(s_havok_pair_create_table const *dispatcher, long first, long second)
{
	if (dispatcher->functions[first][second] == havok_swept_pair_agent_create)
	{
		return true;
	}
	return havok_dispatcher_uses_convex_agent(dispatcher, first, second);
}

void __cdecl havok_convex_query_penetrations(void const *a, void const *b, void const *input, void *collector);
void __cdecl havok_convex_query_closest_points(void const *a, void const *b, void const *input, void *collector);
void __cdecl havok_pair_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);

// Shape kind 23 can sweep against kind 1 in either order or against another swept shape.
// @retail 0x2daf00
void __cdecl havok_swept_pair_register(s_havok_collision_dispatcher *table)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[0] = (s_havok_agent_callback)havok_swept_pair_agent_create;
	handlers.handler[1] = (s_havok_agent_callback)havok_convex_query_penetrations;
	handlers.handler[2] = (s_havok_agent_callback)havok_convex_query_closest_points;
	handlers.handler[3] = (s_havok_agent_callback)havok_pair_linear_cast;
	table->havok_agent_table_register_pair(&handlers, 23, 1);
	table->havok_agent_table_register_pair(&handlers, 1, 23);
	table->havok_agent_table_register_pair(&handlers, 23, 23);
	g_havok_convex_pair_test_callback = havok_shape_kinds_use_convex_pair;
}

class hkEntity;
bool __cdecl havok_can_apply_shape_velocity(hkEntity *entity);

struct s_havok_swept_motion_view
{
	char unknown0[0x40];
	__m128 velocity;
};

struct s_havok_swept_entity_view
{
	char unknown0[0x3c];
	s_havok_swept_motion_view const *motion;
};

// Only the root of the parent chain supplies the entity whose velocity drives the sweep.
struct s_havok_root_collidable
{
	s_havok_convex_query_body body;
	char unknown10[0x20 - 0x10];
	s_havok_swept_entity_view *entity;
};

struct s_havok_swept_pair_input
{
	long field_0;
	long field_4;
	float tolerance;
	bool *keep_separation;
	float step;
};

inline __m128 havok_vector_repeat_number(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

// Only the three spatial components contribute to the squared speed.
__forceinline float havok_sweep_length_squared(__m128 const &v)
{
	__m128 const squares = _mm_mul_ps(v, v);
	float result;
	_mm_store_ss(&result, _mm_add_ss(_mm_shuffle_ps(squares, squares, 0xaa), _mm_add_ss(_mm_shuffle_ps(squares, squares, 0x55), squares)));
	return result;
}

// The inverse rotation expresses world velocity in the local frame of the shape.
struct s_havok_local_sweep_vector
{
	__m128 value;

	__forceinline void rotate_inverse(c_query_transform const *matrix, __m128 const &direction)
	{
		__m128 c0 = matrix->axes[0];
		__m128 c1 = matrix->axes[1];
		__m128 c2 = matrix->axes[2];
		__m128 t0 = _mm_shuffle_ps(c0, c1, 0x44);
		__m128 t2 = _mm_shuffle_ps(c0, c1, 0xee);
		__m128 t1 = _mm_shuffle_ps(c2, c2, 0x44);
		__m128 t3 = _mm_shuffle_ps(c2, c2, 0xee);
		__m128 row_0 = _mm_shuffle_ps(t0, t1, 0x88);
		__m128 row_1 = _mm_shuffle_ps(t0, t1, 0xdd);
		__m128 row_2 = _mm_shuffle_ps(t2, t3, 0x88);
		value = _mm_add_ps(_mm_add_ps(
			_mm_mul_ps(row_0, _mm_shuffle_ps(direction, direction, 0x00)),
			_mm_mul_ps(row_1, _mm_shuffle_ps(direction, direction, 0x55))),
			_mm_mul_ps(row_2, _mm_shuffle_ps(direction, direction, 0xaa)));
	}

	__forceinline void scale(float factor)
	{
		value = _mm_mul_ps(havok_vector_repeat_number(factor), value);
	}
};

// The velocity field holds the local displacement for one step. The threshold is a squared speed.
struct s_havok_swept_shape_motion
{
	char unknown0[0x10];
	s_havok_local_sweep_vector velocity;
	float threshold;
};

// The low two bits of moving track sweeps on sides a and b, respectively.
// Restart the contact search while either side sweeps and when the last sweep stops.
// A change in the mask also disables separation reuse for this query.
// @retail 0x2daf70
s_havok_convex_contact_result c_havok_swept_pair_agent::find_contact(s_havok_convex_query_body const *a, s_havok_convex_query_body const *b, void const *input_, s_havok_convex_contact_candidate *out)
{
	s_havok_swept_pair_input const *input = (s_havok_swept_pair_input const *)input_;
	s_havok_convex_contact_result changed(false);
	bool const keep_separation = *input->keep_separation;
	long now_moving = 0;
	if (a->shape->type() == 23)
	{
		s_havok_swept_shape_motion *shape = (s_havok_swept_shape_motion *)a->shape;
		s_havok_convex_query_body const *root = a;
		while (root->parent)
		{
			root = root->parent;
		}
		s_havok_swept_entity_view *entity = ((s_havok_root_collidable const *)root)->entity;
		if (havok_sweep_length_squared(entity->motion->velocity) > shape->threshold && havok_can_apply_shape_velocity((hkEntity *)entity))
		{
			shape->velocity.rotate_inverse(&a->placement->transform, entity->motion->velocity);
			shape->velocity.scale(input->step);
			now_moving = 1;
			changed.value = true;
		}
		else
		{
			shape->velocity.value = _mm_setzero_ps();
		}
	}
	if (b->shape->type() == 23)
	{
		s_havok_swept_shape_motion *shape = (s_havok_swept_shape_motion *)b->shape;
		s_havok_convex_query_body const *root = b;
		while (root->parent)
		{
			root = root->parent;
		}
		s_havok_swept_entity_view *entity = ((s_havok_root_collidable const *)root)->entity;
		if (havok_sweep_length_squared(entity->motion->velocity) > shape->threshold && havok_can_apply_shape_velocity((hkEntity *)entity))
		{
			shape->velocity.rotate_inverse(&b->placement->transform, entity->motion->velocity);
			shape->velocity.scale(input->step);
			now_moving += 2;
			changed.value = true;
		}
		else
		{
			shape->velocity.value = _mm_setzero_ps();
		}
	}
	if (now_moving != moving)
	{
		*input->keep_separation = false;
	}
	else if (!changed.value)
	{
		goto query;
	}
	{
		c_havok_pair_support_shape const *first = a->shape;
		c_havok_pair_support_shape const *second = b->shape;
		c_query_transform transform;
		transform.inverse_product(&a->placement->transform, &b->placement->transform);
		if (second->type() == 5)
		{
			state.havok_convex_start_triangle_search(first, (s_havok_pair_search_triangle const *)second, &transform);
		}
		else
		{
			state.start(first, second, &transform);
		}
		separation.m128_f32[3] = -1.0f;
	}
query:
	s_havok_convex_contact_result found = havok_convex_find_contact(a, b, input, out);
	moving = now_moving;
	*input->keep_separation = keep_separation;
	return found;
}

// Update the pair's stored contacts using the same sweep offsets and restart rules as find_contact.
// Both queries restore the caller's separation setting before returning.
// @retail 0x2db2b0
void c_havok_swept_pair_agent::process_contacts(s_havok_convex_query_body const *a, s_havok_convex_query_body const *b, void const *input_, void *out)
{
	s_havok_swept_pair_input const *input = (s_havok_swept_pair_input const *)input_;
	havok_timer_try_append("TtConvexSweep");
	s_havok_convex_contact_result changed(false);
	bool const keep_separation = *input->keep_separation;
	long now_moving = 0;
	if (a->shape->type() == 23)
	{
		s_havok_swept_shape_motion *shape = (s_havok_swept_shape_motion *)a->shape;
		s_havok_convex_query_body const *root = a;
		while (root->parent)
		{
			root = root->parent;
		}
		s_havok_swept_entity_view *entity = ((s_havok_root_collidable const *)root)->entity;
		if (havok_sweep_length_squared(entity->motion->velocity) > shape->threshold && havok_can_apply_shape_velocity((hkEntity *)entity))
		{
			shape->velocity.rotate_inverse(&a->placement->transform, entity->motion->velocity);
			shape->velocity.scale(input->step);
			now_moving = 1;
			changed.value = true;
		}
		else
		{
			shape->velocity.value = _mm_setzero_ps();
		}
	}
	if (b->shape->type() == 23)
	{
		s_havok_swept_shape_motion *shape = (s_havok_swept_shape_motion *)b->shape;
		s_havok_convex_query_body const *root = b;
		while (root->parent)
		{
			root = root->parent;
		}
		s_havok_swept_entity_view *entity = ((s_havok_root_collidable const *)root)->entity;
		if (havok_sweep_length_squared(entity->motion->velocity) > shape->threshold && havok_can_apply_shape_velocity((hkEntity *)entity))
		{
			shape->velocity.rotate_inverse(&b->placement->transform, entity->motion->velocity);
			shape->velocity.scale(input->step);
			now_moving += 2;
			changed.value = true;
		}
		else
		{
			shape->velocity.value = _mm_setzero_ps();
		}
	}
	if (now_moving != moving)
	{
		*input->keep_separation = false;
	}
	else if (!changed.value)
	{
		goto query;
	}
	{
		c_havok_pair_support_shape const *first = a->shape;
		c_havok_pair_support_shape const *second = b->shape;
		c_query_transform transform;
		transform.inverse_product(&a->placement->transform, &b->placement->transform);
		if (second->type() == 5)
		{
			state.havok_convex_start_triangle_search(first, (s_havok_pair_search_triangle const *)second, &transform);
		}
		else
		{
			state.start(first, second, &transform);
		}
		separation.m128_f32[3] = -1.0f;
	}
query:
	havok_convex_update_contacts(a, b, input, out);
	moving = now_moving;
	*input->keep_separation = keep_separation;
	havok_timer_try_append("Et");
}
