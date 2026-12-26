// @flags /O2 /GL-
// A sphere and a triangle share one contact ID while their separation stays below the tolerance.
// The agent transforms the triangle's corners into world space to find the contact point.
#include <xmmintrin.h>
#include "havok_growable_array.h"
#include "havok_agent_queries.h"
#include "havok_triangle_distance.h"
#include "havok_timer_marks.h"
#include "havok_sphere_triangle.h"

// Both shapes supply a radius. Only the triangle supplies corners.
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

struct s_havok_sphere_triangle_update_placement
{
	__m128 field_0;
	__m128 field_10;
	s_havok_sphere_triangle_update_transform transform;
};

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

// The fourth component of the position holds the signed separation. Negative values mean overlap.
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

HAVOK_GROWABLE_ARRAY_ALIGNED(s_havok_sphere_triangle_kept_contacts, s_havok_sphere_triangle_kept_contact);

struct s_havok_sphere_triangle_results
{
	s_havok_sphere_triangle_kept_contacts *contacts;
};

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

// The owner returns 0xffff if it cannot assign an ID, so the reserved contact slot goes unused.
// A miss releases any ID held from the previous update.
// @retail 0x2f1080
void c_havok_sphere_triangle_agent::process_contacts(void const *sphere_body, void const *triangle_body, void const *query, s_havok_collision_output *collector)
{
	havok_timer_try_append("TtSphereTriangle");
	s_havok_sphere_triangle_update_body const *a = (s_havok_sphere_triangle_update_body const *)sphere_body;
	s_havok_sphere_triangle_update_body const *b = (s_havok_sphere_triangle_update_body const *)triangle_body;
	s_havok_sphere_triangle_update_input const *input = (s_havok_sphere_triangle_update_input const *)query;
	s_havok_sphere_triangle_results *results = (s_havok_sphere_triangle_results *)collector;
	s_havok_sphere_triangle_kept_contact *contact = &results->contacts->next_slot();
	int contact_kind;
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
		int edge_or_vertex = havok_triangle_get_point_distance(centre, &corners[0].value, terms, &closest);
		float const radii = sphere->radius + triangle->radius;
		if (radii + input->tolerance > closest.distance)
		{
			__m128 const single = _mm_set_ss(triangle->radius - closest.distance);
			__m128 const scale = _mm_shuffle_ps(single, single, 0);
			contact->position = _mm_add_ps(*centre, _mm_mul_ps(scale, closest.normal));
			_mm_store_ps(contact->normal.m128_f32, closest.normal);
			contact->position_and_distance[3] = closest.distance - radii;
			if (edge_or_vertex == 0)
				contact_kind = 1;
			else
				contact_kind = 2;
		}
		else
		{
			contact_kind = 0;
		}
	}
	if (contact_kind != 0)
	{
		if (id == 0xffff)
		{
			// The shared owner takes the capsule contact type. Both records start with position, normal and ID.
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
