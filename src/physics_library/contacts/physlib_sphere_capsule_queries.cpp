// @flags /O2 /GL-
// Sphere and capsule queries measure from the sphere center to the nearest point on the capsule's
// axis segment, the line between its two ends. There are three:
// In process_contacts the agent that tracks the pair keeps its contact ID from step to step.
// physlib_sphere_capsule_report_contact finds the same contact and calls a collector to report it, without an ID.
// physlib_sphere_capsule_penetrations only tells whether the two overlap.
// Timing marks surround each contact or overlap query.
#include "physlib_shuffle_orders.h"
#include "physlib_shape_type_names.h"
#include "sphere_capsule_pair.h"
#include "physlib_pair_collector.h"
#include "physlib_timer_marks.h"
#include "physlib_growable_array.h"
#include <xmmintrin.h>
#include <math.h>
#include "physlib_sphere_capsule_queries.h"
#include "physlib_triangle_distance_queries.h"
#include "sphere_pair_agent.h"
#include "physics_part_tables.h"
#include "physlib_closest_hit_collector.h"
#include "physlib_collision_output.h"

// The query interface passes untyped pointers to bodies, settings and collectors.
// Both bodies have this layout. The first points to a sphere and the second to a capsule.
struct s_physlib_sphere_capsule_body
{
	void const *shape;
	long key;
	s_physlib_query_placement const *motion;
};

struct s_physlib_sphere_capsule_world_point
{
	__m128 value;

	void set_transformed(c_query_transform const *transform, __m128 const *point)
	{
		__m128 p = *point;
		__m128 z = _mm_add_ps(_mm_mul_ps(transform->axes[2], _mm_shuffle_ps(p, p, k_shuffle_splat_z)), transform->position);
		__m128 y = _mm_mul_ps(transform->axes[1], _mm_shuffle_ps(p, p, k_shuffle_splat_y));
		__m128 x = _mm_mul_ps(transform->axes[0], _mm_shuffle_ps(p, p, k_shuffle_splat_x));
		value = _mm_add_ps(_mm_add_ps(x, y), z);
	}
};

// The fourth component of the point holds the signed separation. Negative values mean overlap.
struct s_physlib_sphere_capsule_contact
{
	__m128 point;
	__m128 normal;
	s_physlib_sphere_capsule_body const *a;
	s_physlib_sphere_capsule_body const *b;
};

class c_physlib_sphere_capsule_collector
{
public:
	virtual void destructor_slot() {}
	virtual void add_contact(s_physlib_sphere_capsule_contact const *contact) {}
};

// Returns the reciprocal square root of the first component in all four components.
// One Newton step refines the estimate.
__forceinline __m128 physlib_sphere_capsule_inverse_sqrt(__m128 const &value)
{
	__m128 const estimate = _mm_rsqrt_ss(value);
	__m128 const product = _mm_mul_ss(_mm_mul_ss(value, estimate), estimate);
	__m128 const refined = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), estimate), _mm_sub_ss(_mm_set_ss(3.0f), product));
	return _mm_shuffle_ps(refined, refined, k_shuffle_splat_x);
}

// Repeats one scalar across the four lanes of the vector.
inline __m128 physlib_sphere_capsule_splat(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_shuffle_splat_x);
}

struct s_physlib_sphere_capsule_normal
{
	__m128 value;

	__forceinline void scale_to_unit_length()
	{
		__m128 const squared = _mm_mul_ps(value, value);
		__m128 const length_squared = _mm_add_ss(_mm_shuffle_ps(squared, squared, k_shuffle_splat_z),
			_mm_add_ss(_mm_shuffle_ps(squared, squared, k_shuffle_splat_y), squared));
		value = _mm_mul_ps(physlib_sphere_capsule_inverse_sqrt(length_squared), value);
	}
};

// This view of s_physlib_agent_contact_point wraps the normal for scale_to_unit_length.
// The fourth component of the stored position also holds the signed separation.
struct s_physlib_sphere_capsule_kept_contact
{
	union
	{
		__m128 position;
		float position_and_distance[k_physlib_matrix_lane_count];
	};
	s_physlib_sphere_capsule_normal normal;
	unsigned short id;
};

