// @flags /O2 /GL- /GX
// Collision between two boxes. An agent is the object kept for one pair of shapes. The box agent keeps a manifold, a
// set of up to eight saved contacts for the pair. The queries can also run without an agent. Each query first grows the
// half extents of both boxes by the boxes' radii.
// A side is one body of the pair: its shape, the key of that shape and its placement in the world. Its record,
// s_physlib_transform_agent_side, declares the shape as a transform shape, so the functions here cast the pointer to a
// box. The timing mark TtBoxBox starts a timer and Et ends it.
#include "physlib_box_pair_query.h"
#include "physlib_transform_agent.h"
#include "physlib_timer_marks.h"
#include "physlib_box_manifold.h"
#include "physlib_box_box_queries.h"
#include "physlib_convex_pair_queries.h"

// Just under two. It turns the smallest half extent into nearly the full thickness of the box.
#define k_physlib_box_minimum_width_scale 1.999f

// The query calls add with the first contact it finds. Both collector views below are borrowed,
// so their destructor slots only mark the start of the table.
class c_physlib_box_contact_collector
{
public:
	virtual void destructor_slot() {}
	virtual void add(s_physlib_box_box_contact const *contact) {}
};

// The part of a box shape that the queries read, as in s_physlib_rounded_box_geometry (sphere_box_contact.h). The
// fourth component of half_extents holds the smallest half extent before the radius is added.
struct s_physlib_box_box_shape
{
	char model_shape[0xc]; // Reference header and user value.
	float radius;
	__m128 half_extents;
};

// Creates the collision agent for a pair of boxes, using the general convex agent if either box is thin.
// The thickness test uses the smallest half extent and the collision tolerance and excludes the rounding radii.
// @retail 0x2ef2f0
void *__cdecl physlib_box_box_agent_create(long first_side, long second_side, long collision_input,
	long contact_manager)
{
	s_physlib_transform_agent_side const *first_body = (s_physlib_transform_agent_side const *)first_side;
	s_physlib_transform_agent_side const *second_body = (s_physlib_transform_agent_side const *)second_side;
	s_physlib_box_pair_input const *input = (s_physlib_box_pair_input const *)collision_input;
	s_physlib_box_box_shape const *first_box = (s_physlib_box_box_shape const *)first_body->shape;
	s_physlib_box_box_shape const *second_box = (s_physlib_box_box_shape const *)second_body->shape;
	if (!(first_box->half_extents.m128_f32[3] * k_physlib_box_minimum_width_scale <= input->tolerance) &&
		!(second_box->half_extents.m128_f32[3] * k_physlib_box_minimum_width_scale <= input->tolerance))
	{
		return new c_physlib_box_pair_agent(contact_manager);
	}
	return physlib_convex_agent_create(first_side, second_side, collision_input, contact_manager);
}

// Refreshes saved contacts. If the manifold is incomplete or its shared normal is stale, the agent tests
// for overlap before searching for new contacts. The normal is stale if fewer than two contacts remain
// or the normals saved in the two boxes' frames differ by more than about 11 degrees in a common frame.
// The queries below pass 0 for the collision input, contact manager and contact output because they save no contacts.
// In this function and the queries below, the inner block is there to match the original's code.
// @retail 0x2ef3b0
void c_physlib_box_pair_agent::physlib_box_box_agent_update(s_physlib_transform_agent_side const *first_side, s_physlib_transform_agent_side const *second_side, s_physlib_box_pair_input const *input, long contact_output)
{
	physlib_timer_try_append("TtBoxBox");
	s_physlib_box_box_shape const *first_box = (s_physlib_box_box_shape const *)first_side->shape;
	s_physlib_box_box_shape const *second_box = (s_physlib_box_box_shape const *)second_side->shape;
	{
		__m128 grown_first = _mm_add_ps(first_box->half_extents, _mm_set_ps1(first_box->radius));
		__m128 grown_second = _mm_add_ps(second_box->half_extents, _mm_set_ps1(second_box->radius));
		c_physlib_box_box_query query((long)first_side, (long)second_side, (long)input, contact_manager, contact_output,
			(long)&first_side->placement->transform, grown_first,
			(long)&second_side->placement->transform, grown_second, input->tolerance);
		query.physlib_box_update_contact_manifold(&manifold);
	}
	physlib_timer_try_append("Et");
}

// Reports the first contact found after the boxes pass the overlap test.
// @retail 0x2ef4b0
void c_physlib_box_pair_agent::physlib_box_box_agent_closest(s_physlib_transform_agent_side const *first_side, s_physlib_transform_agent_side const *second_side, s_physlib_box_pair_input const *input, c_physlib_box_contact_collector *collector)
{
	physlib_timer_try_append("TtBoxBox");
	s_physlib_box_box_shape const *first_box = (s_physlib_box_box_shape const *)first_side->shape;
	s_physlib_box_box_shape const *second_box = (s_physlib_box_box_shape const *)second_side->shape;
	s_physlib_box_box_contact contact;
	c_physlib_box_contact_found found;
	{
		__m128 grown_first = _mm_add_ps(first_box->half_extents, _mm_set_ps1(first_box->radius));
		__m128 grown_second = _mm_add_ps(second_box->half_extents, _mm_set_ps1(second_box->radius));
		c_physlib_box_box_query query((long)first_side, (long)second_side, 0, 0, 0, (long)&first_side->placement->transform, grown_first,
			(long)&second_side->placement->transform, grown_second, input->tolerance);
		contact.first_body = first_side;
		contact.second_body = second_side;
		query.physlib_box_find_contact(&found, &contact);
		if (found.value)
		{
			collector->add(&contact);
		}
	}
	physlib_timer_try_append("Et");
}

