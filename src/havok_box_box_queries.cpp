// @flags /O2 /GL- /GX
// Havok (third-party physics library): the object kept for a pair of small
// shapes, holding a manifold of up to eight contacts, and its query that
// grows both shapes by their radii.
#include "havok_transform_agent.h"
#include "havok_timer_marks.h"
#include "havok_box_manifold.h"

// a contact found between two sides, and the sides
struct s_havok_box_box_contact
{
	__m128 point;
	__m128 normal;
	s_havok_transform_agent_side const *a;
	s_havok_transform_agent_side const *b;
	char unknown28[0x30 - 0x28];
};

// whether a contact was found
class c_havok_box_contact_found
{
public:
	c_havok_box_contact_found() {}

	char value;
};

// told of each contact found
class c_havok_box_contact_collector
{
public:
	virtual void slot_0() {}
	virtual void slot_1(s_havok_box_box_contact const *contact) {}
};

// a query's input (constructor 0x2ef260)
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

	c_havok_box_box_query(long a, long b, long c, long d, long e, long f, __m128 const &from_, long g, __m128 const &to_, float radius_);
	void havok_box_update_contact_manifold(c_havok_box_contact_manifold *manifold);
	c_havok_box_contact_found *havok_box_find_deepest_contact(c_havok_box_contact_found *found, s_havok_box_box_contact *contact);
};

// a box: a radius it is grown by, and its half extents
struct s_havok_box_box_shape
{
	char unknown0[0xc];
	float radius;
	__m128 half_extents;
};

void *__cdecl havok_convex_agent_create(long arg_0, long arg_1, long arg_2, long value);

// the manifold object when both boxes are large against the tolerance, the
// general object otherwise
// @retail 0x2ef2f0
void *__cdecl havok_box_box_agent_create(long arg_0, long arg_1, long arg_2, long value)
{
	s_havok_transform_agent_side const *a = (s_havok_transform_agent_side const *)arg_0;
	s_havok_transform_agent_side const *b = (s_havok_transform_agent_side const *)arg_1;
	s_havok_box_pair_input const *input = (s_havok_box_pair_input const *)arg_2;
	s_havok_box_box_shape const *first_box = (s_havok_box_box_shape const *)a->shape;
	s_havok_box_box_shape const *second_box = (s_havok_box_box_shape const *)b->shape;
	if (!(first_box->half_extents.m128_f32[3] * 1.999f <= input->tolerance) &&
		!(second_box->half_extents.m128_f32[3] * 1.999f <= input->tolerance))
	{
		return new c_havok_box_pair_agent(value);
	}
	return havok_convex_agent_create(arg_0, arg_1, arg_2, value);
}

// the grown boxes and the query live in a block of their own, as in havok_box_box_agent_closest
// @retail 0x2ef3b0
void c_havok_box_pair_agent::havok_box_box_agent_update(s_havok_transform_agent_side const *a, s_havok_transform_agent_side const *b, s_havok_box_pair_input const *input, long arg_3)
{
	havok_timer_try_append("TtBoxBox");
	s_havok_box_box_shape const *first_box = (s_havok_box_box_shape const *)a->shape;
	s_havok_box_box_shape const *second_box = (s_havok_box_box_shape const *)b->shape;
	{
		__m128 grown_first = _mm_add_ps(first_box->half_extents, _mm_set_ps1(first_box->radius));
		__m128 grown_second = _mm_add_ps(second_box->half_extents, _mm_set_ps1(second_box->radius));
		c_havok_box_box_query query((long)a, (long)b, (long)input, contact_manager, arg_3, (long)a->placement + 0x20, grown_first,
			(long)b->placement + 0x20, grown_second, input->tolerance);
		query.havok_box_update_contact_manifold(&manifold);
	}
	havok_timer_try_append("Et");
}

// the two boxes grown by their radii, and the contact found between them
// passed on
// @retail 0x2ef4b0
void c_havok_box_pair_agent::havok_box_box_agent_closest(s_havok_transform_agent_side const *a, s_havok_transform_agent_side const *b, s_havok_box_pair_input const *input, c_havok_box_contact_collector *collector)
{
	havok_timer_try_append("TtBoxBox");
	s_havok_box_box_shape const *first_box = (s_havok_box_box_shape const *)a->shape;
	s_havok_box_box_shape const *second_box = (s_havok_box_box_shape const *)b->shape;
	s_havok_box_box_contact contact;
	c_havok_box_contact_found found;
	{
		__m128 grown_first = _mm_add_ps(first_box->half_extents, _mm_set_ps1(first_box->radius));
		__m128 grown_second = _mm_add_ps(second_box->half_extents, _mm_set_ps1(second_box->radius));
		c_havok_box_box_query query((long)a, (long)b, 0, 0, 0, (long)a->placement + 0x20, grown_first,
			(long)b->placement + 0x20, grown_second, input->tolerance);
		contact.a = a;
		contact.b = b;
		query.havok_box_find_deepest_contact(&found, &contact);
		if (found.value)
		{
			collector->slot_1(&contact);
		}
	}
	havok_timer_try_append("Et");
}