PHYSLIB_GROWABLE_ARRAY_ALIGNED(s_physlib_sphere_capsule_kept_contacts, s_physlib_sphere_capsule_kept_contact);

CHECK_SIZE(s_physlib_sphere_capsule_kept_contact, sizeof(s_physlib_agent_contact_point));
CHECK_OFFSET(s_physlib_sphere_capsule_kept_contact, id, offsetof(s_physlib_agent_contact_point, id));

// Adds the contact of the sphere and the capsule to the results.
// The agent keeps the contact ID while the separation stays below the tolerance and releases it on a miss.
// If the center lies on the segment, the agent builds a perpendicular normal by zeroing the
// smallest axis component by magnitude, swapping the other two and negating one. This requires distinct capsule ends.
// @retail 0x2f0100
void c_physlib_sphere_capsule_agent::process_contacts(void const *sphere_body, void const *capsule_body, void const *query, s_physlib_collision_output *output)
{
	physlib_timer_try_append("TtSphereCapsule");
	s_physlib_sphere_capsule_body const *a = (s_physlib_sphere_capsule_body const *)sphere_body;
	s_physlib_sphere_capsule_body const *b = (s_physlib_sphere_capsule_body const *)capsule_body;
	s_physlib_contact_query_input const *input = (s_physlib_contact_query_input const *)query;
	// The growable array view reserves a slot. A miss or a rejected ID gives it back.
	s_physlib_sphere_capsule_kept_contact *contact =
		&((s_physlib_sphere_capsule_kept_contacts *)output->points)->next_slot();
	s_physlib_sphere_contact_shape const *sphere = (s_physlib_sphere_contact_shape const *)a->shape;
	c_physics_capsule_shape const *capsule = (c_physics_capsule_shape const *)b->shape;
	__m128 const *centre = &a->motion->transform.position;

	// Both ends of the capsule axis move into world space.
	s_physlib_sphere_capsule_world_point ends[k_capsule_endpoint_count];
	__m128 const *vertex = capsule->ends;
	c_query_transform const *transform = &b->motion->transform;
	s_physlib_sphere_capsule_world_point *end = ends;
	for (int count = k_capsule_endpoint_count; count != 0; count--)
	{
		end->set_transformed(transform, vertex);
		end++;
		vertex++;
	}

	// The nearest point on the axis determines the gap.
	__m128 nearest;
	physlib_segment_find_closest_point(*centre, ends[0].value, ends[1].value, nearest);
	float const radius = sphere->radius + capsule->radius;
	__m128 const offset = _mm_sub_ps(*centre, nearest);
	float const limit = radius + input->tolerance;
	__m128 const squares = _mm_mul_ps(offset, offset);
	float distance_squared;
	_mm_store_ss(&distance_squared, _mm_add_ss(_mm_shuffle_ps(squares, squares, k_shuffle_splat_z),
		_mm_add_ss(_mm_shuffle_ps(squares, squares, k_shuffle_splat_y), squares)));
	if (!(distance_squared >= limit * limit))
	{
		// Off the axis, the normal points towards the sphere center.
		float distance;
		if (distance_squared > 0.0f)
		{
			contact->normal.value = offset;
			distance = (float)sqrt(distance_squared);
		}
		else
		{
			distance = 0.0f;
			__m128 axis;
			// If both ends coincide with the sphere center, the normal stays zero before normalization, as in the original.
			axis = _mm_sub_ps(ends[1].value, ends[0].value);
			int smallest = 0;
			int first = 1;
			int second = 2;
			float least = fabsf(axis.m128_f32[0]);
			float const y = fabsf(axis.m128_f32[1]);
			float const z = fabsf(axis.m128_f32[2]);
			if (y < least)
			{
				first = 0;
				least = y;
				smallest = 1;
			}
			if (z < least)
			{
				second = smallest;
				smallest = 2;
			}
			float *normal = contact->normal.value.m128_f32;
			normal[smallest] = 0.0f;
			float const negated = -axis.m128_f32[first];
			normal[first] = axis.m128_f32[second];
			normal[second] = negated;
		}

		// The contact lies one capsule radius from the axis.
		contact->normal.scale_to_unit_length();
		contact->position = _mm_add_ps(*centre,
			_mm_mul_ps(physlib_sphere_capsule_splat(capsule->radius - distance), contact->normal.value));
		contact->position_and_distance[s_physlib_closest_hit::k_physlib_hit_distance_lane] = distance - radius;

		// Only a new contact needs an ID from the owner.
		if (unsigned_contact_id == k_physlib_contact_id_none)
		{
			unsigned_contact_id = owner->add_contact(a, b, input, (s_physlib_agent_contact_point *)contact);
		}
		unsigned short held = unsigned_contact_id;
		if (held != k_physlib_contact_id_none)
		{
			contact->id = held;
		}
		else
		{
			output->points->count--;
		}
	}
	else
	{
		output->points->count--;
		unsigned short held = unsigned_contact_id;
		if (held != k_physlib_contact_id_none)
		{
			owner->release_id(held);
			unsigned_contact_id = k_physlib_contact_id_none;
		}
	}
	physlib_timer_try_append("Et");
}

