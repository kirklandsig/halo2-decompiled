// @flags /O2 /GL- /GX
// Finds up to three contacts between two capsules. Each is a line segment with a radius. The agent for the pair keeps
// the contact IDs from one step to the next.
// Start with physlib_capsule_segment_find_contacts for the geometry. It also tests a capsule against a segment
// with a radius, such as the edge of a triangle. physlib_capsule_capsule_agent_update keeps the IDs.

#include "physlib_segment_closest_points.h"
#include "physlib_shape_type_names.h"
#include "physlib_bounded_pair_agent.h"
#include "array_construction.h"
#include "physlib_growable_array.h"
#include "physlib_timer_marks.h"
#include <math.h>
#include <xmmintrin.h>
#include "physlib_capsule_capsule_contacts.h"
#include "physlib_default_construction.h"
#include "physlib_query_transform.h"
#include "physlib_shuffle_orders.h"
#include "sphere_box_contact.h"
#include "physlib_closest_hit_collector.h"
#include "physlib_virtual_methods.h"

enum
{
	k_capsule_contact_slot_count = 3
};

// The endpoint flags of physlib_segment_closest_points.h tell which segment ends the closest points were clamped
// to, after any axis reversal. The two masks select both starts or both ends.
#define k_clamp_flag_none 0
#define k_clamp_mask_starts (k_first_segment_start_flag | k_second_segment_start_flag)
#define k_clamp_mask_ends (k_first_segment_end_flag | k_second_segment_end_flag)

// Below this squared distance (2^-23) the offset between two closest points is too short to give a normal.
// At exactly this value the primary contact uses the offset, but an end contact reuses the primary normal.
#define k_minimum_normal_distance_squared 1.192092896e-07f
// Squared sine cutoff at or below which nearly parallel segments are also checked for end contacts.
#define k_parallel_sine_squared_limit 0.2f

struct s_physlib_capsule_segment_body;
struct s_physlib_capsule_capsule_results;

class c_physlib_capsule_capsule_agent : public c_physlib_agent_with_contact_manager
{
public:
	PHYSLIB_REFERENCED_NEW(k_physlib_pair_agent_memory_class)

	// Contact IDs assigned by the contact manager; unused slots hold k_physlib_contact_id_none.
	unsigned short contact_ids[k_capsule_contact_slot_count];

	c_physlib_capsule_capsule_agent(long contact_manager_) : c_physlib_agent_with_contact_manager(contact_manager_)
	{
		contact_ids[0] = k_physlib_contact_id_none;
		contact_ids[1] = k_physlib_contact_id_none;
		contact_ids[2] = k_physlib_contact_id_none;
	}

	void physlib_capsule_capsule_agent_update(s_physlib_capsule_segment_body const *first_body,
		s_physlib_capsule_segment_body const *second_body, s_physlib_contact_query_input const *input,
		s_physlib_capsule_capsule_results *results);

	PHYSLIB_AGENT_METHODS
};

// Creates a capsule-capsule agent with all three contact slots unused.
// Both bodies and the query input are ignored.
// @retail 0x2f28b0
c_physlib_capsule_capsule_agent *__cdecl physlib_capsule_capsule_agent_create(long first_side, long second_side, long input, long contact_manager)
{
	return new c_physlib_capsule_capsule_agent(contact_manager);
}

static __declspec(align(16)) const unsigned long g_physlib_vector_sign_mask[4] =
{
	k_physlib_float_sign_mask, k_physlib_float_sign_mask,
	k_physlib_float_sign_mask, k_physlib_float_sign_mask
};

// Transforms a point from body space to world space.
inline __m128 physlib_capsule_segment_place_point(c_query_transform const *frame, __m128 const *point)
{
	__m128 local_point = *point;
	__m128 const *axes = frame->axes;
	__m128 z = _mm_add_ps(_mm_mul_ps(axes[2], _mm_shuffle_ps(local_point, local_point, k_shuffle_splat_z)), frame->position);
	__m128 y = _mm_mul_ps(axes[1], _mm_shuffle_ps(local_point, local_point, k_shuffle_splat_y));
	__m128 x = _mm_mul_ps(axes[0], _mm_shuffle_ps(local_point, local_point, k_shuffle_splat_x));
	return _mm_add_ps(_mm_add_ps(x, y), z);
}

struct s_physlib_capsule_segment_shape
{
	void const *table;
	long reference_data; // Block size, name flag and reference count.
	long user_value;
	float radius;
	__m128 ends[k_capsule_endpoint_count];
};

