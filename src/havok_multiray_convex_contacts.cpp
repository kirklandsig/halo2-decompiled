// @flags /O2 /GL-
// Each ray keeps its contact ID across successive hits on the convex shape.
// A miss releases the ID so the next hit must request a new one.
#include "havok_timer_marks.h"
#include "havok_agent_queries.h"
#include <xmmintrin.h>
#include "havok_growable_array.h"

enum
{
	k_invalid_contact_id = 0xffff
};

#define k_array_capacity_mask 0x7fffffff

extern __declspec(align(16)) const float g_havok_interpolation_ones[4];

struct c_query_transform
{
	__m128 axes[3];
	__m128 position;

	void inverse_product(const c_query_transform *a, const c_query_transform *b);
};

struct c_transformed_point
{
	__m128 value;
	void transform(const void *matrix, const __m128 *point);
};

struct s_havok_turned_direction
{
	__m128 value;
	void rotate(const c_query_transform *matrix, const __m128 *direction);
};

// The fourth component of the start point holds the ray length.
struct s_havok_multiray_update_ray
{
	__m128 start;
	__m128 end;
};

struct s_havok_multiray_update_shape
{
	char unknown0[0x10];
	s_havok_multiray_update_ray const *rays;
	int ray_count;
};

struct s_havok_multiray_update_cast_input
{
	__m128 from;
	__m128 to;
	long field_20;
	long filter;
};

struct s_havok_multiray_update_cast_output
{
	__m128 normal;
	float field_10;
	float fraction;
	char unknown18[8];
};

struct s_havok_multiray_update_ray_hit
{
	bool value;
	char unknown1[3];
};

class c_havok_multiray_update_convex
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual s_havok_multiray_update_ray_hit cast_ray(s_havok_multiray_update_cast_input const *input, s_havok_multiray_update_cast_output *output) const
	{
		s_havok_multiray_update_ray_hit hit = {false};
		return hit;
	}
};

struct s_havok_multiray_update_motion
{
	char unknown0[0x20];
	c_query_transform transform;
};

struct s_havok_multiray_update_body
{
	void const *shape;
	long key;
	s_havok_multiray_update_motion const *motion;
};

// The position and normal use world coordinates. The fourth position component holds the signed
// distance from the ray end, which is negative for a hit before the end.
struct s_havok_multiray_kept_contact
{
	union
	{
		c_transformed_point position;
		float position_and_distance[4];
	};
	s_havok_turned_direction normal;
	unsigned short id;
	char unknown22[0x30 - 0x22];
};

struct s_havok_multiray_kept_contacts
{
	s_havok_multiray_kept_contact *points;
	int count;
	int capacity;

	__forceinline void pop_back()
	{
		count--;
	}
};

// The manager returns k_invalid_contact_id when it cannot accept another contact.
class c_havok_multiray_contact_owner
{
public:
	virtual void slot_0() {}
	virtual unsigned short add_contact(void const *a, void const *b, void const *input, s_havok_multiray_kept_contact *point) { return 0; }
	virtual void release_id(unsigned short id) {}
};

inline __m128 havok_multiray_update_place_point(c_query_transform const *transform, __m128 const &point)
{
	__m128 z = _mm_add_ps(
		_mm_mul_ps(transform->axes[2], _mm_shuffle_ps(point, point, _MM_SHUFFLE(2, 2, 2, 2))),
		transform->position);
	__m128 y = _mm_mul_ps(transform->axes[1], _mm_shuffle_ps(point, point, _MM_SHUFFLE(1, 1, 1, 1)));
	__m128 x = _mm_mul_ps(transform->axes[0], _mm_shuffle_ps(point, point, _MM_SHUFFLE(0, 0, 0, 0)));
	return _mm_add_ps(_mm_add_ps(x, y), z);
}

// As in havok_multiray_convex_agent_closest, each ray is cast in the convex shape's local frame.
// The collector drops a new point if the manager refuses it.
// @retail 0x2f90a0
void c_havok_multiray_update_view::havok_multiray_convex_agent_update(void const *multiray_body_arg, void const *convex_body_arg, void const *input, void *collector)
{
	havok_timer_try_append("TtmultiRay-cvx");
	s_havok_multiray_update_body const *multiray_body = (s_havok_multiray_update_body const *)multiray_body_arg;
	s_havok_multiray_update_body const *convex_body = (s_havok_multiray_update_body const *)convex_body_arg;
	s_havok_multiray_update_shape const *rays = (s_havok_multiray_update_shape const *)multiray_body->shape;
	c_havok_multiray_update_convex const *convex = (c_havok_multiray_update_convex const *)convex_body->shape;
	s_havok_multiray_update_cast_input cast_input;
	c_query_transform multiray_in_convex;
	multiray_in_convex.inverse_product(&convex_body->motion->transform, &multiray_body->motion->transform);
	int const count = rays->ray_count;
	cast_input.filter = 0;
	s_havok_multiray_update_ray const *current_ray = rays->rays;
	for (int ray_index = 0; ray_index < count; ray_index++)
	{
		cast_input.from = havok_multiray_update_place_point(&multiray_in_convex, current_ray->start);
		cast_input.to = havok_multiray_update_place_point(&multiray_in_convex, current_ray->end);
		s_havok_multiray_update_cast_output output;
		output.fraction = 1.0f;
		s_havok_multiray_update_ray_hit hit = convex->cast_ray(&cast_input, &output);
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
			s_havok_multiray_kept_contacts *points = *(s_havok_multiray_kept_contacts **)collector;
			if (points->count == (points->capacity & k_array_capacity_mask))
			{
				havok_array_double_capacity(points, sizeof(s_havok_multiray_kept_contact));
			}
			s_havok_multiray_kept_contact *point = &points->points[points->count++];
			__m128 fraction_splat = _mm_set1_ps(output.fraction);
			__m128 local_hit_point = _mm_add_ps(
				_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_havok_interpolation_ones, fraction_splat), cast_input.from),
				_mm_mul_ps(fraction_splat, cast_input.to));
			point->position.transform(&convex_body->motion->transform, &local_hit_point);
			point->normal.rotate(&convex_body->motion->transform, &output.normal);
			point->position_and_distance[3] = (output.fraction - 1.0f) * current_ray->start.m128_f32[3];

			// Request a contact ID whenever this ray has no active one (initially, after a miss, or after a rejection).
			if (entries[ray_index].valid == false)
			{
				entries[ray_index].id = manager->add_contact(multiray_body, convex_body, input, point);
				if (entries[ray_index].id != k_invalid_contact_id)
				{
					entries[ray_index].valid = true;
					point->id = entries[ray_index].id;
				}
				else
				{
					(*(s_havok_multiray_kept_contacts **)collector)->pop_back();
				}
			}
			// After rejection, pop_back has reduced the count but this slot still receives 0xffff.
			point->id = entries[ray_index].id;
		}
		current_ray++;
	}
	havok_timer_try_append("Et");
}