// Report a point on the capsule surface to the collector when the gap is below the tolerance.
// Neither closest-point query acquires a contact ID. When the sphere center lies on the segment,
// both use the same perpendicular normal as process_contacts. This requires distinct capsule ends.
__forceinline void physlib_sphere_capsule_report_contact(void const *sphere_body, void const *capsule_body, void const *input_, void *collector_)
{
	s_physlib_sphere_capsule_body const *a = (s_physlib_sphere_capsule_body const *)sphere_body;
	s_physlib_sphere_capsule_body const *b = (s_physlib_sphere_capsule_body const *)capsule_body;
	s_physlib_contact_query_input const *input = (s_physlib_contact_query_input const *)input_;
	physlib_timer_try_append("TtSphereCapsule");
	s_physlib_sphere_contact_shape const *sphere = (s_physlib_sphere_contact_shape const *)a->shape;
	c_physics_capsule_shape const *capsule = (c_physics_capsule_shape const *)b->shape;
	__m128 const *centre = &a->motion->transform.position;
	s_physlib_sphere_capsule_contact contact;
	contact.a = a;
	contact.b = b;

	// Both capsule ends and the sphere center must be in world space.
	s_physlib_sphere_capsule_world_point ends[k_capsule_endpoint_count];
	__m128 const *vertex = capsule->ends;
	c_query_transform const *transform = &b->motion->transform;
	s_physlib_sphere_capsule_world_point *end = ends;
	for (int count = k_capsule_endpoint_count; count != 0; count--)
	{
		end->set_transformed(transform, vertex);
		end++;
		vertex++;
	}

	// The nearest point on the axis gives the center distance before either radius is subtracted.
	__m128 nearest;
	physlib_segment_find_closest_point(*centre, ends[0].value, ends[1].value, nearest);
	float const radius = sphere->radius + capsule->radius;
	__m128 const offset = _mm_sub_ps(*centre, nearest);
	float const limit = radius + input->tolerance;
	__m128 const squares = _mm_mul_ps(offset, offset);
	float distance_squared;
	_mm_store_ss(&distance_squared, _mm_add_ss(_mm_shuffle_ps(squares, squares, k_shuffle_splat_z),
		_mm_add_ss(_mm_shuffle_ps(squares, squares, k_shuffle_splat_y), squares)));
	if (!(distance_squared >= limit * limit))
	{
		float distance;
		__m128 direction;
		if (distance_squared > 0.0f)
		{
			distance = (float)sqrt(distance_squared);
			direction = offset;
		}
		else
		{
			distance = 0.0f;
			__m128 axis;
			// If both ends coincide with the sphere center, the normal stays zero before normalization, as in the original.
			axis = _mm_sub_ps(ends[1].value, ends[0].value);
			int smallest = 0;
			int first = 1;
			int second = 2;
			float least = fabsf(axis.m128_f32[0]);
			float const y = fabsf(axis.m128_f32[1]);
			float const z = fabsf(axis.m128_f32[2]);
			if (y < least)
			{
				first = 0;
				least = y;
				smallest = 1;
			}
			if (z < least)
			{
				second = smallest;
				smallest = 2;
			}
			float const negated = -axis.m128_f32[first];
			contact.normal.m128_f32[smallest] = 0.0f;
			contact.normal.m128_f32[first] = axis.m128_f32[second];
			contact.normal.m128_f32[second] = negated;
			direction = contact.normal;
		}

		// The unit normal places the contact one capsule radius from the axis.
		__m128 const squared = _mm_mul_ps(direction, direction);
		__m128 const length_squared = _mm_add_ss(_mm_shuffle_ps(squared, squared, k_shuffle_splat_z),
			_mm_add_ss(_mm_shuffle_ps(squared, squared, k_shuffle_splat_y), squared));
		contact.normal = _mm_mul_ps(physlib_sphere_capsule_inverse_sqrt(length_squared), direction);
		contact.point = _mm_add_ps(*centre, _mm_mul_ps(physlib_sphere_capsule_splat(capsule->radius - distance), contact.normal));
		contact.point.m128_f32[s_physlib_closest_hit::k_physlib_hit_distance_lane] = distance - radius;
		((c_physlib_sphere_capsule_collector *)collector_)->add_contact(&contact);
	}
	physlib_timer_try_append("Et");
}