// Reports the first contact found for a pair without an agent.
// @retail 0x2ef5d0
void __cdecl physlib_box_box_closest_points(void const *first_side, void const *second_side, void const *collision_input, void *collector)
{
	s_physlib_transform_agent_side const *first_body = (s_physlib_transform_agent_side const *)first_side;
	s_physlib_transform_agent_side const *second_body = (s_physlib_transform_agent_side const *)second_side;
	s_physlib_box_pair_input const *input = (s_physlib_box_pair_input const *)collision_input;
	physlib_timer_try_append("TtBoxBox");
	s_physlib_box_box_shape const *first_box = (s_physlib_box_box_shape const *)first_body->shape;
	s_physlib_box_box_shape const *second_box = (s_physlib_box_box_shape const *)second_body->shape;
	s_physlib_box_box_contact contact;
	c_physlib_box_contact_found found;
	{
		__m128 grown_first = _mm_add_ps(first_box->half_extents, _mm_set_ps1(first_box->radius));
		__m128 grown_second = _mm_add_ps(second_box->half_extents, _mm_set_ps1(second_box->radius));
		c_physlib_box_box_query query((long)first_body, (long)second_body, 0, 0, 0, (long)&first_body->placement->transform, grown_first,
			(long)&second_body->placement->transform, grown_second, input->tolerance);
		contact.first_body = first_body;
		contact.second_body = second_body;
		query.physlib_box_find_contact(&found, &contact);
		if (found.value)
		{
			((c_physlib_box_contact_collector *)collector)->add(&contact);
		}
	}
	physlib_timer_try_append("Et");
}

// The query calls add with both bodies when their boxes pass the overlap test.
class c_physlib_box_overlap_collector
{
public:
	virtual void destructor_slot() {}
	virtual void add(s_physlib_transform_agent_side const *first_side, s_physlib_transform_agent_side const *second_side) {}
};

// Reports the pair to the collector if its boxes overlap or are within the tolerance.
// @retail 0x2ef6e0
void c_physlib_box_pair_agent::physlib_box_box_agent_penetrations(s_physlib_transform_agent_side const *first_side, s_physlib_transform_agent_side const *second_side, s_physlib_box_pair_input const *input, c_physlib_box_overlap_collector *collector)
{
	physlib_timer_try_append("TtBoxBox");
	s_physlib_box_box_shape const *first_box = (s_physlib_box_box_shape const *)first_side->shape;
	s_physlib_box_box_shape const *second_box = (s_physlib_box_box_shape const *)second_side->shape;
	{
		__m128 grown_first = _mm_add_ps(first_box->half_extents, _mm_set_ps1(first_box->radius));
		__m128 grown_second = _mm_add_ps(second_box->half_extents, _mm_set_ps1(second_box->radius));
		c_physlib_box_box_query query((long)first_side, (long)second_side, 0, 0, 0, (long)&first_side->placement->transform, grown_first,
			(long)&second_side->placement->transform, grown_second, input->tolerance);
		((c_physlib_box_pair_transform *)&query)->physlib_box_compute_relative_transform();
		c_physlib_box_overlap_result overlap =
			((c_physlib_box_box_overlap_view *)&query)->physlib_box_pair_is_overlapping();
		if (overlap.value)
		{
			collector->add(first_side, second_side);
		}
	}
	physlib_timer_try_append("Et");
}

// Reports a pair without an agent if its boxes overlap or are within tolerance.
// @retail 0x2ef7f0
void __cdecl physlib_box_box_penetrations(void const *first_side, void const *second_side, void const *collision_input, void *collector)
{
	s_physlib_transform_agent_side const *first_body = (s_physlib_transform_agent_side const *)first_side;
	s_physlib_transform_agent_side const *second_body = (s_physlib_transform_agent_side const *)second_side;
	s_physlib_box_pair_input const *input = (s_physlib_box_pair_input const *)collision_input;
	physlib_timer_try_append("TtBoxBox");
	s_physlib_box_box_shape const *first_box = (s_physlib_box_box_shape const *)first_body->shape;
	s_physlib_box_box_shape const *second_box = (s_physlib_box_box_shape const *)second_body->shape;
	{
		__m128 grown_first = _mm_add_ps(first_box->half_extents, _mm_set_ps1(first_box->radius));
		__m128 grown_second = _mm_add_ps(second_box->half_extents, _mm_set_ps1(second_box->radius));
		c_physlib_box_box_query query((long)first_body, (long)second_body, 0, 0, 0, (long)&first_body->placement->transform, grown_first,
			(long)&second_body->placement->transform, grown_second, input->tolerance);
		((c_physlib_box_pair_transform *)&query)->physlib_box_compute_relative_transform();
		c_physlib_box_overlap_result overlap =
			((c_physlib_box_box_overlap_view *)&query)->physlib_box_pair_is_overlapping();
		if (overlap.value)
		{
			((c_physlib_box_overlap_collector *)collector)->add(first_body, second_body);
		}
	}
	physlib_timer_try_append("Et");
}