// The key identifies the part of the body involved in the query.
struct s_physlib_capsule_segment_body
{
	s_physlib_capsule_segment_shape const *shape;
	long key;
	s_physlib_query_placement const *placement;
};

// A contact found: its point and its normal. The fourth term of the point is the separation, negative when
// the shapes overlap. Before the search it holds how far away a contact still counts, and it keeps that value
// when no contact is found. The last 16 bytes are the ID and padding of s_physlib_agent_contact_point, which
// nothing here reads or writes.
struct s_physlib_capsule_segment_contact
{
	__m128 point;
	__m128 normal;
	__m128 unused_id_and_padding;
};

// The fourth component of the saved point holds the separation.
struct s_physlib_capsule_capsule_kept_contact
{
	__m128 point;
	__m128 normal;
	unsigned short id;
};

PHYSLIB_GROWABLE_ARRAY_ALIGNED(s_physlib_capsule_capsule_kept_contacts, s_physlib_capsule_capsule_kept_contact);

struct s_physlib_capsule_capsule_results
{
	s_physlib_capsule_capsule_kept_contacts *contacts;
};

// The pair's contact manager assigns IDs and takes them back when contacts expire.
class c_physlib_capsule_capsule_contact_owner
{
public:
	virtual void destructor_slot() {}
	virtual unsigned short add_contact(void const *first_body, void const *second_body, void const *input, s_physlib_capsule_segment_contact *point) { return 0; }
	virtual void release_id(unsigned short id) {}
};

// The first component receives the sum of x, y and z.
inline __m128 physlib_capsule_segment_sum_xyz(__m128 const &vector)
{
	__m128 const *terms = &vector;
	return _mm_add_ss(_mm_shuffle_ps(*terms, *terms, k_shuffle_splat_z), _mm_add_ss(_mm_shuffle_ps(*terms, *terms, k_shuffle_splat_y), *terms));
}

// The dot product ignores the fourth component.
inline float physlib_capsule_segment_dot(__m128 const &a, __m128 const &b)
{
	float result;
	_mm_store_ss(&result, physlib_capsule_segment_sum_xyz(_mm_mul_ps(a, b)));
	return result;
}

// Copies one number into all four lanes.
inline __m128 physlib_capsule_segment_splat(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_shuffle_splat_x);
}

// Multiplies all four components by the same factor.
inline __m128 physlib_capsule_segment_scale(float scale, __m128 const &vector)
{
	return _mm_mul_ps(physlib_capsule_segment_splat(scale), vector);
}

// Scales a vector to unit length, with an estimate of the inverse length refined by one Newton step.
__forceinline void physlib_capsule_segment_normalize(__m128 &vector)
{
	__m128 const normal = vector;
	__m128 const sum = physlib_capsule_segment_sum_xyz(_mm_mul_ps(normal, normal));
	__m128 const inverse = _mm_rsqrt_ss(sum);
	__m128 const correction = _mm_sub_ss(_mm_set_ss(3.0f), _mm_mul_ss(_mm_mul_ss(sum, inverse), inverse));
	__m128 const scale = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), inverse), correction);
	vector = _mm_mul_ps(_mm_shuffle_ps(scale, scale, k_shuffle_splat_x), normal);
}

