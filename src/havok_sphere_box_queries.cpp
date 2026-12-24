// @flags /O2 /GL-
// Havok (third-party physics library): a sphere against a box: the contact
// between them, from the box's nearest point to the sphere's centre, or from
// the face nearest the centre when the centre is inside; and the pair
// reported when the centre is closer to the box than the sum of their radii.
// Each is bracketed by two marks in the timing stream.
#include "havok_timer_marks.h"
#include "sphere_box_contact.h"

// a point placed by a transform
struct s_havok_sphere_box_world_point
{
	__m128 value;

	void set_transformed(c_query_transform const *transform, __m128 const *point)
	{
		__m128 p = *point;
		__m128 z = _mm_add_ps(_mm_mul_ps(transform->axes[2], _mm_shuffle_ps(p, p, 0xaa)), transform->position);
		__m128 y = _mm_mul_ps(transform->axes[1], _mm_shuffle_ps(p, p, 0x55));
		__m128 x = _mm_mul_ps(transform->axes[0], _mm_shuffle_ps(p, p, 0x00));
		value = _mm_add_ps(_mm_add_ps(x, y), z);
	}
};

class c_havok_sphere_box_overlap_collector
{
public:
	virtual void slot_0() {}
	virtual void add_pair(s_havok_sphere_box_body const *a, s_havok_sphere_box_body const *b) {}
};

// a contact: where the two sides touch, and the two sides
struct s_havok_sphere_box_hit
{
	s_havok_sphere_box_contact where;
	s_havok_sphere_box_body const *a;
	s_havok_sphere_box_body const *b;
};

class c_havok_sphere_box_collector
{
public:
	virtual void slot_0() {}
	virtual void add_contact(s_havok_sphere_box_hit const *contact) {}
};

// the contact of a sphere with a box, passed on when they are within the
// tolerance or the centre is inside the box
__forceinline void havok_sphere_box_report_contact(void const *a, void const *b, void const *input, void *collector)
{
	havok_timer_try_append("TtSphereBox");
	s_havok_sphere_box_hit contact;
	contact.a = (s_havok_sphere_box_body const *)a;
	contact.b = (s_havok_sphere_box_body const *)b;
	if (havok_sphere_box_compute_contact(a, b, input, contact.where))
	{
		((c_havok_sphere_box_collector *)collector)->add_contact(&contact);
	}
	havok_timer_try_append("Et");
}

class c_havok_sphere_box_closest_view
{
public:
	void havok_sphere_box_agent_closest(void const *a, void const *b, void const *input, void *collector);
};

// Passes the contact of the sphere and the box to the collector when they are within the tolerance.
// @retail 0x2f1ea0
void c_havok_sphere_box_closest_view::havok_sphere_box_agent_closest(void const *a, void const *b, void const *input, void *collector)
{
	havok_sphere_box_report_contact(a, b, input, collector);
}

// the same as a function
// @retail 0x2f2130
void __cdecl havok_sphere_box_closest_points(void const *a, void const *b, void const *input, void *collector)
{
	havok_sphere_box_report_contact(a, b, input, collector);
}

// Reports a sphere whose center is closer to a box than the sum of their radii.
// @retail 0x2f23c0
void __cdecl havok_sphere_box_penetrations(s_havok_sphere_box_body const *a, s_havok_sphere_box_body const *b, void const *input, c_havok_sphere_box_overlap_collector *collector)
{
	havok_timer_try_append("TtSphereBox");
	s_havok_sphere_radius_view const *sphere = (s_havok_sphere_radius_view const *)a->shape;
	s_havok_rounded_box_geometry const *box = (s_havok_rounded_box_geometry const *)b->shape;
	__m128 const *centre = &a->motion->transform.position;
	c_query_point local;
	local.inverse_transform(&b->motion->transform, centre);
	__m128 const sign = _mm_and_ps(local.value, *(__m128 const *)g_havok_sign_mask);
	__m128 const magnitude = _mm_and_ps(local.value, *(__m128 const *)g_havok_magnitude_mask);
	s_havok_sphere_box_world_point nearest;
	nearest.value = _mm_xor_ps(_mm_min_ps(magnitude, box->half_extents), sign);
	s_havok_sphere_box_world_point world;
	world.set_transformed(&b->motion->transform, &nearest.value);
	__m128 const offset = _mm_sub_ps(world.value, *centre);
	__m128 const squares = _mm_mul_ps(offset, offset);
	float distance_squared;
	_mm_store_ss(&distance_squared, _mm_add_ss(_mm_shuffle_ps(squares, squares, 0xaa), _mm_add_ss(_mm_shuffle_ps(squares, squares, 0x55), squares)));
	float const radius = box->radius + sphere->radius;
	if (distance_squared < radius * radius)
	{
		collector->add_pair(a, b);
	}
	havok_timer_try_append("Et");
}
