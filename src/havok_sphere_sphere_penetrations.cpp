// @flags /O2 /GL-
// Two spheres are tested for overlap here, by the agent of the pair or directly by the dispatcher.
// Both mark the start and end of the test in the timing stream.
// The file also registers all functions for a pair of spheres with the dispatcher, the table that finds the
// functions for two kinds of shapes.
#include "havok_shuffle_orders.h"
#include "havok_shape_type_names.h"
#include "sphere_pair_agent.h"
#include "havok_timer_marks.h"
#include <xmmintrin.h>
#include "havok_agent_table.h"
#include "havok_sphere_sphere_penetrations.h"
#include "havok_sphere_sphere_closest.h"
#include "havok_pair_linear_cast.h"

class c_havok_sphere_overlap_collector
{
public:
	virtual void destructor_slot() {}
	virtual void add_pair(s_havok_sphere_contact_body const *a, s_havok_sphere_contact_body const *b) {}
};

// Tells whether two spheres overlap.
// The strict comparison excludes spheres that just touch. No contact tolerance applies.
__forceinline bool havok_spheres_overlap(s_havok_sphere_contact_body const *a, s_havok_sphere_contact_body const *b)
{
	__m128 const offset = _mm_sub_ps(b->motion->position, a->motion->position);
	__m128 const squares = _mm_mul_ps(offset, offset);
	float distance_squared;
	_mm_store_ss(&distance_squared, _mm_add_ss(_mm_shuffle_ps(squares, squares, k_shuffle_splat_z),
		_mm_add_ss(_mm_shuffle_ps(squares, squares, k_shuffle_splat_y), squares)));
	float const radius = a->shape->radius + b->shape->radius;
	return distance_squared < radius * radius;
}

// Reports the pair to the collector if the agent finds that the spheres overlap.
// Spheres that just touch do not count.
// @retail 0x2efc80
void c_havok_sphere_pair_agent::get_penetrations(s_havok_sphere_contact_body const *first_body, s_havok_sphere_contact_body const *second_body, void const *input, c_havok_sphere_overlap_collector *collector)
{
	havok_timer_try_append("TtSphereSphere");
	if (havok_spheres_overlap(first_body, second_body))
	{
		collector->add_pair(first_body, second_body);
	}
	havok_timer_try_append("Et");
}

// Reports two overlapping spheres to the collector without using an agent.
// Spheres that just touch do not count.
// @retail 0x2efd50
void __cdecl havok_sphere_sphere_penetrations(s_havok_sphere_contact_body const *a, s_havok_sphere_contact_body const *b, void const *input, c_havok_sphere_overlap_collector *collector)
{
	havok_timer_try_append("TtSphereSphere");
	if (havok_spheres_overlap(a, b))
	{
		collector->add_pair(a, b);
	}
	havok_timer_try_append("Et");
}

// Tells the dispatcher which functions make an agent for two spheres and answer queries without one.
// Both shapes are of the same type, so one registration covers both orders of the pair.
// @retail 0x2efe20
void __cdecl havok_sphere_sphere_agent_register(s_havok_collision_dispatcher *table)
{
	// The table stores the different query signatures as one callback type.
	s_havok_agent_callbacks handlers;
	handlers.handler[_havok_agent_handler_create] = (s_havok_agent_callback)havok_sphere_sphere_agent_create;
	handlers.handler[_havok_agent_handler_penetrations] = (s_havok_agent_callback)havok_sphere_sphere_penetrations;
	handlers.handler[_havok_agent_handler_closest_points] = (s_havok_agent_callback)havok_sphere_sphere_closest_points;
	handlers.handler[_havok_agent_handler_linear_cast] = (s_havok_agent_callback)havok_pair_linear_cast;
	table->havok_agent_table_register_pair(&handlers, _havok_shape_type_sphere, _havok_shape_type_sphere);
}