// Finds contacts between the capsule and the supplied segment with its radius.
// Each slot starts with a separation limit in the fourth component of its point.
// A closer contact replaces the slot. Otherwise the slot stays unchanged.
// The closest points on the two segments give the first contact. Only if it improves slot 0
// can nearly parallel segments give two more contacts near their ends.
// The normal usually points from the supplied segment toward the capsule, placing the contact
// on the surface around the supplied segment.
__forceinline void physlib_capsule_segment_find_contacts(s_physlib_capsule_segment_body const *body, __m128 const *segment, float radius, s_physlib_capsule_segment_contact *points)
{
	// Transform the capsule endpoints into world space and align the axis with the supplied segment.
	s_physlib_capsule_segment_shape const *capsule = body->shape;
	__m128 ends[k_capsule_endpoint_count];
	{
		c_query_transform const *frame = &body->placement->transform;
		__m128 const *end = capsule->ends;
		__m128 *placed = ends;
		for (int count = k_capsule_endpoint_count; count != 0; count--)
		{
			*placed = physlib_capsule_segment_place_point(frame, end);
			placed++;
			end++;
		}
	}
	__m128 direction = _mm_sub_ps(ends[1], ends[0]);
	__m128 const other_start = segment[0];
	__m128 other_direction = _mm_sub_ps(segment[1], other_start);
	float signed_direction_dot = physlib_capsule_segment_dot(direction, other_direction);
	float direction_dot = signed_direction_dot;
	// Reverse the capsule axis if necessary so the two starts correspond.
	if (signed_direction_dot < 0.0f)
	{
		direction_dot = -signed_direction_dot;
		direction = _mm_xor_ps(direction, *(__m128 const *)g_physlib_vector_sign_mask);
		__m128 const swapped = ends[0];
		ends[0] = ends[1];
		ends[1] = swapped;
	}

	// Find the closest points on the two finite segments and record which endpoints were clamped.
	__m128 const offset = _mm_sub_ps(other_start, ends[0]);
	float offset_along = physlib_capsule_segment_dot(direction, offset);
	float offset_along_other = physlib_capsule_segment_dot(other_direction, offset);
	float length_squared = physlib_capsule_segment_dot(direction, direction);
	float other_length_squared = physlib_capsule_segment_dot(other_direction, other_direction);

	float product = other_length_squared * length_squared;
	float const direction_dot_squared = direction_dot * direction_dot;
	float const determinant = (float)fabs(product - direction_dot_squared);
	float numerator = other_length_squared * offset_along - offset_along_other * direction_dot;
	float fraction;
	int clamped;
	// A zero determinant selects the capsule's end. The same end replaces an interior fraction
	// when the determinant is too small to divide by.
	if (numerator * determinant >= determinant * determinant)
	{
		fraction = 1.0f;
		clamped = k_first_segment_end_flag;
	}
	else if (numerator <= 0.0f)
	{
		fraction = 0.0f;
		clamped = k_first_segment_start_flag;
	}
	else if (determinant > ((float)fabs(product) + direction_dot_squared) * k_parallel_determinant_ratio)
	{
		fraction = numerator / determinant;
		clamped = k_clamp_flag_none;
	}
	else
	{
		fraction = 1.0f;
		clamped = k_first_segment_end_flag;
	}
	float other_fraction = direction_dot * fraction - offset_along_other;
	if (other_fraction >= other_length_squared)
	{
		other_fraction = 1.0f;
		clamped = k_second_segment_end_flag;
	}
	else if (other_fraction <= 0.0f)
	{
		other_fraction = 0.0f;
		clamped = k_second_segment_start_flag;
	}
	else
	{
		other_fraction = other_fraction / other_length_squared;
		goto found;
	}

	// Clamping the other point to an endpoint can change which point on the capsule is closest.
	// Project that endpoint back onto the capsule axis.
	numerator = other_fraction * direction_dot + offset_along;
	if (numerator <= 0.0f)
	{
		clamped |= k_first_segment_start_flag;
		fraction = 0.0f;
	}
	else if (numerator >= length_squared)
	{
		clamped |= k_first_segment_end_flag;
		fraction = 1.0f;
	}
	else
	{
		fraction = numerator / length_squared;
	}
found:
	// Build the primary contact if its separation is below the current limit in slot 0.
	__m128 const closest = _mm_add_ps(ends[0], physlib_capsule_segment_scale(fraction, direction));
	float const radii = radius + capsule->radius;
	float const reach = radii + points->point.m128_f32[s_physlib_closest_hit::k_physlib_hit_distance_lane];
	__m128 const other_closest = _mm_add_ps(other_start,
		physlib_capsule_segment_scale(other_fraction, other_direction));
	__m128 const between = _mm_sub_ps(closest, other_closest);
	float distance_squared = physlib_capsule_segment_dot(between, between);
	if (distance_squared < reach * reach)
	{
		float const distance = (float)sqrt(distance_squared);
		points->normal = between;
		// When the points nearly coincide, choose a normal perpendicular to the capsule axis.
		if (distance_squared < k_minimum_normal_distance_squared)
		{
			float minimum = fabsf(direction.m128_f32[0]);
			int smallest = 0;
			int second = 1;
			float const y = fabsf(direction.m128_f32[1]);
			int third = 2;
			float const z = fabsf(direction.m128_f32[2]);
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
			points->normal.m128_f32[smallest] = 0.0f;
			points->normal.m128_f32[second] = direction.m128_f32[third];
			points->normal.m128_f32[third] = -direction.m128_f32[second];
		}
		physlib_capsule_segment_normalize(points->normal);

		points->point = _mm_add_ps(closest, physlib_capsule_segment_scale(radius - distance, points->normal));
		points->point.m128_f32[s_physlib_closest_hit::k_physlib_hit_distance_lane] = distance - radii;

		// Stop here unless the segments are nearly parallel; otherwise look for up to two end contacts.
		if (determinant > product * k_parallel_sine_squared_limit)
		{
			return;
		}
		float const inverse_product = 1.0f / product;
		float const inverse_length_squared = other_length_squared * inverse_product;
		float const other_inverse_length_squared = inverse_product * length_squared;
		s_physlib_capsule_segment_contact *point = points + 1;
		int end = 0;
		int endpoint_mask = k_clamp_mask_starts;
		__m128 end_point = ends[0];
		__m128 other_end_point = segment[0];
		float other_projection = -offset_along_other;
		float projection = offset_along;
		// Slot 1 belongs to the two starts and slot 2 to the two ends, even when a pass finds nothing.
		// Skip a pair if the primary contact already uses either endpoint.
		for (; ;)
		{
			if ((clamped & endpoint_mask) == 0)
			{
				// If one endpoint lies beside the other segment, move its partner along that segment to face it.
				// If both do, make the shorter move. Skip the pair if an endpoint lies past the far end of the
				// other segment.
				if (other_projection > 0.0f)
				{
					if (other_projection > other_length_squared)
					{
						goto next;
					}
					if (projection > 0.0f)
					{
						if (projection > length_squared)
						{
							goto next;
						}
						if (other_projection * other_projection * other_inverse_length_squared >
							projection * projection * inverse_length_squared)
						{
							end_point = _mm_add_ps(end_point,
								physlib_capsule_segment_scale(inverse_length_squared * projection, direction));
						}
						else
						{
							other_end_point = _mm_add_ps(other_end_point,
								physlib_capsule_segment_scale(other_projection * other_inverse_length_squared, other_direction));
						}
					}
					else
					{
						other_end_point = _mm_add_ps(other_end_point,
							physlib_capsule_segment_scale(other_projection * other_inverse_length_squared, other_direction));
					}
				}
				else if (projection > 0.0f)
				{
					if (projection > length_squared)
					{
						goto next;
					}
					end_point = _mm_add_ps(end_point,
						physlib_capsule_segment_scale(inverse_length_squared * projection, direction));
				}
				// Record this end contact if the projected end pair lies within reach.
				{
					float const end_radii = radius + capsule->radius;
					__m128 const end_between = _mm_sub_ps(end_point, other_end_point);
					float const end_reach = end_radii + point->point.m128_f32[s_physlib_closest_hit::k_physlib_hit_distance_lane];
					float end_distance_squared = physlib_capsule_segment_dot(end_between, end_between);
					if (end_distance_squared < end_reach * end_reach)
					{
						float const end_distance = (float)sqrt(end_distance_squared);
						point->normal = end_between;
						if (end_distance_squared > k_minimum_normal_distance_squared)
						{
							physlib_capsule_segment_normalize(point->normal);
						}
						else
						{
							point->normal = points->normal;
						}
						point->point = _mm_add_ps(end_point, physlib_capsule_segment_scale(radius - end_distance, point->normal));
						point->point.m128_f32[s_physlib_closest_hit::k_physlib_hit_distance_lane] = end_distance - end_radii;
					}
				}
			}
		next:
			if (end == 1)
			{
				break;
			}
			// Flip both directions to test the far endpoints on the second pass.
			end_point = ends[1];
			other_end_point = segment[1];
			other_projection = other_length_squared - other_projection - direction_dot;
			direction = _mm_xor_ps(direction, *(__m128 const *)g_physlib_vector_sign_mask);
			other_direction = _mm_xor_ps(other_direction, *(__m128 const *)g_physlib_vector_sign_mask);
			projection = length_squared - projection - direction_dot;
			point++;
			end++;
			endpoint_mask = k_clamp_mask_ends;
		}
	}
}