// the same as a function
// @retail 0x2ef5d0
void __cdecl havok_box_box_closest_points(void const *a_, void const *b_, void const *input_, void *collector_)
{
	s_havok_transform_agent_side const *a = (s_havok_transform_agent_side const *)a_;
	s_havok_transform_agent_side const *b = (s_havok_transform_agent_side const *)b_;
	s_havok_box_pair_input const *input = (s_havok_box_pair_input const *)input_;
	havok_timer_try_append("TtBoxBox");
	s_havok_box_box_shape const *first_box = (s_havok_box_box_shape const *)a->shape;
	s_havok_box_box_shape const *second_box = (s_havok_box_box_shape const *)b->shape;
	s_havok_box_box_contact contact;
	c_havok_box_contact_found found;
	{
		__m128 grown_first = _mm_add_ps(first_box->half_extents, _mm_set_ps1(first_box->radius));
		__m128 grown_second = _mm_add_ps(second_box->half_extents, _mm_set_ps1(second_box->radius));
		c_havok_box_box_query query((long)a, (long)b, 0, 0, 0, (long)a->placement + 0x20, grown_first,
			(long)b->placement + 0x20, grown_second, input->tolerance);
		contact.a = a;
		contact.b = b;
		query.havok_box_find_deepest_contact(&found, &contact);
		if (found.value)
		{
			((c_havok_box_contact_collector *)collector_)->slot_1(&contact);
		}
	}
	havok_timer_try_append("Et");
}
// whether two boxes overlap, returned through a hidden pointer
class c_havok_box_overlap_result
{
public:
	c_havok_box_overlap_result() {}

	char value;
};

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

// told of each pair found overlapping
class c_havok_box_overlap_collector
{
public:
	virtual void slot_0() {}
	virtual void slot_1(s_havok_transform_agent_side const *a, s_havok_transform_agent_side const *b) {}
};


// the two boxes grown by their radii, and the pair passed on when they
// overlap
// the grown boxes and the query live in a block of their own, as in havok_box_box_agent_closest
// (without it the second radius is loaded after the first vector store)
// @retail 0x2ef6e0
void c_havok_box_pair_agent::havok_box_box_agent_penetrations(s_havok_transform_agent_side const *a, s_havok_transform_agent_side const *b, s_havok_box_pair_input const *input, c_havok_box_overlap_collector *collector)
{
	havok_timer_try_append("TtBoxBox");
	s_havok_box_box_shape const *first_box = (s_havok_box_box_shape const *)a->shape;
	s_havok_box_box_shape const *second_box = (s_havok_box_box_shape const *)b->shape;
	{
		__m128 grown_first = _mm_add_ps(first_box->half_extents, _mm_set_ps1(first_box->radius));
		__m128 grown_second = _mm_add_ps(second_box->half_extents, _mm_set_ps1(second_box->radius));
		c_havok_box_box_query query((long)a, (long)b, 0, 0, 0, (long)a->placement + 0x20, grown_first,
			(long)b->placement + 0x20, grown_second, input->tolerance);
		((c_havok_box_pair_transform *)&query)->havok_box_compute_relative_transform();
		c_havok_box_overlap_result overlap = ((c_havok_box_box_overlap_view *)&query)->havok_box_pair_is_overlapping();
		if (overlap.value)
		{
			collector->slot_1(a, b);
		}
	}
	havok_timer_try_append("Et");
}

// the same as a function
// the grown boxes and the query live in a block of their own, as in havok_box_box_agent_closest
// (without it the second radius is loaded after the first vector store)
// @retail 0x2ef7f0
void __cdecl havok_box_box_penetrations(void const *a_, void const *b_, void const *input_, void *collector_)
{
	s_havok_transform_agent_side const *a = (s_havok_transform_agent_side const *)a_;
	s_havok_transform_agent_side const *b = (s_havok_transform_agent_side const *)b_;
	s_havok_box_pair_input const *input = (s_havok_box_pair_input const *)input_;
	havok_timer_try_append("TtBoxBox");
	s_havok_box_box_shape const *first_box = (s_havok_box_box_shape const *)a->shape;
	s_havok_box_box_shape const *second_box = (s_havok_box_box_shape const *)b->shape;
	{
		__m128 grown_first = _mm_add_ps(first_box->half_extents, _mm_set_ps1(first_box->radius));
		__m128 grown_second = _mm_add_ps(second_box->half_extents, _mm_set_ps1(second_box->radius));
		c_havok_box_box_query query((long)a, (long)b, 0, 0, 0, (long)a->placement + 0x20, grown_first,
			(long)b->placement + 0x20, grown_second, input->tolerance);
		((c_havok_box_pair_transform *)&query)->havok_box_compute_relative_transform();
		c_havok_box_overlap_result overlap = ((c_havok_box_box_overlap_view *)&query)->havok_box_pair_is_overlapping();
		if (overlap.value)
		{
			((c_havok_box_overlap_collector *)collector_)->slot_1(a, b);
		}
	}
	havok_timer_try_append("Et");
}
