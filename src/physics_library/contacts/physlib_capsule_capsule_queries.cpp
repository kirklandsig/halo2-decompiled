// @flags /O2 /GL-
// The closest points and the overlap test of two capsules.
// Both compare the distance between the two finite segments with the sum of their radii. The closest points
// query includes gaps up to the tolerance. The overlap query excludes even exact tangency.
// A capsule is a line segment thickened by its radius, with round ends.
// Start with physlib_capsule_capsule_report_contact for the closest points or
// physlib_capsule_capsule_penetrations for overlap.
// Each query records start and end times when the timing buffer has room.

#include "physlib_shuffle_orders.h"
#include "physlib_collection_queries.h"
#include "physlib_segment_closest_points.h"
#include "physlib_shape_type_names.h"
#include "physlib_timer_marks.h"
#include <math.h>
#include <xmmintrin.h>
#include "physlib_capsule_capsule_queries.h"
#include "physlib_query_transform.h"

// Use the cross product as the normal only when its squared length exceeds 2^-23.
#define k_minimum_cross_length_squared 1.192092896e-07f

static __declspec(align(16)) const unsigned long g_physlib_vector_sign_mask[4] =
{
	k_physlib_float_sign_bit_mask, k_physlib_float_sign_bit_mask,
	k_physlib_float_sign_bit_mask, k_physlib_float_sign_bit_mask
};

// Transforms a point from body space to world space as c_transformed_point::transform does.
// k_shuffle_splat_x, k_shuffle_splat_y and k_shuffle_splat_z repeat x, y and z respectively in all four lanes.
inline __m128 physlib_capsule_capsule_place_point(c_query_transform const *transform, __m128 const *point)
{
	__m128 local_point = *point;
	__m128 z = _mm_add_ps(_mm_mul_ps(transform->axes[2], _mm_shuffle_ps(local_point, local_point, k_shuffle_splat_z)), transform->position);
	__m128 y = _mm_mul_ps(transform->axes[1], _mm_shuffle_ps(local_point, local_point, k_shuffle_splat_y));
	__m128 x = _mm_mul_ps(transform->axes[0], _mm_shuffle_ps(local_point, local_point, k_shuffle_splat_x));
	return _mm_add_ps(_mm_add_ps(x, y), z);
}

struct s_physlib_capsule_capsule_shape
{
	void const *table;
	long reference_data; // Block size, name flag and reference count.
	long user_value;
	float radius;
	__m128 ends[k_capsule_endpoint_count];
};

// The key identifies the part of the parent body involved in the query.
struct s_physlib_capsule_capsule_body
{
	s_physlib_capsule_capsule_shape const *shape;
	long key;
	s_physlib_query_placement const *placement;
	s_physlib_capsule_capsule_body const *parent;
};

class c_physlib_capsule_capsule_overlap_collector
{
public:
	virtual void destructor_slot() {}
	virtual void add_pair(void const *first_body, void const *second_body) {}
};

// The fourth component of the contact point holds the separation, negative for overlap. The collector reads the
// record as s_physlib_collision_point.
struct s_physlib_capsule_capsule_contact
{
	__m128 point;
	__m128 normal;
	void const *body_a;
	void const *body_b;
};

class c_physlib_capsule_capsule_collector
{
public:
	virtual void destructor_slot() {}
	virtual void add_contact(s_physlib_capsule_capsule_contact const *contact) {}
};

// Computes the cross product using x, y and z. k_shuffle_yzx and k_shuffle_zxy put those components
// in y, z, x order and z, x, y order respectively. Both leave the fourth component in place.
inline __m128 physlib_capsule_capsule_cross(__m128 a, __m128 b)
{
	__m128 b_yzx = _mm_shuffle_ps(b, b, k_shuffle_yzx);
	__m128 b_zxy = _mm_shuffle_ps(b, b, k_shuffle_zxy);
	__m128 a_zxy = _mm_shuffle_ps(a, a, k_shuffle_zxy);
	__m128 a_yzx = _mm_shuffle_ps(a, a, k_shuffle_yzx);
	__m128 second = _mm_mul_ps(a_zxy, b_yzx);
	return _mm_sub_ps(_mm_mul_ps(a_yzx, b_zxy), second);
}

// The first component receives the sum of x, y and z.
inline __m128 physlib_capsule_capsule_sum_xyz(__m128 const &vector)
{
	return _mm_add_ss(_mm_shuffle_ps(vector, vector, k_shuffle_splat_z), _mm_add_ss(_mm_shuffle_ps(vector, vector, k_shuffle_splat_y), vector));
}

