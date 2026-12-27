// @flags /O2 /GL-
// Havok's convex collision agents use these functions to add, update and clear points in a contact manifold,
// the points a pair of bodies keeps between steps.
// Start at havok_contact_manifold_insert, below. A new contact updates a nearby point or asks the owner
// for an ID. A full manifold keeps a spread of points across the contact area and returns unused IDs.

#include "havok_matrix_compare.h"
#include "havok_shape_type_names.h"
#include <xmmintrin.h>
#include "single_contact_pair.h"
#include "havok_convex_pair.h"
#include "havok_contact_manifold_insertion.h"
#include "havok_query_transform.h"

#define k_contact_normal_match_tolerance 0.1f
#define k_finite_float_id_high_bits 0x3f000000

enum
{
	k_manifold_reduction_point_count = 5
};

// Returns the squared length of the first three components.
// The fourth lane carries a weight, ID or distance and does not contribute to the length.
inline float havok_manifold_length_squared(__m128 vector)
{
	__m128 squares = _mm_mul_ps(vector, vector);
	float result;
	_mm_store_ss(&result, _mm_add_ss(_mm_shuffle_ps(squares, squares, k_havok_splat_z),
		_mm_add_ss(_mm_shuffle_ps(squares, squares, k_havok_splat_y), squares)));
	return result;
}

inline __m128 havok_manifold_cross3(__m128 const &first, __m128 const &second)
{
	return _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(first, first, _MM_SHUFFLE(3, 0, 2, 1)),
			_mm_shuffle_ps(second, second, _MM_SHUFFLE(3, 1, 0, 2))),
		_mm_mul_ps(_mm_shuffle_ps(first, first, _MM_SHUFFLE(3, 1, 0, 2)),
			_mm_shuffle_ps(second, second, _MM_SHUFFLE(3, 0, 2, 1))));
}

// Reduces an overfull manifold to points spread across the contact area and returns discarded IDs to the owner.
// Picks two widely separated points, then the point farthest from their line and the point farthest from that
// choice. Coincident or collinear points can leave fewer selections than the manifold holds.
// @retail 0x302a10
int __cdecl havok_contact_manifold_reduce(s_havok_contact_manifold_point **points, void *body_a, void *body_b, c_havok_manifold_contact_owner *owner)
{
	int count = k_manifold_reduction_point_count;
	bool used[k_manifold_reduction_point_count];
	for (int k = 0; k < k_manifold_reduction_point_count; k++)
	{
		used[k] = false;
	}
	int best = 0;

	// The first entry is only the starting point. The first selection is called second below.
	s_havok_contact_manifold_point const *first = points[0];
	float largest = 0.0f;
	for (int i = 0; i < k_manifold_reduction_point_count; i++)
	{
		if (!used[i] && i != best)
		{
			float distance = havok_manifold_length_squared(_mm_sub_ps(first->local_point_a, points[i]->local_point_a));
			if (distance > largest)
			{
				largest = distance;
				best = i;
			}
		}
	}
	int second_index = best;
	used[best] = true;

	// Pick the remaining point farthest from the first selection.
	largest = 0.0f;
	s_havok_contact_manifold_point const *second = points[second_index];
	for (int i = 0; i < k_manifold_reduction_point_count; i++)
	{
		if (!used[i])
		{
			float distance = havok_manifold_length_squared(_mm_sub_ps(second->local_point_a, points[i]->local_point_a));
			if (distance > largest)
			{
				largest = distance;
				best = i;
			}
		}
	}
	used[best] = true;

	// Pick the remaining point farthest from the line between the first two selections.
	int third_index = best;
	s_havok_contact_manifold_point const *third = points[best];
	__m128 edge = _mm_sub_ps(points[second_index]->local_point_a, points[third_index]->local_point_a);
	largest = 0.0f;
	for (int i = 0; i < k_manifold_reduction_point_count; i++)
	{
		if (!used[i])
		{
			// The edge length is the same for every candidate, so squared area ranks them by distance.
			float distance = havok_manifold_length_squared(havok_manifold_cross3(
				_mm_sub_ps(third->local_point_a, points[i]->local_point_a), edge));
			if (distance > largest)
			{
				largest = distance;
				best = i;
			}
		}
	}
	used[best] = true;

	// Pick the remaining point farthest from the third selection.
	s_havok_contact_manifold_point const *fourth = points[best];
	largest = 0.0f;
	for (int i = 0; i < k_manifold_reduction_point_count; i++)
	{
		if (!used[i])
		{
			float distance = havok_manifold_length_squared(_mm_sub_ps(fourth->local_point_a, points[i]->local_point_a));
			if (distance > largest)
			{
				largest = distance;
				best = i;
			}
		}
	}
	used[best] = true;

	// The last entry fills each discarded slot and must itself pass the selection test.
	for (int i = 0; i < count;)
	{
		if (!used[i])
		{
			owner->release_id(points[i]->id);
			s_havok_contact_manifold_point const *source = points[count - 1];
			s_havok_contact_manifold_point *dest = points[i];
			dest->local_point_a = source->local_point_a;
			dest->local_point_b = source->local_point_b;
			dest->normal_and_distance = source->normal_and_distance;
			used[i] = used[count - 1];
			count--;
		}
		else
		{
			i++;
		}
	}
	return count;
}

