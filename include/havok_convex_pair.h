#ifndef HAVOK_CONVEX_PAIR_H
#define HAVOK_CONVEX_PAIR_H
// Havok (third-party physics library): the object kept for a pair of convex
// shapes, and the sides of a query it is given.
#include "havok_transform_agent.h"
#include "pair_agent_base.h"
#include "havok_convex_search.h"
#include "havok_contact_manifold.h"
#include "havok_timer_marks.h"

struct c_query_transform
{
	__m128 axes[3];
	__m128 position;

	void inverse_product(const c_query_transform *a, const c_query_transform *b);
};

class c_havok_pair_support_shape
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual long type() const { return 0; }

	long field_4;
	long field_8;
	float radius;
};

struct s_havok_pair_search_triangle;

struct s_havok_convex_search_state
{
	unsigned short first_id;
	unsigned short second_id;
	unsigned short field_4;
	unsigned short field_6;
	bool field_8;
	unsigned char field_9;
	signed char first_flag;   /* corner limits (see src/havok_convex_search_initialization.cpp) */
	signed char second_flag;

	void start(c_havok_pair_support_shape const *first, c_havok_pair_support_shape const *second, c_query_transform const *transform);
	void havok_convex_start_triangle_search(c_havok_pair_support_shape const *first, s_havok_pair_search_triangle const *triangle, c_query_transform const *transform);
};

// where a body sits: two vectors, then its transform
struct s_havok_convex_body_placement
{
	__m128 previous_position;
	__m128 current_position;
	c_query_transform transform;
};

// one side of a query: a shape, a key, where it sits, and its parent side
struct s_havok_convex_query_body
{
	c_havok_pair_support_shape const *shape;
	long key;
	s_havok_convex_body_placement const *placement;
	s_havok_convex_query_body const *parent;
};

// told of each pair found touching
class c_havok_convex_penetration_collector
{
public:
	virtual void slot_0() {}
	virtual void slot_1(s_havok_convex_query_body const *a, s_havok_convex_query_body const *b) {}
};

struct s_havok_convex_contact;

// the result of a query of the pair kept for later: the contact as the search
// gives it, then its point in the second shape's frame and its normal in the
// world
struct s_havok_convex_contact_candidate;

// whether a query found a contact
struct s_havok_convex_contact_result
{
	bool value;

	s_havok_convex_contact_result(bool value_)
	{
		value = value_;
	}
};

// the object as its constructor's file declares it, with its full size: its
// search state, and the last separating direction with a distance in its
// fourth lane that the shapes' motion must use up before they can touch; and
// the contact points it keeps (their count in field_18)
class c_havok_convex_pair_agent : public c_valued_pair_query
{
public:
	s_havok_convex_search_state state;
	union { long contact_count; int count; };
	char unknown1c[0x20 - 0x1c];
	union { __m128 separation; struct { float normal[3]; float separation_distance; }; };
	union { s_havok_contact_manifold_point points[4]; s_havok_contact_manifold_point entries[4]; };

	c_havok_convex_pair_agent(s_havok_transform_agent_side const *first, s_havok_transform_agent_side const *second, long arg_3);
	virtual void havok_convex_cached_penetrations(s_havok_convex_query_body const *a, s_havok_convex_query_body const *b, void const *input, c_havok_convex_penetration_collector *collector);
	virtual void havok_convex_cached_closest_points(s_havok_convex_query_body const *a, s_havok_convex_query_body const *b, void const *input, void *collector);
	virtual void cast_pair(void const *a, void const *b, void const *input, void *collector, void *second_collector);
	virtual void process_contacts(s_havok_convex_query_body const *a, s_havok_convex_query_body const *b, void const *input, void *out);
	virtual void release_contacts();
	virtual void query(bool *result) { *result = false; }
	virtual void update_filter(void const *a, void const *b, void const *input) { function_2dae30(a, b, input); }
	virtual s_havok_convex_contact_result find_contact(s_havok_convex_query_body const *a, s_havok_convex_query_body const *b, void const *input, s_havok_convex_contact_candidate *out);

