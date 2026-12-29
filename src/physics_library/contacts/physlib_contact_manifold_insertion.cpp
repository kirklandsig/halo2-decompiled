// @flags /O2 /GL-
// The physics library's convex collision agents use these functions to add, update and clear points in a contact
// manifold, the points a pair of bodies keeps between steps.
// Start at physlib_contact_manifold_insert, below. A new contact updates a nearby point or asks the owner
// for an ID. A full manifold keeps a spread of points across the contact area and returns unused IDs.

#include "physlib_matrix_compare.h"
#include "physlib_shape_type_names.h"
#include <xmmintrin.h>
#include "single_contact_pair.h"
#include "physlib_convex_pair.h"
#include "physlib_contact_manifold_insertion.h"
#include "physlib_query_transform.h"
#include "physlib_shuffle_orders.h"
#include "physlib_world.h"

#define k_contact_normal_match_tolerance 0.1f
#define k_finite_float_id_high_bits 0x3f000000

enum
{
	k_manifold_reduction_point_count = k_physlib_pair_manifold_capacity + 1
};

// Returns the squared length of the first three components.
// The fourth lane carries a weight, ID or distance and does not contribute to the length.
inline float physlib_manifold_length_squared(__m128 vector)
{
	__m128 squares = _mm_mul_ps(vector, vector);
	float result;
	_mm_store_ss(&result, _mm_add_ss(_mm_shuffle_ps(squares, squares, k_physlib_splat_z),
		_mm_add_ss(_mm_shuffle_ps(squares, squares, k_physlib_splat_y), squares)));
	return result;
}

// Returns the cross product of the two local vectors.
inline __m128 physlib_manifold_cross3(__m128 const &first, __m128 const &second)
{
	return _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(first, first, k_shuffle_yzx),
			_mm_shuffle_ps(second, second, k_shuffle_zxy)),
		_mm_mul_ps(_mm_shuffle_ps(first, first, k_shuffle_zxy),
			_mm_shuffle_ps(second, second, k_shuffle_yzx)));
}

