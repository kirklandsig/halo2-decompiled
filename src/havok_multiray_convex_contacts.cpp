// @flags /O2 /GL-
// Havok (third-party physics library): a shape of several rays against a
// convex shape that keeps its contacts: as havok_multiray_convex_agent_closest, each ray is carried
// into the convex shape's frame and cast against it, and each hit becomes a
// contact point; a ray that hits keeps the point the contact manager gave it
// the first time, and a ray that misses gives its point back.
#include "havok_timer_marks.h"
#include "havok_agent_queries.h"
#include <xmmintrin.h>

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

// a ray: its start, with its length in the fourth lane, and its end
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
	virtual s_havok_multiray_update_ray_hit cast_ray(s_havok_multiray_update_cast_input const *input, s_havok_multiray_update_cast_output *output) const { s_havok_multiray_update_ray_hit hit = {false}; return hit; }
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

// a contact point: its position, with its distance in the fourth lane, its
// normal, and the id the contact manager gave it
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

void __cdecl havok_array_double_capacity(void *array, long element_size);

// the contact manager: it gives a new contact point an id (0xffff when it
// takes no more), and takes an id back
class c_havok_multiray_contact_owner
{
public:
	virtual void slot_0() {}
	virtual unsigned short add_contact(void const *a, void const *b, void const *input, s_havok_multiray_kept_contact *point) { return 0; }
	virtual void release_id(unsigned short id) {}
};

// a point placed by a transform
inline __m128 havok_multiray_update_place_point(c_query_transform const *transform, __m128 const &p)
{
	__m128 z = _mm_add_ps(_mm_mul_ps(transform->axes[2], _mm_shuffle_ps(p, p, 0xaa)), transform->position);
	__m128 y = _mm_mul_ps(transform->axes[1], _mm_shuffle_ps(p, p, 0x55));
	__m128 x = _mm_mul_ps(transform->axes[0], _mm_shuffle_ps(p, p, 0x00));
	return _mm_add_ps(_mm_add_ps(x, y), z);
}

// a contact point of the pair for one ray
// @retail 0x2f90a0
void c_havok_multiray_update_view::havok_multiray_convex_agent_update(void const *a_, void const *b_, void const *input, void *collector)
{
	havok_timer_try_append("TtmultiRay-cvx");
	s_havok_multiray_update_body const *a = (s_havok_multiray_update_body const *)a_;
	s_havok_multiray_update_body const *b = (s_havok_multiray_update_body const *)b_;
	s_havok_multiray_update_shape const *rays = (s_havok_multiray_update_shape const *)a->shape;
	c_havok_multiray_update_convex const *convex = (c_havok_multiray_update_convex const *)b->shape;
	s_havok_multiray_update_cast_input ray;
	c_query_transform transform;
	transform.inverse_product(&b->motion->transform, &a->motion->transform);
	int const count = rays->ray_count;
	ray.filter = 0;
	s_havok_multiray_update_ray const *each = rays->rays;
	for (int i = 0; i < count; i++)
	{
		ray.from = havok_multiray_update_place_point(&transform, each->start);
		ray.to = havok_multiray_update_place_point(&transform, each->end);
		s_havok_multiray_update_cast_output output;
		output.fraction = 1.0f;
		s_havok_multiray_update_ray_hit hit = convex->cast_ray(&ray, &output);
		if (!hit.value)
		{
			if (entries[i].valid)
			{
				manager->release_id(entries[i].id);
				entries[i].valid = false;
			}
		}
		else
		{
			s_havok_multiray_kept_contacts *points = *(s_havok_multiray_kept_contacts **)collector;
			if (points->count == (points->capacity & 0x7fffffff))
			{
				havok_array_double_capacity(points, sizeof(s_havok_multiray_kept_contact));
			}
			s_havok_multiray_kept_contact *point = &points->points[points->count++];
			__m128 f = _mm_set1_ps(output.fraction);
			__m128 at = _mm_add_ps(_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_havok_interpolation_ones, f), ray.from), _mm_mul_ps(f, ray.to));
			point->position.transform(&b->motion->transform, &at);
			point->normal.rotate(&b->motion->transform, &output.normal);
			point->position_and_distance[3] = (output.fraction - 1.0f) * ((float const *)&each->start)[3];
			if (entries[i].valid == false)
			{
				entries[i].id = manager->add_contact(a, b, input, point);
				if (entries[i].id != 0xffff)
				{
					entries[i].valid = true;
					point->id = entries[i].id;
				}
				else
				{
					(*(s_havok_multiray_kept_contacts **)collector)->pop_back();
				}
			}
			point->id = entries[i].id;
		}
		each++;
	}
	havok_timer_try_append("Et");
}