// Finds up to three contacts with a segment whose endpoints are in world space.
// Each slot's fourth point component starts as its separation limit. A closer contact replaces it.
// The triangle agent reuses the slots across edges. Only an improvement in slot 0 permits end contacts.
// @retail 0x2f28f0
void __cdecl physlib_capsule_segment_get_contacts(s_physlib_capsule_segment_body const *body, __m128 const *segment, float radius, s_physlib_capsule_segment_contact *points)
{
	physlib_capsule_segment_find_contacts(body, segment, radius, points);
}

// Finds contacts between the two capsules and appends those with a contact ID to the results.
// The contact manager assigns IDs to new contacts. Each slot keeps its ID while its separation
// stays strictly below the tolerance and releases it otherwise.
// @retail 0x2f3030
void c_physlib_capsule_capsule_agent::physlib_capsule_capsule_agent_update(
	s_physlib_capsule_segment_body const *first_body, s_physlib_capsule_segment_body const *second_body,
	s_physlib_contact_query_input const *input, s_physlib_capsule_capsule_results *results)
{
	physlib_timer_try_append("TtCapsCaps");
	s_physlib_capsule_segment_shape const *capsule = second_body->shape;
	s_physlib_capsule_segment_contact points[k_capsule_contact_slot_count];
	// Untouched slots stay exactly at the separation limit.
	float const tolerance = input->tolerance;
	points[0].point.m128_f32[s_physlib_closest_hit::k_physlib_hit_distance_lane] = tolerance;
	points[1].point.m128_f32[s_physlib_closest_hit::k_physlib_hit_distance_lane] = tolerance;
	points[2].point.m128_f32[s_physlib_closest_hit::k_physlib_hit_distance_lane] = tolerance;
	// The contact test needs the second capsule's endpoints in world space.
	{
		__m128 segment[k_capsule_endpoint_count];
		// The original array construction calls an empty constructor for each endpoint.
		vector_constructor_iterator(segment, sizeof(__m128), k_capsule_endpoint_count, physlib_noop_constructor);
		{
			c_query_transform const *frame = &second_body->placement->transform;
			__m128 const *end = capsule->ends;
			__m128 *placed = segment;
			for (int count = k_capsule_endpoint_count; count != 0; count--)
			{
				*placed = physlib_capsule_segment_place_point(frame, end);
				placed++;
				end++;
			}
		}
		physlib_capsule_segment_find_contacts(first_body, segment, capsule->radius, points);
	}
	s_physlib_capsule_segment_contact *point = points;
	unsigned short *id = contact_ids;
	for (int count = k_capsule_contact_slot_count; count != 0; count--)
	{
		if (point->point.m128_f32[s_physlib_closest_hit::k_physlib_hit_distance_lane] < input->tolerance)
		{
			// Only new contacts need the manager's approval.
			if (*id == k_physlib_contact_id_none)
			{
				*id = ((c_physlib_capsule_capsule_contact_owner *)contact_manager)->add_contact(
					first_body, second_body, input, point);
				if (*id == k_physlib_contact_id_none)
				{
					goto next;
				}
			}
			{
				s_physlib_capsule_capsule_kept_contact &kept = results->contacts->next_slot();
				kept.point = point->point;
				kept.normal = point->normal;
				kept.id = *id;
			}
		}
		else if (*id != k_physlib_contact_id_none)
		{
			((c_physlib_capsule_capsule_contact_owner *)contact_manager)->release_id(*id);
			*id = k_physlib_contact_id_none;
		}
	next:
		id++;
		point++;
	}
	physlib_timer_try_append("Et");
}

