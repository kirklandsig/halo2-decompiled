// @flags /O2 /GL-
// Refreshes a pair's saved contacts and reports the surviving points in world space.
// The pair keeps up to four points between steps, its manifold. The refresh drops points outside
// the separation or slide limits, returns their IDs to the owner and fills each gap with the last contact.

#include <xmmintrin.h>
#include "physlib_growable_array.h"
#include "physlib_contact_manifold_refresh.h"
#include "physlib_contact_manifold.h"

#include "physlib_shuffle_orders.h"
#include "physlib_closest_hit_collector.h"

enum { k_physlib_manifold_weight_lane = 3 };

extern __declspec(align(16)) const float g_physlib_interpolation_ones[4];

struct s_physlib_contact_transform
{
	__m128 axes[3];
	__m128 position;

	// Moves a point from the body's own frame into world space.
	__m128 apply(__m128 const &point) const
	{
		__m128 z = _mm_add_ps(_mm_mul_ps(axes[2], _mm_shuffle_ps(point, point, k_shuffle_splat_z)), position);
		__m128 y = _mm_mul_ps(axes[1], _mm_shuffle_ps(point, point, k_shuffle_splat_y));
		__m128 x = _mm_mul_ps(axes[0], _mm_shuffle_ps(point, point, k_shuffle_splat_x));
		return _mm_add_ps(_mm_add_ps(x, y), z);
	}
};

// The same record as s_physlib_query_placement in physlib_query_transform.h. The refresh reads only the transform.
struct s_physlib_contact_placement
{
	__m128 previous_center;
	__m128 current_center;
	s_physlib_contact_transform transform;
};

struct s_physlib_manifold_body
{
	void const *shape;
	long key;
	s_physlib_contact_placement const *placement;
};

// How far a saved contact may move before it is dropped, and two settings that this file does not read. It is the start of
// s_physlib_collision_step_settings, which the world fills in when it is created.
struct s_physlib_contact_refresh_settings
{
	bool can_cache_separation;
	float contact_merge_distance;
	float contact_slide_limit;
};

// The same record as s_physlib_collision_input_fields in physlib_world.h.
struct s_physlib_manifold_refresh_input
{
	void *dispatcher;
	void *filter;
	float contact_margin;
	s_physlib_contact_refresh_settings const *values;
};

// The fourth component of the world point holds the signed separation.
struct s_physlib_world_contact
{
	__m128 point;
	__m128 normal;
	unsigned short id;
};

PHYSLIB_GROWABLE_ARRAY_ALIGNED(s_physlib_world_contact_list, s_physlib_world_contact);

// Sums the three spatial terms, leaving out the fourth lane.
inline float physlib_manifold_sum_xyz(__m128 const &vector)
{
	float sum;
	_mm_store_ss(&sum, _mm_add_ss(_mm_shuffle_ps(vector, vector, k_shuffle_splat_z),
		_mm_add_ss(_mm_shuffle_ps(vector, vector, k_shuffle_splat_y), vector)));
	return sum;
}

// Copies the distance into all four lanes.
inline __m128 physlib_manifold_broadcast_distance(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_shuffle_splat_x);
}

// Appends the weighted world point for each contact strictly inside the separation and slide limits.
// Takes the others out of the manifold, lowers count and returns their IDs to the owner.
// The input's contact margin is the upper separation limit and minimum_distance is the lower one. On a hit,
// callers pass the new separation minus 0.001. The welder also refreshes after a miss. It then subtracts 0.001
// from a distance that the original leaves unset and the port sets to zero.
// The fourth lane of local_point_a supplies the weight. Zero selects B's point and one selects A's.
// The slide test measures the displacement left after removing motion along the normal.
// @retail 0x302eb0
void __cdecl physlib_contact_manifold_refresh(s_physlib_manifold_body const *body_a,
	s_physlib_manifold_body const *body_b, s_physlib_manifold_refresh_input const *input, float minimum_distance,
	s_physlib_contact_manifold_point *contacts, int *count, s_physlib_world_contact_list **out_list, c_physlib_manifold_contact_owner *owner)
{
	float const slide = input->values->contact_slide_limit;
	float const slide_squared = slide * slide;
	int contact_index = 0;
	s_physlib_world_contact_list *world_contacts = *out_list;
	long const initial_world_count = world_contacts->size;
	// Reserve one output slot per saved point and give back one for each rejection below.
	world_contacts->resize(*count + initial_world_count);
	s_physlib_world_contact *world_contact = world_contacts->data + initial_world_count;
	s_physlib_contact_manifold_point *contact = contacts;
	for (; contact_index < *count;)
	{
		s_physlib_contact_transform const &a_transform = body_a->placement->transform;
		s_physlib_contact_transform const &b_transform = body_b->placement->transform;
		__m128 const world_point_a = a_transform.apply(contact->local_point_a);
		__m128 const world_point_b = b_transform.apply(contact->local_point_b);
		__m128 const normal = contact->normal_and_distance;
		float const distance = physlib_manifold_sum_xyz(_mm_mul_ps(_mm_sub_ps(world_point_a, world_point_b), normal));
		__m128 const projected_point_a = _mm_add_ps(world_point_b, _mm_mul_ps(physlib_manifold_broadcast_distance(distance), normal));
		__m128 const tangential_offset = _mm_sub_ps(world_point_a, projected_point_a);
		float const slide_distance_squared = physlib_manifold_sum_xyz(_mm_mul_ps(tangential_offset, tangential_offset));
		if (distance < input->contact_margin && distance > minimum_distance && slide_distance_squared < slide_squared)
		{
			__m128 const weight = _mm_set_ps1(contact->local_point_a.m128_f32[k_physlib_manifold_weight_lane]);
			world_contact->point = _mm_add_ps(
				_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_physlib_interpolation_ones, weight), world_point_b),
				_mm_mul_ps(weight, world_point_a));
			world_contact->normal = contact->normal_and_distance;
			// Store the new separation in the fourth lane of the weighted world point.
			world_contact->point.m128_f32[s_physlib_closest_hit::k_physlib_hit_distance_lane] = distance;
			world_contact->id = contact->id;
			contact_index++;
			contact++;
			world_contact++;
		}
		else
		{
			owner->release_id(contact->id);
			(*count)--;
			s_physlib_contact_manifold_point const &last_contact = contacts[*count];
			contact->local_point_a = last_contact.local_point_a;
			// The fourth lane of B carries the replacement contact's ID.
			contact->local_point_b = last_contact.local_point_b;
			contact->normal_and_distance = last_contact.normal_and_distance;
			(*out_list)->size--;
		}
	}
}