	void havok_convex_update_contacts(s_havok_convex_query_body const *a, s_havok_convex_query_body const *b, void const *input, void *out)
	{
		c_havok_convex_pair_agent::process_contacts(a, b, input, out);
	}
	s_havok_convex_contact_result havok_convex_find_contact(s_havok_convex_query_body const *a, s_havok_convex_query_body const *b, void const *input, s_havok_convex_contact_candidate *out)
	{
		return c_havok_convex_pair_agent::find_contact(a, b, input, out);
	}
private:
	// A set low bit on the deleting destructor returns the pair allocation.
	void destroy(unsigned int flags)
	{
		if (flags & 1)
			delete this;
		else
			this->~c_havok_convex_pair_agent();
	}
};

class c_havok_swept_pair_agent : public c_havok_convex_pair_agent
{
public:
	union { long moving; long moving_sides; };
	char unknownf4[0x100 - 0xf4];

	__forceinline c_havok_swept_pair_agent(s_havok_transform_agent_side const *first, s_havok_transform_agent_side const *second, long arg_3) :
		c_havok_convex_pair_agent(first, second, arg_3)
	{
		moving_sides = 0;
	}

	virtual s_havok_convex_contact_result find_contact(s_havok_convex_query_body const *a, s_havok_convex_query_body const *b, void const *input, s_havok_convex_contact_candidate *out);
	virtual void process_contacts(s_havok_convex_query_body const *a, s_havok_convex_query_body const *b, void const *input, void *out);
};

// a direction turned by a transform (0x2da6e0)
struct s_havok_turned_direction
{
	__m128 value;
	void rotate(const c_query_transform *matrix, const __m128 *direction);
};

// the closest points as the search finds them: a plane through the second
// shape's point, and the contact made from it (havok_convex_extract_contact)
struct s_havok_separating_plane;

struct s_havok_convex_contact
{
	__m128 normal;
	__m128 point;
	float distance;
	float weight;
};

class c_havok_convex_contact_builder
{
public:
	void havok_convex_extract_contact(void *unused, s_havok_separating_plane *plane, s_havok_convex_contact *out) const;
};

// a contact passed to the collector: its point, with the separation in the
// fourth lane, its normal, and the two sides
struct s_havok_convex_closest_contact
{
	__m128 point;
	__m128 normal;
	s_havok_convex_query_body const *a;
	s_havok_convex_query_body const *b;
};

class c_havok_convex_contact_collector
{
public:
	virtual void slot_0() {}
	virtual void add_contact(s_havok_convex_closest_contact const *contact) {}
};

struct s_havok_convex_query_input
{
	long field_0;
	long field_4;
	float tolerance;
};