#include "pair_agent_base.h"
#include "physlib_capsule_capsule_queries.h"
#include "physlib_capsule_triangle.h"

// The agent's virtual functions, in the order of the original's table. The matching build leaves them out.
// The arguments are the overlap test, the closest points, the cast along a path, the contact update, the cleanup
// and the filter change, which does nothing.
DEFINE_PHYSLIB_AGENT_METHODS(c_physlib_capsule_capsule_agent,
	((c_physlib_capsule_capsule_overlap_view *)this)->physlib_capsule_capsule_agent_penetrations(a, b, input,
	collector),
	((c_physlib_capsule_capsule_closest_view *)this)->physlib_capsule_capsule_agent_closest(a, b, input, collector),
	((c_physlib_pair_cast_agent *)this)->physlib_pair_agent_linear_cast(a, b, input, collector, start_collector),
	physlib_capsule_capsule_agent_update((s_physlib_capsule_segment_body const *)a,
	(s_physlib_capsule_segment_body const *)b,
		(s_physlib_contact_query_input const *)input, (s_physlib_capsule_capsule_results *)output),
	((c_physlib_three_contact_view *)this)->physlib_three_contact_agent_cleanup(),
	((c_physlib_pair_cast_agent *)this)->ignore_filter_change(a, b, context))
