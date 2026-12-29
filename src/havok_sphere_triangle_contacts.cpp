// @flags /O2 /GL-
// A sphere and a triangle share one contact ID while their separation stays below the tolerance.
// The agent transforms the triangle's corners into world space to find the contact point.
#include "havok_collision_output.h"
#include "havok_shape_type_names.h"
#include <xmmintrin.h>
#include "havok_shuffle_orders.h"
#include "havok_closest_hit_collector.h"
#include "havok_growable_array.h"
#include "havok_agent_queries.h"
#include "havok_triangle_distance.h"
#include "havok_timer_marks.h"
#include "havok_sphere_triangle.h"
#include "havok_sphere_triangle_creation.h"

HAVOK_GROWABLE_ARRAY_ALIGNED(s_havok_sphere_triangle_kept_contacts, s_havok_agent_contact_point);

// The collision output with its list of contacts as a growable array. Insertion needs the capacity
// as well as the pointer and count in havok_collision_output.h.
struct s_havok_sphere_triangle_results
{
	s_havok_sphere_triangle_kept_contacts *points;
};

struct s_havok_sphere_triangle_update_point
{
	__m128 value;

	// Places a triangle corner in world space. Each splat repeats one coordinate to scale its axis.
	void set_transformed(c_query_transform const *transform, __m128 const *point)
	{
		__m128 p = *point;
		__m128 z = _mm_add_ps(_mm_mul_ps(transform->axes[2], _mm_shuffle_ps(p, p, k_shuffle_splat_z)), transform->position);
		__m128 y = _mm_mul_ps(transform->axes[1], _mm_shuffle_ps(p, p, k_shuffle_splat_y));
		__m128 x = _mm_mul_ps(transform->axes[0], _mm_shuffle_ps(p, p, k_shuffle_splat_x));
		value = _mm_add_ps(_mm_add_ps(x, y), z);
	}
};

// Updates the pair's contact, reserving a slot before testing the gap.
// A miss removes the slot and releases any ID held from the previous update.
// The owner is the contact manager of the pair, which gives out the IDs.
// If the owner returns 0xffff instead of a new ID, the agent removes the slot too.
// @retail 0x2f1080
void c_havok_sphere_triangle_agent::process_contacts(void const *sphere_body, void const *triangle_body, void const *query, s_havok_collision_output *output)
{
	havok_timer_try_append("TtSphereTriangle");
	// The dispatcher passes both bodies through the generic pair interface.
	s_havok_sphere_triangle_test_body const *sphere_side = (s_havok_sphere_triangle_test_body const *)sphere_body;
	s_havok_sphere_triangle_test_body const *triangle_side = (s_havok_sphere_triangle_test_body const *)triangle_body;
	s_havok_contact_query_input const *input = (s_havok_contact_query_input const *)query;
	s_havok_sphere_triangle_results *results = (s_havok_sphere_triangle_results *)output;
	s_havok_agent_contact_point *contact = &results->points->next_slot();
	int contact_kind;
	{
		s_havok_sphere_triangle_test_shape const *sphere = sphere_side->shape;
		s_havok_sphere_triangle_test_shape const *triangle = triangle_side->shape;
		__m128 const *centre = &sphere_side->placement->transform.position;
		c_query_transform const *frame = &triangle_side->placement->transform;

		// The distance test needs all three corners in world space.
		s_havok_sphere_triangle_update_point corners[k_havok_triangle_corner_count];
		__m128 const *vertex = triangle->corners;
		s_havok_sphere_triangle_update_point *corner = corners;
		for (int count = k_havok_triangle_corner_count; count != 0; count--)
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
			// Move from the face projection or the nearest point on an edge or corner
			// one triangle radius along the normal. The fourth component of the position
			// holds the signed gap after subtracting both radii.
			__m128 const single = _mm_set_ss(triangle->radius - closest.distance);
			__m128 const scale = _mm_shuffle_ps(single, single, k_shuffle_splat_x);
			contact->position = _mm_add_ps(*centre, _mm_mul_ps(scale, closest.normal));
			_mm_store_ps(contact->normal.m128_f32, closest.normal);
			contact->position_and_distance[s_havok_closest_hit::k_havok_hit_distance_lane] = closest.distance - radii;
			if (edge_or_vertex == 0)
				contact_kind = _havok_sphere_triangle_face;
			else
				contact_kind = _havok_sphere_triangle_edge_or_corner;
		}
		else
		{
			contact_kind = _havok_sphere_triangle_miss;
		}
	}

	// The pair keeps its ID as the contact moves between the face, edges and corners.
	if (contact_kind != _havok_sphere_triangle_miss)
	{
		if (id == k_havok_contact_id_none)
		{
			id = owner->add_contact(sphere_side, triangle_side, input, contact);
		}
		unsigned short held = id;
		if (held != k_havok_contact_id_none)
		{
			contact->id = held;
		}
		else
		{
			results->points->size--;
		}
	}
	else
	{
		results->points->size--;
		unsigned short held = id;
		if (held != k_havok_contact_id_none)
		{
			owner->release_id(held);
			id = k_havok_contact_id_none;
		}
	}
	havok_timer_try_append("Et");
}
