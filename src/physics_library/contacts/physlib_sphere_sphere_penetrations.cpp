// @flags /O2 /GL-
// Two spheres are tested for overlap here, by the agent of the pair or directly by the dispatcher.
// Both mark the start and end of the test in the timing stream.
// The file also registers all functions for a pair of spheres with the dispatcher, the table that finds the
// functions for two kinds of shapes.
#include "physlib_shuffle_orders.h"
#include "physlib_shape_type_names.h"
#include "sphere_pair_agent.h"
#include "physlib_timer_marks.h"
#include <xmmintrin.h>
#include "physlib_agent_table.h"
#include "physlib_sphere_sphere_penetrations.h"
#include "physlib_sphere_sphere_closest.h"
#include "physlib_pair_linear_cast.h"

class c_physlib_sphere_overlap_collector
{
public:
	virtual void destructor_slot() {}
	virtual void add_pair(s_physlib_sphere_contact_body const *a, s_physlib_sphere_contact_body const *b) {}
};

// Tells whether two spheres overlap.
// The strict comparison excludes spheres that just touch. No contact tolerance applies.
__forceinline bool physlib_spheres_overlap(s_physlib_sphere_contact_body const *a,
	s_physlib_sphere_contact_body const *b)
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
void c_physlib_sphere_pair_agent::get_penetrations(s_physlib_sphere_contact_body const *first_body, s_physlib_sphere_contact_body const *second_body, void const *input, c_physlib_sphere_overlap_collector *collector)
{
	physlib_timer_try_append("TtSphereSphere");
	if (physlib_spheres_overlap(first_body, second_body))
	{
		collector->add_pair(first_body, second_body);
	}
	physlib_timer_try_append("Et");
}

// Reports two overlapping spheres to the collector without using an agent.
// Spheres that just touch do not count.
// @retail 0x2efd50
void __cdecl physlib_sphere_sphere_penetrations(s_physlib_sphere_contact_body const *a, s_physlib_sphere_contact_body const *b, void const *input, c_physlib_sphere_overlap_collector *collector)
{
	physlib_timer_try_append("TtSphereSphere");
	if (physlib_spheres_overlap(a, b))
	{
		collector->add_pair(a, b);
	}
	physlib_timer_try_append("Et");
}

// Tells the dispatcher which functions make an agent for two spheres and answer queries without one.
// Both shapes are of the same type, so one registration covers both orders of the pair.
// @retail 0x2efe20
void __cdecl physlib_sphere_sphere_agent_register(s_physlib_collision_dispatcher *table)
{
	// The table stores the different query signatures as one callback type.
	s_physlib_agent_callbacks handlers;
	handlers.handler[_physlib_agent_handler_create] = (s_physlib_agent_callback)physlib_sphere_sphere_agent_create;
	handlers.handler[_physlib_agent_handler_penetrations] =
		(s_physlib_agent_callback)physlib_sphere_sphere_penetrations;
	handlers.handler[_physlib_agent_handler_closest_points] =
		(s_physlib_agent_callback)physlib_sphere_sphere_closest_points;
	handlers.handler[_physlib_agent_handler_linear_cast] = (s_physlib_agent_callback)physlib_pair_linear_cast;
	table->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_sphere, _physlib_shape_type_sphere);
}
