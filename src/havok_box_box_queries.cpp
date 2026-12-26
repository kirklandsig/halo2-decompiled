// @flags /O2 /GL- /GX
// Havok (third-party physics library): collision between two boxes. An agent keeps a manifold of up to eight
// contacts for the pair; the queries can also run without one. Each query first grows the half extents of
// both boxes by the boxes' radii.
#include "havok_transform_agent.h"
#include "havok_timer_marks.h"
#include "havok_box_manifold.h"
#include "havok_box_box_queries.h"
#include "havok_convex_pair_queries.h"

#define k_havok_box_minimum_width_scale 1.999f

// The fourth component of point holds the contact distance.
struct s_havok_box_box_contact
{
	__m128 point;
	__m128 normal;
	s_havok_transform_agent_side const *a;
	s_havok_transform_agent_side const *b;
	char unknown28[0x30 - 0x28];
};

class c_havok_box_contact_found
{
public:
	c_havok_box_contact_found() {}

	char value;
};

// The query sends the deepest contact to slot_1.
class c_havok_box_contact_collector
{
public:
	virtual void slot_0() {}
	virtual void slot_1(s_havok_box_box_contact const *contact) {}
};

// The query of a box pair (src/havok_box_box_query_setup.cpp). The first seven fields are the two bodies, the
// collision input, the contact manager, the contact output and the transforms of the two boxes.
// from and to include each box's rounding radius. grown_from and grown_to also include the
// contact tolerance stored in radius. The field named tolerance is the minimum cross-product
// length used when testing an edge pair.
class c_havok_box_box_query
{
public:
	long field_0;
	long field_4;
	long field_8;
	long field_c;
	long field_10;
	long field_14;
	long field_18;
	__m128 from;
	__m128 to;
	__m128 grown_from;
	__m128 grown_to;
	float radius;
	float tolerance;
	char unknown68[0x110 - 0x68];

	c_havok_box_box_query(long first_body, long second_body, long collision_input, long contact_manager, long contact_output, long first_transform, __m128 const &first_extents, long second_transform, __m128 const &second_extents, float contact_tolerance);
	void havok_box_update_contact_manifold(c_havok_box_contact_manifold *manifold);
	c_havok_box_contact_found *havok_box_find_deepest_contact(c_havok_box_contact_found *found, s_havok_box_box_contact *contact);
};

// The fourth component holds the smallest half extent before the radius is added.
struct s_havok_box_box_shape
{
	char unknown0[0xc];
	float radius;
	__m128 half_extents;
};

// Uses the general convex agent if 1.999 times either box's smallest half extent is at most the
// collision tolerance. The test excludes the rounding radii.
// @retail 0x2ef2f0
void *__cdecl havok_box_box_agent_create(long first_side, long second_side, long collision_input, long contact_manager)
{
	s_havok_transform_agent_side const *first_body = (s_havok_transform_agent_side const *)first_side;
	s_havok_transform_agent_side const *second_body = (s_havok_transform_agent_side const *)second_side;
	s_havok_box_pair_input const *input = (s_havok_box_pair_input const *)collision_input;
	s_havok_box_box_shape const *first_box = (s_havok_box_box_shape const *)first_body->shape;
	s_havok_box_box_shape const *second_box = (s_havok_box_box_shape const *)second_body->shape;
	if (!(first_box->half_extents.m128_f32[3] * k_havok_box_minimum_width_scale <= input->tolerance) &&
		!(second_box->half_extents.m128_f32[3] * k_havok_box_minimum_width_scale <= input->tolerance))
	{
		return new c_havok_box_pair_agent(contact_manager);
	}
	return havok_convex_agent_create(first_side, second_side, collision_input, contact_manager);
}

// Refreshes saved contacts and searches for new ones if the manifold is incomplete or its normal is stale. In this
// function and the queries below, the inner block is there to match the original's code.
// @retail 0x2ef3b0
void c_havok_box_pair_agent::havok_box_box_agent_update(s_havok_transform_agent_side const *first_side, s_havok_transform_agent_side const *second_side, s_havok_box_pair_input const *input, long contact_output)
{
	havok_timer_try_append("TtBoxBox");
	s_havok_box_box_shape const *first_box = (s_havok_box_box_shape const *)first_side->shape;
	s_havok_box_box_shape const *second_box = (s_havok_box_box_shape const *)second_side->shape;
	{
		__m128 grown_first = _mm_add_ps(first_box->half_extents, _mm_set_ps1(first_box->radius));
		__m128 grown_second = _mm_add_ps(second_box->half_extents, _mm_set_ps1(second_box->radius));
		c_havok_box_box_query query((long)first_side, (long)second_side, (long)input, contact_manager, contact_output,
			(long)&first_side->placement->transform, grown_first,
			(long)&second_side->placement->transform, grown_second, input->tolerance);
		query.havok_box_update_contact_manifold(&manifold);
	}
	havok_timer_try_append("Et");
}

// Reports the deepest contact if the boxes pass the overlap test and a contact feature is found.
// @retail 0x2ef4b0
void c_havok_box_pair_agent::havok_box_box_agent_closest(s_havok_transform_agent_side const *first_side, s_havok_transform_agent_side const *second_side, s_havok_box_pair_input const *input, c_havok_box_contact_collector *collector)
{
	havok_timer_try_append("TtBoxBox");
	s_havok_box_box_shape const *first_box = (s_havok_box_box_shape const *)first_side->shape;
	s_havok_box_box_shape const *second_box = (s_havok_box_box_shape const *)second_side->shape;
	s_havok_box_box_contact contact;
	c_havok_box_contact_found found;
	{
		__m128 grown_first = _mm_add_ps(first_box->half_extents, _mm_set_ps1(first_box->radius));
		__m128 grown_second = _mm_add_ps(second_box->half_extents, _mm_set_ps1(second_box->radius));
		c_havok_box_box_query query((long)first_side, (long)second_side, 0, 0, 0, (long)&first_side->placement->transform, grown_first,
			(long)&second_side->placement->transform, grown_second, input->tolerance);
		contact.a = first_side;
		contact.b = second_side;
		query.havok_box_find_deepest_contact(&found, &contact);
		if (found.value)
		{
			collector->slot_1(&contact);
		}
	}
	havok_timer_try_append("Et");
}

