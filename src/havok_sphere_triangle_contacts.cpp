// @flags /O2 /GL-
// Havok (third-party physics library): the contact between a sphere and a
// triangle, bracketed by two marks in the timing stream: the triangle's
// corners are taken out of its frame, and the point of the triangle nearest
// the sphere's centre gives the contact when it lies within their radii and
// the tolerance. The contact keeps an id the owner hands out once; a miss
// hands the id back.
#include <xmmintrin.h>
#include "havok_growable_array.h"
#include "havok_agent_queries.h"
#include "havok_triangle_distance.h"
#include "havok_timer_marks.h"
#include "havok_sphere_triangle.h"

// a shape with a radius: a sphere, or a triangle whose corners follow
struct s_havok_sphere_triangle_update_shape
{
	char unknown0[0xc];
	float radius;
	__m128 corners[3];
};

struct s_havok_sphere_triangle_update_transform
{
	__m128 axes[3];
	__m128 position;
};

// where a body sits: two vectors, then its transform
struct s_havok_sphere_triangle_update_placement
{
	__m128 field_0;
	__m128 field_10;
	s_havok_sphere_triangle_update_transform transform;
};

// one side of a query: a shape, a key, where it sits, and its parent side
struct s_havok_sphere_triangle_update_body
{
	s_havok_sphere_triangle_update_shape const *shape;
	long key;
	s_havok_sphere_triangle_update_placement const *placement;
	s_havok_sphere_triangle_update_body const *parent;
};

struct s_havok_sphere_triangle_update_input
{
	char unknown0[8];
	float tolerance;
};

// a contact: its point, with the separation in the fourth lane, its normal,
// and its id
struct s_havok_sphere_triangle_kept_contact
{
	union
	{
		__m128 position;
		float position_and_distance[4];
	};
	__m128 normal;
	unsigned short id;
};

ELEMENTS_2D91D0_ALIGNED(s_havok_sphere_triangle_kept_contacts, s_havok_sphere_triangle_kept_contact);

struct s_havok_sphere_triangle_results
{
	s_havok_sphere_triangle_kept_contacts *contacts;
};

// a point placed by a transform
struct s_havok_sphere_triangle_update_point
{
	__m128 value;

	void set_transformed(s_havok_sphere_triangle_update_transform const *transform, __m128 const *point)
	{
		__m128 p = *point;
		__m128 z = _mm_add_ps(_mm_mul_ps(transform->axes[2], _mm_shuffle_ps(p, p, 0xaa)), transform->position);
		__m128 y = _mm_mul_ps(transform->axes[1], _mm_shuffle_ps(p, p, 0x55));
		__m128 x = _mm_mul_ps(transform->axes[0], _mm_shuffle_ps(p, p, 0x00));
		value = _mm_add_ps(_mm_add_ps(x, y), z);
	}
};

// @retail 0x2f1080
void c_havok_sphere_triangle_agent::process_contacts(void const *a_, void const *b_, void const *input_, s_havok_swapped_contact_collector *collector)
{
	havok_timer_try_append("TtSphereTriangle");
	s_havok_sphere_triangle_update_body const *a = (s_havok_sphere_triangle_update_body const *)a_;
	s_havok_sphere_triangle_update_body const *b = (s_havok_sphere_triangle_update_body const *)b_;
	s_havok_sphere_triangle_update_input const *input = (s_havok_sphere_triangle_update_input const *)input_;
	s_havok_sphere_triangle_results *results = (s_havok_sphere_triangle_results *)collector;
	s_havok_sphere_triangle_kept_contact *contact = &results->contacts->next_slot();
	int result;
	{
		s_havok_sphere_triangle_update_shape const *sphere = a->shape;
		s_havok_sphere_triangle_update_shape const *triangle = b->shape;
		__m128 const *centre = &a->placement->transform.position;
		s_havok_sphere_triangle_update_transform const *frame = &b->placement->transform;
		s_havok_sphere_triangle_update_point corners[3];
		__m128 const *vertex = triangle->corners;
		s_havok_sphere_triangle_update_point *corner = corners;
		for (int count = 3; count != 0; count--)
		{
			corner->set_transformed(frame, vertex);
			corner++;
			vertex++;
		}
		s_havok_point_triangle_distance closest;
		int status = havok_triangle_get_point_distance(centre, &corners[0].value, terms, &closest);
		float const radii = sphere->radius + triangle->radius;
		if (radii + input->tolerance > closest.distance)
		{
			__m128 const single = _mm_set_ss(triangle->radius - closest.distance);
			__m128 const scale = _mm_shuffle_ps(single, single, 0);
			contact->position = _mm_add_ps(*centre, _mm_mul_ps(scale, closest.normal));
			_mm_store_ps(contact->normal.m128_f32, closest.normal);
			contact->position_and_distance[3] = closest.distance - radii;
			if (status == 0)
				result = 1;
			else
				result = 2;
		}
		else
		{
			result = 0;
		}
	}
	if (result != 0)
	{
		if (id == 0xffff)
		{
			id = owner->add_contact(a, b, input, (s_havok_sphere_capsule_kept_contact *)contact);
		}
		unsigned short held = id;
		if (held != 0xffff)
		{
			contact->id = held;
		}
		else
		{
			results->contacts->size--;
		}
	}
	else
	{
		results->contacts->size--;
		unsigned short held = id;
		if (held != 0xffff)
		{
			owner->release_id(held);
			id = 0xffff;
		}
	}
	havok_timer_try_append("Et");
}