// The dot product ignores the fourth component.
inline float physlib_capsule_capsule_dot(__m128 const &a, __m128 const &b)
{
	float result;
	_mm_store_ss(&result, physlib_capsule_capsule_sum_xyz(_mm_mul_ps(a, b)));
	return result;
}

// Copies the scalar into all four lanes for vector multiplication.
inline __m128 physlib_capsule_capsule_splat(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_shuffle_splat_x);
}

// Reports the closest contact of two capsules when the gap is at most the input tolerance.
// The point lies on the second capsule and the normal points from there toward the first.
// If a closest point is an endpoint, the normal follows the offset between the two closest points.
// If both are interior, it follows the cross product of the two axes. If the offset is zero or the
// cross product too short, the normal is perpendicular to the first axis and can point either way.
__forceinline void physlib_capsule_capsule_report_contact(void const *first_body, void const *second_body, void const *input, void *collector)
{
	physlib_timer_try_append("TtCapsCaps");
	s_physlib_capsule_capsule_body const *side_a = (s_physlib_capsule_capsule_body const *)first_body;
	s_physlib_capsule_capsule_body const *side_b = (s_physlib_capsule_capsule_body const *)second_body;
	s_physlib_capsule_capsule_shape const *capsule_a = side_a->shape;
	s_physlib_capsule_capsule_shape const *capsule_b = side_b->shape;
	c_physlib_capsule_capsule_collector *contacts = (c_physlib_capsule_capsule_collector *)collector;
	// The locals are grouped in two structs to match the original's code.
	struct query_head
	{
		__m128 direction_a;
		s_physlib_capsule_capsule_contact contact;
	};
	struct query_tail
	{
		__m128 direction_b;
		s_physlib_segment_closest_points closest;
		__m128 ends_a[k_capsule_endpoint_count];
		__m128 ends_b[k_capsule_endpoint_count];
	};
	query_head head;
	query_tail tail;
	__m128 (&ends_a)[k_capsule_endpoint_count] = tail.ends_a;
	__m128 (&ends_b)[k_capsule_endpoint_count] = tail.ends_b;
	s_physlib_segment_closest_points &closest = tail.closest;
	head.contact.body_a = first_body;
	head.contact.body_b = second_body;

	// Transform both capsules' endpoints into world space and find the closest segment points.
	{
		c_query_transform const *frame = &side_a->placement->transform;
		__m128 const *end = capsule_a->ends;
		__m128 *placed = ends_a;
		for (int count = k_capsule_endpoint_count; count != 0; count--)
		{
			*placed = physlib_capsule_capsule_place_point(frame, end);
			placed++;
			end++;
		}
	}
	{
		__m128 const *end = capsule_b->ends;
		c_query_transform const *frame = &side_b->placement->transform;
		__m128 *placed = ends_b;
		for (int count = k_capsule_endpoint_count; count != 0; count--)
		{
			*placed = physlib_capsule_capsule_place_point(frame, end);
			placed++;
			end++;
		}
	}
	head.direction_a = _mm_sub_ps(ends_a[1], ends_a[0]);
	tail.direction_b = _mm_sub_ps(ends_b[1], ends_b[0]);
	int const clamped = physlib_segments_find_closest_points(
		&ends_a[0], &head.direction_a, &ends_b[0], &tail.direction_b, &closest);

	// Skip the pair if the segment distance exceeds the combined radii plus tolerance.
	float const radius = capsule_a->radius + capsule_b->radius;
	float const reach = radius + ((s_physlib_contact_query_input const *)input)->tolerance;
	// The negated comparison also admits a NaN distance.
	if (!(closest.distance_squared > reach * reach))
	{
		// Choose the contact normal from the endpoint offset, the axis cross product, or a vector perpendicular to the first axis.
		float const distance = (float)sqrt(closest.distance_squared);
		if (clamped != 0)
		{
			if (closest.distance_squared > 0.0f)
			{
				head.contact.normal = closest.offset;
				goto normalize;
			}
		}
		else
		{
			__m128 across = physlib_capsule_capsule_cross(head.direction_a, tail.direction_b);
			float length_squared = physlib_capsule_capsule_dot(across, across);
			if (length_squared > k_minimum_cross_length_squared)
			{
				// Choose the sign that points from the second segment toward the first.
				float along = physlib_capsule_capsule_dot(across, closest.offset);
				if (along < 0.0f)
				{
					across = _mm_xor_ps(across, *(__m128 const *)g_physlib_vector_sign_mask);
				}
				head.contact.normal = across;
				goto normalize;
			}
		}
		{
			int smallest = 0;
			int second = 1;
			int third = 2;
			// Drop the smallest absolute component and turn the other two through a right angle. Written this way to
			// match the original's code.
			double const &x = (float)fabs(head.direction_a.m128_f32[0]);
			float minimum = x;
			float const y = (float)fabs(head.direction_a.m128_f32[1]);
			float const z = (float)fabs(head.direction_a.m128_f32[2]);
			if (y < minimum)
			{
				second = 0;
				minimum = y;
				smallest = 1;
			}
			if (z < minimum)
			{
				third = smallest;
				smallest = 2;
			}
			head.contact.normal.m128_f32[smallest] = 0.0f;
			head.contact.normal.m128_f32[second] = head.direction_a.m128_f32[third];
			head.contact.normal.m128_f32[third] = -head.direction_a.m128_f32[second];
		}
normalize:
		// Normalize the contact normal, place the contact on the second capsule, and report it.
		{
			__m128 const normal = head.contact.normal;
			__m128 const sum = physlib_capsule_capsule_sum_xyz(_mm_mul_ps(normal, normal));
			__m128 const inverse = _mm_rsqrt_ss(sum);
			__m128 const correction = _mm_sub_ss(_mm_set_ss(3.0f), _mm_mul_ss(_mm_mul_ss(sum, inverse), inverse));
			__m128 const scale = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), inverse), correction);
			head.contact.normal = _mm_mul_ps(_mm_shuffle_ps(scale, scale, k_shuffle_splat_x), normal);
		}
		head.contact.point = _mm_add_ps(closest.first_point,
			_mm_mul_ps(physlib_capsule_capsule_splat(capsule_b->radius - distance), head.contact.normal));
		head.contact.point.m128_f32[3] = distance - radius;
		contacts->add_contact(&head.contact);
	}
	physlib_timer_try_append("Et");
}