// Reports the closest point on the capsule to the collector when the gap is below tolerance.
// The pair's agent makes this query without acquiring a contact ID.
// @retail 0x2f0450
void c_physlib_sphere_capsule_agent::get_closest_points(void const *sphere_body, void const *capsule_body, void const *input, void *collector)
{
	physlib_sphere_capsule_report_contact(sphere_body, capsule_body, input, collector);
}

// Reports the closest point on the capsule to the collector when the gap is below tolerance.
// This query needs no agent or contact ID.
// @retail 0x2f0700
void __cdecl physlib_sphere_capsule_closest_points(void const *sphere_body, void const *capsule_body, void const *input, void *collector)
{
	physlib_sphere_capsule_report_contact(sphere_body, capsule_body, input, collector);
}

// Reports the pair if the sphere and the capsule overlap.
// The center must be closer to the segment than the sum of the radii. Touching alone does not count.
// @retail 0x2f09b0
void __cdecl physlib_sphere_capsule_penetrations(s_physlib_sphere_capsule_body const *sphere_body, s_physlib_sphere_capsule_body const *capsule_body, void const *input, c_physlib_capsule_overlap_collector *collector)
{
	physlib_timer_try_append("TtSphereCapsule");
	s_physlib_sphere_contact_shape const *sphere = (s_physlib_sphere_contact_shape const *)sphere_body->shape;
	c_physics_capsule_shape const *capsule = (c_physics_capsule_shape const *)capsule_body->shape;
	__m128 const *centre = &sphere_body->motion->transform.position;
	s_physlib_sphere_capsule_world_point ends[k_capsule_endpoint_count];
	__m128 const *vertex = capsule->ends;
	c_query_transform const *transform = &capsule_body->motion->transform;
	s_physlib_sphere_capsule_world_point *end = ends;
	for (int count = k_capsule_endpoint_count; count != 0; count--)
	{
		end->set_transformed(transform, vertex);
		end++;
		vertex++;
	}

	// The overlap test compares the squared center distance with the square of the sum of the radii.
	__m128 nearest;
	physlib_segment_find_closest_point(*centre, ends[0].value, ends[1].value, nearest);
	float const radius = capsule->radius + sphere->radius;
	__m128 const offset = _mm_sub_ps(nearest, *centre);
	__m128 const squares = _mm_mul_ps(offset, offset);
	float distance_squared;
	_mm_store_ss(&distance_squared, _mm_add_ss(_mm_shuffle_ps(squares, squares, k_shuffle_splat_z),
		_mm_add_ss(_mm_shuffle_ps(squares, squares, k_shuffle_splat_y), squares)));
	if (distance_squared < radius * radius)
	{
		collector->add_pair(sphere_body, capsule_body);
	}
	physlib_timer_try_append("Et");
}
