// @flags /O2 /GL-
// A multiray shape casts each of its line segments against the same convex shape.
// Each ray keeps its contact ID across successive hits on the convex shape.
// A miss releases the ID so the next hit must request a new one.
#include "physlib_query_transform.h"
#include "physlib_shape_type_names.h"
#include "physlib_timer_marks.h"
#include "physlib_agent_queries.h"
#include "physlib_multiray_shape.h"
#include "physlib_closest_hit_collector.h"
#include <xmmintrin.h>
#include "physlib_growable_array.h"
#include "physlib_matrix_compare.h"

extern __declspec(align(16)) const float g_physlib_interpolation_ones[4];

struct s_physlib_multiray_update_ray_hit
{
	bool value;
	char unknown1[3];
};

// Only cast_ray is called here. The preceding entries mark its position in c_convex_shape.
class c_physlib_multiray_update_convex
{
public:
	virtual void destroy() {}
	virtual void copy_name() {}
	virtual void set_name() {}
	virtual void get_type_descriptor() {}
	virtual void add_referenced_object() {}
	virtual void shape_kind() {}
	virtual void get_bounds() {}
	virtual void reach() {}
	virtual s_physlib_multiray_update_ray_hit cast_ray(s_physlib_multiray_cast_input const *input, s_physlib_multiray_cast_output *output) const
	{
		s_physlib_multiray_update_ray_hit hit = {false};
		return hit;
	}
};

struct s_physlib_multiray_update_body
{
	void const *shape;
	long key;
	s_physlib_query_placement const *motion;
};

// A contact point in the collision output, with the layout of s_physlib_agent_contact_point.
// The agent itself keeps only an ID and a valid flag for each ray, in entries.
// The position and normal use world coordinates. The fourth position component holds the signed
// distance from the ray end, which is negative for a hit before the end.
struct s_physlib_multiray_output_contact
{
	union
	{
		c_transformed_point position;
		float position_and_distance[4];
	};
	s_physlib_turned_direction normal;
	unsigned short id;
	char unknown22[0x30 - 0x22];
};

// The collision output exposes only the data and count. This view also gives the array's
// capacity and lets the agent withdraw a rejected contact.
struct s_physlib_multiray_output_contacts
{
	s_physlib_multiray_output_contact *points;
	int count;
	int capacity_and_flags;

	__forceinline void pop_back()
	{
		count--;
	}
};

// The manager returns k_physlib_contact_id_none when it cannot accept another contact.
class c_physlib_multiray_contact_owner
{
public:
	virtual void destroy() {}
	virtual unsigned short add_contact(void const *multiray_body, void const *convex_body,
		void const *input, s_physlib_multiray_output_contact *point) { return 0; }
	virtual void release_id(unsigned short id) {}
};

// Transforms a ray endpoint into the convex shape's local frame.
inline __m128 physlib_multiray_update_place_point(c_query_transform const *transform, __m128 const &point)
{
	__m128 z = _mm_add_ps(
		_mm_mul_ps(transform->axes[2], _mm_shuffle_ps(point, point, k_physlib_splat_z)),
		transform->position);
	__m128 y = _mm_mul_ps(transform->axes[1], _mm_shuffle_ps(point, point, k_physlib_splat_y));
	__m128 x = _mm_mul_ps(transform->axes[0], _mm_shuffle_ps(point, point, k_physlib_splat_x));
	return _mm_add_ps(_mm_add_ps(x, y), z);
}

// Appends a contact for each hit and releases the saved ID of each ray that misses.
// Successive hits reuse the same ID. If the manager refuses a new ID, the agent removes
// the new point from the output list. Each ray is cast in the convex shape's local frame.
// @retail 0x2f90a0
void c_physlib_multiray_update_view::physlib_multiray_convex_agent_update(void const *multiray_body_arg, void const *convex_body_arg, void const *input, s_physlib_collision_output *collision_output)
{
	physlib_timer_try_append("TtmultiRay-cvx");
	s_physlib_multiray_update_body const *multiray_body = (s_physlib_multiray_update_body const *)multiray_body_arg;
	s_physlib_multiray_update_body const *convex_body = (s_physlib_multiray_update_body const *)convex_body_arg;
	s_physlib_multiray_shape const *rays = (s_physlib_multiray_shape const *)multiray_body->shape;
	c_physlib_multiray_update_convex const *convex = (c_physlib_multiray_update_convex const *)convex_body->shape;
	s_physlib_multiray_cast_input cast_input;
	c_query_transform multiray_in_convex;
	multiray_in_convex.inverse_product(&convex_body->motion->transform, &multiray_body->motion->transform);
	int const count = rays->ray_count;
	cast_input.filter = 0;
	s_physlib_segment const *current_ray = rays->rays;
	for (int ray_index = 0; ray_index < count; ray_index++)
	{
		cast_input.from = physlib_multiray_update_place_point(&multiray_in_convex, current_ray->start);
		cast_input.to = physlib_multiray_update_place_point(&multiray_in_convex, current_ray->end);
		s_physlib_multiray_cast_output output;
		output.fraction = 1.0f;
		s_physlib_multiray_update_ray_hit hit = convex->cast_ray(&cast_input, &output);
		if (!hit.value)
		{
			if (entries[ray_index].valid)
			{
				manager->release_id(entries[ray_index].id);
				entries[ray_index].valid = false;
			}
		}
		else
		{
			// The hit becomes a world contact in the output list.
			s_physlib_multiray_output_contacts *points =
				(s_physlib_multiray_output_contacts *)collision_output->points;
			if (points->count == (points->capacity_and_flags & k_physlib_array_capacity_mask))
			{
				physlib_array_double_capacity(points, sizeof(s_physlib_multiray_output_contact));
			}
			s_physlib_multiray_output_contact *point = &points->points[points->count++];
			__m128 fraction_splat = _mm_set1_ps(output.fraction);
			__m128 local_hit_point = _mm_add_ps(
				_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_physlib_interpolation_ones, fraction_splat), cast_input.from),
				_mm_mul_ps(fraction_splat, cast_input.to));
			point->position.transform(&convex_body->motion->transform, &local_hit_point);
			point->normal.rotate(&convex_body->motion->transform, &output.normal);
			point->position_and_distance[s_physlib_closest_hit::k_physlib_hit_distance_lane] =
				(output.fraction - 1.0f) * current_ray->start.m128_f32[k_physlib_ray_length_lane];

			// Request a contact ID whenever this ray has no active one (initially, after a miss, or after a rejection).
			if (entries[ray_index].valid == false)
			{
				entries[ray_index].id = manager->add_contact(multiray_body, convex_body, input, point);
				if (entries[ray_index].id != k_physlib_contact_id_none)
				{
					entries[ray_index].valid = true;
					point->id = entries[ray_index].id;
				}
				else
				{
					// The list is read again after the call to the manager.
					((s_physlib_multiray_output_contacts *)collision_output->points)->pop_back();
				}
			}
			// After rejection, pop_back has reduced the count but this slot still receives k_physlib_contact_id_none.
			point->id = entries[ray_index].id;
		}
		current_ray++;
	}
	physlib_timer_try_append("Et");
}