// Reports the closest contact on the second capsule when the gap is at most the input tolerance.
// The agent's own state is not used.
// @retail 0x2f3920
void c_physlib_capsule_capsule_closest_view::physlib_capsule_capsule_agent_closest(void const *first_body, void const *second_body, void const *input, void *collector)
{
	physlib_capsule_capsule_report_contact(first_body, second_body, input, collector);
}

// Reports the closest contact on the second capsule when the gap is at most the input tolerance.
// The dispatcher calls this function without creating an agent.
// @retail 0x2f3d00
void __cdecl physlib_capsule_capsule_closest_points(void const *first_body, void const *second_body, void const *input, void *collector)
{
	physlib_capsule_capsule_report_contact(first_body, second_body, input, collector);
}

// The second capsule's world positions come first to match the original's code.
struct s_physlib_capsule_capsule_world_ends
{
	__m128 side_b[k_capsule_endpoint_count];
	__m128 side_a[k_capsule_endpoint_count];
};

// Reports the pair to the collector when the segments are closer than the sum of the radii.
// @retail 0x2f40e0
void __cdecl physlib_capsule_capsule_penetrations(void const *first_body, void const *second_body, void const *input, void *collector)
{
	physlib_timer_try_append("TtCapsCaps");
	s_physlib_capsule_capsule_body const *side_a = (s_physlib_capsule_capsule_body const *)first_body;
	s_physlib_capsule_capsule_body const *side_b = (s_physlib_capsule_capsule_body const *)second_body;
	s_physlib_capsule_capsule_shape const *capsule_a = side_a->shape;
	s_physlib_capsule_capsule_shape const *capsule_b = side_b->shape;
	s_physlib_capsule_capsule_world_ends ends;
	{
		c_query_transform const *frame = &side_a->placement->transform;
		__m128 const *end = capsule_a->ends;
		__m128 *placed = ends.side_a;
		for (int count = k_capsule_endpoint_count; count != 0; count--)
		{
			*placed = physlib_capsule_capsule_place_point(frame, end);
			placed++;
			end++;
		}
	}
	{
		c_query_transform const *frame = &side_b->placement->transform;
		__m128 const *end = capsule_b->ends;
		__m128 *placed = ends.side_b;
		for (int count = k_capsule_endpoint_count; count != 0; count--)
		{
			*placed = physlib_capsule_capsule_place_point(frame, end);
			placed++;
			end++;
		}
	}
	__m128 direction_a = _mm_sub_ps(ends.side_a[1], ends.side_a[0]);
	__m128 direction_b = _mm_sub_ps(ends.side_b[1], ends.side_b[0]);
	s_physlib_segment_closest_points closest;
	physlib_segments_find_closest_points(&ends.side_a[0], &direction_a, &ends.side_b[0], &direction_b, &closest);
	float radius = capsule_b->radius + capsule_a->radius;
	if (closest.distance_squared < radius * radius)
	{
		((c_physlib_capsule_capsule_overlap_collector *)collector)->add_pair(first_body, second_body);
	}
	physlib_timer_try_append("Et");
}