// a vector of four copies of a float
inline __m128 havok_convex_pair_splat(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

// a point taken into a transform's frame (0x2da660, inlined here)
struct s_havok_local_contact_point
{
	__m128 value;

	__forceinline void inverse_transform(c_query_transform const *matrix, __m128 const &point)
	{
		__m128 d = _mm_sub_ps(point, matrix->position);
		__m128 c0 = matrix->axes[0];
		__m128 c1 = matrix->axes[1];
		__m128 c2 = matrix->axes[2];
		__m128 t0 = _mm_shuffle_ps(c0, c1, 0x44);
		__m128 t2 = _mm_shuffle_ps(c0, c1, 0xee);
		__m128 t1 = _mm_shuffle_ps(c2, c2, 0x44);
		__m128 t3 = _mm_shuffle_ps(c2, c2, 0xee);
		__m128 row_0 = _mm_shuffle_ps(t0, t1, 0x88);
		__m128 row_1 = _mm_shuffle_ps(t0, t1, 0xdd);
		__m128 r2 = _mm_shuffle_ps(t2, t3, 0x88);
		value = _mm_add_ps(_mm_add_ps(
			_mm_mul_ps(row_0, _mm_shuffle_ps(d, d, 0x00)),
			_mm_mul_ps(row_1, _mm_shuffle_ps(d, d, 0x55))),
			_mm_mul_ps(r2, _mm_shuffle_ps(d, d, 0xaa)));
	}
};

// a point placed by a transform (0x2da610, inlined here)
__forceinline __m128 havok_convex_transform_point(c_query_transform const *m, __m128 const &p)
{
	__m128 z = _mm_add_ps(_mm_mul_ps(m->axes[2], _mm_shuffle_ps(p, p, 0xaa)), m->position);
	__m128 y = _mm_mul_ps(m->axes[1], _mm_shuffle_ps(p, p, 0x55));
	__m128 x = _mm_mul_ps(m->axes[0], _mm_shuffle_ps(p, p, 0x00));
	return _mm_add_ps(_mm_add_ps(x, y), z);
}

// a vector moved along a direction by a distance
inline void havok_convex_offset_contact_point(__m128 *value, float distance, __m128 const *direction)
{
	*value = _mm_add_ps(*value, _mm_mul_ps(havok_convex_pair_splat(distance), *direction));
}

struct s_havok_convex_contact_candidate
{
	s_havok_convex_contact found;
	__m128 local_point;
	s_havok_turned_direction normal;
};

struct s_havok_convex_motion_input
{
	long field_0;
	long field_4;
	float tolerance;
	bool const *keep_separation;
};

// the closest points of the pair's two convex shapes for later use, skipped
// while the shapes' motion since the last query cannot have used up the
// distance they were apart: the search's contact, its normal in the world,
// and its point taken onto the second shape's surface in that shape's frame;
// a miss may keep the separating direction for next time (havok_convex_find_contact, and
// inlined in the pair's other queries)
__forceinline s_havok_convex_contact_result havok_convex_query_cached_contact(c_havok_convex_pair_agent *pair, s_havok_convex_query_body const *a, s_havok_convex_query_body const *b, void const *input_, s_havok_convex_contact_candidate *out)
{
	s_havok_convex_motion_input const *input = (s_havok_convex_motion_input const *)input_;
	c_havok_pair_support_shape const *first = a->shape;
	c_havok_pair_support_shape const *second = b->shape;
	if (pair->separation.m128_f32[3] > 0.0f)
	{
		havok_timer_try_append("StTim");
		__m128 const moved = _mm_mul_ps(_mm_sub_ps(_mm_sub_ps(b->placement->current_position, b->placement->previous_position), _mm_sub_ps(a->placement->current_position, a->placement->previous_position)), pair->separation);
		float along;
		_mm_store_ss(&along, _mm_add_ss(_mm_shuffle_ps(moved, moved, 0xaa), _mm_add_ss(_mm_shuffle_ps(moved, moved, 0x55), moved)));
		pair->separation.m128_f32[3] -= b->placement->previous_position.m128_f32[3] + a->placement->previous_position.m128_f32[3] + along;
		if (pair->separation.m128_f32[3] > 0.0f)
		{
			return s_havok_convex_contact_result(false);
		}
	}
	havok_timer_try_append("StGsk");
	{
		c_query_transform transform;
		transform.inverse_product(&a->placement->transform, &b->placement->transform);
		{
			c_havok_convex_feature_search search;
			search.skips_penetration_search = false;
			s_havok_convex_search_result closest;
			if (search.havok_convex_find_closest_features(first, second, &transform, &pair->state, &closest) != 0)
			{
				return s_havok_convex_contact_result(false);
			}
			((c_havok_convex_contact_builder const *)&search)->havok_convex_extract_contact(&pair->state, (s_havok_separating_plane *)&closest, &out->found);
		}
		s_havok_turned_direction *normal = &out->normal;
		normal->rotate(&a->placement->transform, &out->found.normal);
		float const distance = out->found.distance - first->radius - second->radius;
		out->found.distance = distance;
		if (distance < input->tolerance)
		{
			havok_convex_offset_contact_point(&out->found.point, -first->radius, &out->found.normal);
			__m128 const surface = _mm_add_ps(out->found.point, _mm_mul_ps(havok_convex_pair_splat(-distance), out->found.normal));
			s_havok_local_contact_point local;
			local.inverse_transform(&transform, surface);
			out->local_point = local.value;
			return s_havok_convex_contact_result(true);
		}
		if (pair->contact_count == 0 && *input->keep_separation)
		{
			pair->separation = normal->value;
			pair->separation.m128_f32[3] = distance - input->tolerance * 1.1f;
		}
		return s_havok_convex_contact_result(false);
	}
}

#endif