// The same query for a pair that has no agent.
// @retail 0x2ef5d0
void __cdecl havok_box_box_closest_points(void const *first_side, void const *second_side, void const *collision_input, void *collector)
{
	s_havok_transform_agent_side const *first_body = (s_havok_transform_agent_side const *)first_side;
	s_havok_transform_agent_side const *second_body = (s_havok_transform_agent_side const *)second_side;
	s_havok_box_pair_input const *input = (s_havok_box_pair_input const *)collision_input;
	havok_timer_try_append("TtBoxBox");
	s_havok_box_box_shape const *first_box = (s_havok_box_box_shape const *)first_body->shape;
	s_havok_box_box_shape const *second_box = (s_havok_box_box_shape const *)second_body->shape;
	s_havok_box_box_contact contact;
	c_havok_box_contact_found found;
	{
		__m128 grown_first = _mm_add_ps(first_box->half_extents, _mm_set_ps1(first_box->radius));
		__m128 grown_second = _mm_add_ps(second_box->half_extents, _mm_set_ps1(second_box->radius));
		c_havok_box_box_query query((long)first_body, (long)second_body, 0, 0, 0, (long)&first_body->placement->transform, grown_first,
			(long)&second_body->placement->transform, grown_second, input->tolerance);
		contact.a = first_body;
		contact.b = second_body;
		query.havok_box_find_deepest_contact(&found, &contact);
		if (found.value)
		{
			((c_havok_box_contact_collector *)collector)->slot_1(&contact);
		}
	}
	havok_timer_try_append("Et");
}

class c_havok_box_overlap_result
{
public:
	c_havok_box_overlap_result() {}

	char value;
};

// The overlap test needs the transform from the second box into the first box's frame.
class c_havok_box_pair_transform
{
public:
	void havok_box_compute_relative_transform();
};

class c_havok_box_box_overlap_view
{
public:
	c_havok_box_overlap_result havok_box_pair_is_overlapping();
};

// The query sends overlapping pairs to slot_1.
class c_havok_box_overlap_collector
{
public:
	virtual void slot_0() {}
	virtual void slot_1(s_havok_transform_agent_side const *first_side, s_havok_transform_agent_side const *second_side) {}
};

// Passes the pair on when the two boxes overlap or are within the tolerance.
// @retail 0x2ef6e0
void c_havok_box_pair_agent::havok_box_box_agent_penetrations(s_havok_transform_agent_side const *first_side, s_havok_transform_agent_side const *second_side, s_havok_box_pair_input const *input, c_havok_box_overlap_collector *collector)
{
	havok_timer_try_append("TtBoxBox");
	s_havok_box_box_shape const *first_box = (s_havok_box_box_shape const *)first_side->shape;
	s_havok_box_box_shape const *second_box = (s_havok_box_box_shape const *)second_side->shape;
	{
		__m128 grown_first = _mm_add_ps(first_box->half_extents, _mm_set_ps1(first_box->radius));
		__m128 grown_second = _mm_add_ps(second_box->half_extents, _mm_set_ps1(second_box->radius));
		c_havok_box_box_query query((long)first_side, (long)second_side, 0, 0, 0, (long)&first_side->placement->transform, grown_first,
			(long)&second_side->placement->transform, grown_second, input->tolerance);
		((c_havok_box_pair_transform *)&query)->havok_box_compute_relative_transform();
		c_havok_box_overlap_result overlap = ((c_havok_box_box_overlap_view *)&query)->havok_box_pair_is_overlapping();
		if (overlap.value)
		{
			collector->slot_1(first_side, second_side);
		}
	}
	havok_timer_try_append("Et");
}

// The same test for a pair that has no agent.
// @retail 0x2ef7f0
void __cdecl havok_box_box_penetrations(void const *first_side, void const *second_side, void const *collision_input, void *collector)
{
	s_havok_transform_agent_side const *first_body = (s_havok_transform_agent_side const *)first_side;
	s_havok_transform_agent_side const *second_body = (s_havok_transform_agent_side const *)second_side;
	s_havok_box_pair_input const *input = (s_havok_box_pair_input const *)collision_input;
	havok_timer_try_append("TtBoxBox");
	s_havok_box_box_shape const *first_box = (s_havok_box_box_shape const *)first_body->shape;
	s_havok_box_box_shape const *second_box = (s_havok_box_box_shape const *)second_body->shape;
	{
		__m128 grown_first = _mm_add_ps(first_box->half_extents, _mm_set_ps1(first_box->radius));
		__m128 grown_second = _mm_add_ps(second_box->half_extents, _mm_set_ps1(second_box->radius));
		c_havok_box_box_query query((long)first_body, (long)second_body, 0, 0, 0, (long)&first_body->placement->transform, grown_first,
			(long)&second_body->placement->transform, grown_second, input->tolerance);
		((c_havok_box_pair_transform *)&query)->havok_box_compute_relative_transform();
		c_havok_box_overlap_result overlap = ((c_havok_box_box_overlap_view *)&query)->havok_box_pair_is_overlapping();
		if (overlap.value)
		{
			((c_havok_box_overlap_collector *)collector)->slot_1(first_body, second_body);
		}
	}
	havok_timer_try_append("Et");
}