extern __declspec(align(16)) const float g_havok_interpolation_ones[4];

// The placement has the layout of s_havok_query_placement. Only the transform is passed on.
struct s_havok_contact_body_frame
{
	__m128 previous_position;
	__m128 current_position;
	char transform[0x40];
};

struct s_havok_contact_body
{
	void const *shape;
	long key;
	s_havok_contact_body_frame const *placement;
};

// The first two settings in s_havok_collision_step_settings control caching and point matching.
struct s_havok_contact_merge_tolerance
{
	bool can_cache_separation;
	char pad01[3];
	float contact_merge_distance;
};

struct s_havok_contact_merge_input
{
	char unknown0[0xc];
	s_havok_contact_merge_tolerance const *tolerances;
};

// Updates a matching point or asks the owner to register a new one. Among points whose normals
// differ by a vector shorter than 0.1, the nearest within the merge distance keeps its ID.
// The owner can reject a new contact by returning 0xffff. A fifth accepted point triggers
// a reduction to four or fewer.
// @retail 0x302c70
void __cdecl havok_contact_manifold_insert(void const *body_a, void const *body_b, void const *input,
	s_havok_convex_contact_candidate const *candidate, c_havok_manifold_contact_owner *owner,
	s_havok_contact_manifold_point *points, int *count)
{
	// Search for an existing point within the position and normal tolerances.
	float const tolerance = ((s_havok_contact_merge_input const *)input)->tolerances->contact_merge_distance;
	float nearest_distance_squared = tolerance * tolerance;
	int found = NONE;
	int i;
	for (i = 0; i < *count; i++)
	{
		float const distance_squared = havok_manifold_length_squared(_mm_sub_ps(points[i].local_point_a, candidate->found.point));
		if (distance_squared < nearest_distance_squared)
		{
			if (havok_manifold_length_squared(_mm_sub_ps(points[i].normal_and_distance, candidate->normal.value)) <
				k_contact_normal_match_tolerance * k_contact_normal_match_tolerance)
			{
				nearest_distance_squared = distance_squared;
				found = i;
			}
		}
	}

	// Save the whole fourth component of point B, including the bits above the 16-bit ID.
	if (found >= 0)
	{
		s_havok_contact_manifold_point *point = &points[found];
		float const saved_id_lane = point->local_point_b.m128_f32[3];
		point->local_point_a = candidate->found.point;
		point->local_point_b = candidate->local_point_b;
		point->normal_and_distance = candidate->normal.value;
		point->normal_and_distance.m128_f32[3] = candidate->found.distance;
		point->local_point_a.m128_f32[3] = candidate->found.weight;
		point->local_point_b.m128_f32[3] = saved_id_lane;
		return;
	}

	// Transform the new point to world space, blend between both sides and register it with the owner.
	s_havok_contact_manifold_point spare;
	s_havok_contact_manifold_point *slot = i < k_havok_pair_manifold_capacity ? &points[i] : &spare;
	slot->local_point_a = candidate->found.point;
	slot->local_point_b = candidate->local_point_b;
	slot->normal_and_distance = candidate->normal.value;
	slot->local_point_a.m128_f32[3] = candidate->found.weight;
	slot->normal_and_distance.m128_f32[3] = candidate->found.distance;
	void const *frame_b = ((s_havok_contact_body const *)body_b)->placement->transform;
	void const *frame_a = ((s_havok_contact_body const *)body_a)->placement->transform;
	c_transformed_point on_a;
	on_a.transform(frame_a, &slot->local_point_a);
	c_transformed_point on_b;
	on_b.transform(frame_b, &slot->local_point_b);
	float const fraction = candidate->found.weight;
	__m128 const scale = _mm_set_ss(fraction);
	__m128 const splat = _mm_shuffle_ps(scale, scale, k_havok_splat_x);
	s_havok_manifold_contact_request contact;
	contact.position = _mm_add_ps(
		_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_havok_interpolation_ones, splat), on_b.value),
		_mm_mul_ps(splat, on_a.value));
	contact.position.m128_f32[3] = slot->normal_and_distance.m128_f32[3];
	contact.normal = slot->normal_and_distance;
	unsigned short const id = owner->add_contact(body_a, body_b, input, &contact);

	// Store the accepted ID and reduce the manifold when a fifth point arrives.
	if (id != k_havok_contact_id_none)
	{
		// The high bits of 0.5f keep the identifier lane finite when the entire vector is used in arithmetic.
		slot->id_and_float_high_bits = id | k_finite_float_id_high_bits;
		if (++*count > k_havok_pair_manifold_capacity)
		{
			s_havok_contact_manifold_point *list[k_manifold_reduction_point_count];
			list[0] = &points[0];
			list[1] = &points[1];
			list[2] = &points[2];
			list[3] = &points[3];
			list[4] = slot;
			*count = havok_contact_manifold_reduce(list, (void *)body_a, (void *)body_b, owner);
		}
	}
}

// Returns saved contact IDs to their owner from last to first and leaves the contact count at zero.
// @retail 0x3029d0
void __cdecl havok_contact_manifold_clear(s_havok_contact_manifold_point *entries, int *count, c_havok_single_contact_owner *owner)
{
	while (*count != 0)
	{
		--*count;
		owner->release_id(entries[*count].id);
	}
}