// Reduces an overfull manifold to points spread across the contact area and returns the new count.
// The owner gets back each discarded ID.
// Picks two widely separated points, then the point farthest from their line and the point farthest
// from that third point. Coincident or collinear points can leave fewer selections than the manifold holds.
// @retail 0x302a10
int __cdecl physlib_contact_manifold_reduce(s_physlib_contact_manifold_point **points, void *body_a, void *body_b, c_physlib_manifold_contact_owner *owner)
{
	int count = k_manifold_reduction_point_count;
	bool used[k_manifold_reduction_point_count];
	for (int k = 0; k < k_manifold_reduction_point_count; k++)
	{
		used[k] = false;
	}
	int best = 0;

	// The first selection is the point farthest from the starting point.
	s_physlib_contact_manifold_point const *starting_point = points[0];
	float largest = 0.0f;
	for (int i = 0; i < k_manifold_reduction_point_count; i++)
	{
		if (!used[i] && i != best)
		{
			float distance = physlib_manifold_length_squared(_mm_sub_ps(starting_point->local_point_a, points[i]->local_point_a));
			if (distance > largest)
			{
				largest = distance;
				best = i;
			}
		}
	}
	int first_selection_index = best;
	used[best] = true;

	// Pick the remaining point farthest from the first selection.
	largest = 0.0f;
	s_physlib_contact_manifold_point const *first_selection = points[first_selection_index];
	for (int i = 0; i < k_manifold_reduction_point_count; i++)
	{
		if (!used[i])
		{
			float distance = physlib_manifold_length_squared(_mm_sub_ps(first_selection->local_point_a, points[i]->local_point_a));
			if (distance > largest)
			{
				largest = distance;
				best = i;
			}
		}
	}
	used[best] = true;

	// Pick the remaining point farthest from the line between the first two selections.
	int second_selection_index = best;
	s_physlib_contact_manifold_point const *second_selection = points[best];
	__m128 edge = _mm_sub_ps(points[first_selection_index]->local_point_a, points[second_selection_index]->local_point_a);
	largest = 0.0f;
	for (int i = 0; i < k_manifold_reduction_point_count; i++)
	{
		if (!used[i])
		{
			// The edge length is the same for every candidate, so squared area ranks them by distance.
			float distance = physlib_manifold_length_squared(physlib_manifold_cross3(
				_mm_sub_ps(second_selection->local_point_a, points[i]->local_point_a), edge));
			if (distance > largest)
			{
				largest = distance;
				best = i;
			}
		}
	}
	used[best] = true;

	// Pick the remaining point farthest from the third selection.
	s_physlib_contact_manifold_point const *third_selection = points[best];
	largest = 0.0f;
	for (int i = 0; i < k_manifold_reduction_point_count; i++)
	{
		if (!used[i])
		{
			float distance = physlib_manifold_length_squared(_mm_sub_ps(third_selection->local_point_a, points[i]->local_point_a));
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
			s_physlib_contact_manifold_point const *source = points[count - 1];
			s_physlib_contact_manifold_point *dest = points[i];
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

extern __declspec(align(16)) const float g_physlib_interpolation_ones[4];

// The start of s_physlib_collision_step_settings, which physlib_world_construction.cpp defines. The world header
// only declares that record. contact_merge_distance is how close a new contact must be to update a saved point.
struct s_physlib_contact_merge_tolerance
{
	bool can_cache_separation;
	char pad01[3];
	float contact_merge_distance;
};

// Updates a matching point or asks the owner to register a new one. Among points whose normals
// differ by a vector shorter than 0.1, the nearest within the merge distance keeps its ID.
// The owner can reject a new contact by returning 0xffff. A fifth accepted point triggers
// a reduction to four or fewer.
// @retail 0x302c70
void __cdecl physlib_contact_manifold_insert(void const *body_a, void const *body_b, void const *input,
	s_physlib_convex_contact_candidate const *candidate, c_physlib_manifold_contact_owner *owner,
	s_physlib_contact_manifold_point *points, int *count)
{
	// Search for an existing point within the position and normal tolerances.
	float const tolerance = ((s_physlib_contact_merge_tolerance const *)
		((s_physlib_collision_input_fields const *)input)->values)->contact_merge_distance;
	float nearest_distance_squared = tolerance * tolerance;
	int found = NONE;
	int i;
	for (i = 0; i < *count; i++)
	{
		float const distance_squared = physlib_manifold_length_squared(_mm_sub_ps(points[i].local_point_a, candidate->found.point));
		if (distance_squared < nearest_distance_squared)
		{
			if (physlib_manifold_length_squared(_mm_sub_ps(points[i].normal_and_distance, candidate->normal.value)) <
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
		s_physlib_contact_manifold_point *point = &points[found];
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
	s_physlib_contact_manifold_point spare;
	s_physlib_contact_manifold_point *slot = i < k_physlib_pair_manifold_capacity ? &points[i] : &spare;
	slot->local_point_a = candidate->found.point;
	slot->local_point_b = candidate->local_point_b;
	slot->normal_and_distance = candidate->normal.value;
	slot->local_point_a.m128_f32[3] = candidate->found.weight;
	slot->normal_and_distance.m128_f32[3] = candidate->found.distance;
	c_query_transform const *frame_b = &((s_physlib_convex_query_body const *)body_b)->placement->transform;
	c_query_transform const *frame_a = &((s_physlib_convex_query_body const *)body_a)->placement->transform;
	c_transformed_point on_a;
	on_a.transform(frame_a, &slot->local_point_a);
	c_transformed_point on_b;
	on_b.transform(frame_b, &slot->local_point_b);
	float const fraction = candidate->found.weight;
	__m128 const scale = _mm_set_ss(fraction);
	__m128 const splat = _mm_shuffle_ps(scale, scale, k_physlib_splat_x);
	s_physlib_manifold_contact_request contact;
	contact.position = _mm_add_ps(
		_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_physlib_interpolation_ones, splat), on_b.value),
		_mm_mul_ps(splat, on_a.value));
	contact.position.m128_f32[3] = slot->normal_and_distance.m128_f32[3];
	contact.normal = slot->normal_and_distance;
	unsigned short const id = owner->add_contact(body_a, body_b, input, &contact);

	// Store the accepted ID and reduce the manifold when a fifth point arrives.
	if (id != k_physlib_contact_id_none)
	{
		// The high bits of 0.5f keep the identifier lane finite when the entire vector is used in arithmetic.
		slot->id_and_float_high_bits = id | k_finite_float_id_high_bits;
		if (++*count > k_physlib_pair_manifold_capacity)
		{
			s_physlib_contact_manifold_point *list[k_manifold_reduction_point_count];
			list[0] = &points[0];
			list[1] = &points[1];
			list[2] = &points[2];
			list[3] = &points[3];
			list[4] = slot;
			*count = physlib_contact_manifold_reduce(list, (void *)body_a, (void *)body_b, owner);
		}
	}
}

// Returns saved contact IDs to their owner from last to first and leaves the contact count at zero.
// The single-contact and manifold owner types give two views of the same contact manager.
// @retail 0x3029d0
void __cdecl physlib_contact_manifold_clear(s_physlib_contact_manifold_point *entries, int *count, c_physlib_single_contact_owner *owner)
{
	while (*count != 0)
	{
		--*count;
		owner->release_id(entries[*count].id);
	}
}
