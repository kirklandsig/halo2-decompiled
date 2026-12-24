// @flags /O2 /GL- /GX
// Havok (third-party physics library): casting the first shape of a pair
// along a direction against the second by conservative advancement: the
// closest points found by the handler the dispatcher's table picks for the
// two shapes give how far the first can move before they can touch; it is
// moved that far and the closest points found again, until they are within
// the tolerance, the moves run out, or the shapes separate.
#include <xmmintrin.h>
#include "havok_agent_queries.h"
#include "havok_closest_hit_collector.h"

// six vectors copied one at a time (0x2e7d80): where a body sits
struct s_havok_placement_vectors
{
	__m128 rows[6];

	s_havok_placement_vectors(const s_havok_placement_vectors &other);
};

// a shape: its type from its sixth slot
class c_havok_cast_shape
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual long type() const { return 0; }
};

// one side of a query: a shape, a key, where it sits, and its parent side
struct s_havok_linear_cast_body
{
	c_havok_cast_shape const *shape;
	long key;
	s_havok_placement_vectors const *placement;
	s_havok_linear_cast_body const *parent;

	s_havok_linear_cast_body(s_havok_linear_cast_body const *parent_, s_havok_placement_vectors const *placement_)
	{
		parent = parent_;
		placement = placement_;
	}

	void set_key(long key_, c_havok_cast_shape const *shape_)
	{
		key = key_;
		shape = shape_;
	}
};

// a vector copied as a whole
struct s_havok_cast_hit_vector
{
	__m128 value;

	s_havok_cast_hit_vector &operator=(s_havok_cast_hit_vector const &other)
	{
		value = other.value;
		return *this;
	}
};

// a hit: its point, with the distance or fraction in the fourth lane, and
// its normal
class c_havok_linear_cast_hit
{
public:
	s_havok_cast_hit_vector position;
	s_havok_cast_hit_vector normal;

	c_havok_linear_cast_hit() {}

	float distance() const { return position.value.m128_f32[3]; }
	void take_point(s_havok_cast_hit_vector const &value) { position = value; }
	void take_point(__m128 const &value) { position.value = value; }
	void set_normal(s_havok_cast_hit_vector const &value) { normal = value; }
	void set_normal(__m128 const &value) { normal.value = value; }
	void set_distance(float value) { position.value.m128_f32[3] = value; }
};

// a cast's result: the hit and the two sides
struct s_havok_pair_cast_result
{
	c_havok_linear_cast_hit hit;
	s_havok_linear_cast_body const &a;
	s_havok_linear_cast_body const &b;

	s_havok_pair_cast_result(s_havok_linear_cast_body const &a_, s_havok_linear_cast_body const &b_) :
		a(a_),
		b(b_)
	{
	}
};

// a collector of cast results that stops at its early-out fraction
class c_havok_cast_result_collector
{
public:
	virtual void slot_0() {}
	virtual void add_hit(s_havok_pair_cast_result const *hit) {}

	float early_out;
};

// a collector of hits that stops at its early-out distance
class c_havok_cast_point_collector
{
public:
	float early_out;

	virtual ~c_havok_cast_point_collector() {}
	virtual void add_hit(c_havok_linear_cast_hit const *candidate) {}
};

// a collector that keeps the closest hit (0x301a00)
class c_havok_cast_nearest_collector : public c_havok_closest_hit_collector
{
public:
 c_havok_cast_nearest_collector() { reset(); }
 void reset()
 {
  has_hit = false;
  hit.position.m128_f32[3] = 3.402823466e+38f;
  early_out = 3.402823466e+38f;
 }
};

struct s_havok_cast_distance_query;
struct s_havok_cast_dispatch_table;

typedef void (__cdecl *s_havok_cast_proximity_callback)(s_havok_linear_cast_body const *a, s_havok_linear_cast_body const *b, s_havok_cast_distance_query const *header, c_havok_cast_nearest_collector *collector);

// the dispatcher's table of handlers that find two shapes' closest points
struct s_havok_cast_dispatch_table
{
	char unknown0[0x218c];
	s_havok_cast_proximity_callback handlers[1][32];
};

// how close counts as touching, and how many moves to try
struct s_havok_linear_cast_limits
{
	char unknown0[0x18];
	float tolerance;
	long iterations;
};

struct s_havok_cast_distance_query
{
	s_havok_cast_dispatch_table const *table;
	long field_4;
	float tolerance;
	s_havok_linear_cast_limits const *config;
};

// a cast: the closest-point query's header, the direction the first shape
// moves along, and two more terms
struct s_havok_linear_cast_input
{
	s_havok_cast_distance_query header;
	__m128 direction;
	float minimum_approach;
	float extra_tolerance;
};

// the dot product of two vectors' first three terms
inline float havok_pair_cast_dot3(__m128 const &a, __m128 const &b)
{
	__m128 const product = _mm_mul_ps(a, b);
	float result;
	_mm_store_ss(&result, _mm_add_ss(_mm_shuffle_ps(product, product, 0xaa), _mm_add_ss(_mm_shuffle_ps(product, product, 0x55), product)));
	return result;
}

// Uses successive closest points to find a hit along a sweep and reports initial contacts separately.
// @retail 0x2fe830
void __cdecl havok_pair_linear_cast(void const *a_, void const *b_, void const *input_, void *collector_, void *second_collector_)
{
	s_havok_linear_cast_body const *a = (s_havok_linear_cast_body const *)a_;
	s_havok_linear_cast_body const *b = (s_havok_linear_cast_body const *)b_;
	s_havok_linear_cast_input const *input = (s_havok_linear_cast_input const *)input_;
	c_havok_cast_result_collector *collector = (c_havok_cast_result_collector *)collector_;
	c_havok_cast_result_collector *second_collector = (c_havok_cast_result_collector *)second_collector_;
	c_havok_cast_nearest_collector closest;
	s_havok_cast_distance_query header = input->header;
	header.tolerance += input->extra_tolerance;
	long const first_type = a->shape->type();
	long const second_type = b->shape->type();
	s_havok_cast_proximity_callback const handler = input->header.table->handlers[first_type][second_type];
	handler(a, b, &header, &closest);
	if (!closest.has_hit)
	{
		return;
	}
	s_havok_pair_cast_result result(*a, *b);
	result.hit.set_normal(closest.hit.normal);
	result.hit.take_point(closest.hit.position);
	result.hit.set_distance(closest.hit.distance());
	if (closest.hit.distance() < input->header.tolerance && second_collector != 0)
	{
		second_collector->add_hit(&result);
	}
	float const approach = havok_pair_cast_dot3(closest.hit.normal, input->direction);
	float const end_distance = closest.hit.distance() + approach;
	if (end_distance > 0.0f)
	{
		return;
	}
	if (approach + input->minimum_approach >= 0.0f)
	{
		return;
	}
	if (closest.hit.distance() <= input->header.config->tolerance)
	{
		if (closest.hit.distance() > 0.0f)
		{
			float const fraction = closest.hit.distance() / (closest.hit.distance() - end_distance);
			if (fraction > collector->early_out)
			{
				return;
			}
			result.hit.set_distance(fraction);
		}
		else
		{
			result.hit.set_distance(0.0f);
		}
		collector->add_hit(&result);
		return;
	}
	result.hit.set_distance(closest.hit.distance() / (closest.hit.distance() - end_distance));
	{
		c_havok_cast_nearest_collector moved_closest;
		s_havok_placement_vectors const &source = *a->placement;
		s_havok_placement_vectors moved(source);
		s_havok_linear_cast_body moved_a(a, &moved);
		moved_a.set_key(moved_a.parent->key, a->shape);
		for (int i = input->header.config->iterations - 1; i >= 0; i--)
		{
			moved_closest.reset();
			s_havok_placement_vectors const *placement = a->placement;
			__m128 const single = _mm_set_ss(result.hit.distance());
			moved.rows[5] = _mm_add_ps(placement->rows[5], _mm_mul_ps(_mm_shuffle_ps(single, single, 0), input->direction));
			handler(&moved_a, b, &header, &moved_closest);
			if (!moved_closest.has_hit)
			{
				return;
			}
			float const moved_approach = havok_pair_cast_dot3(moved_closest.hit.normal, input->direction);
			if (moved_approach >= 0.0f)
			{
				return;
			}
			float const speed = -moved_approach;
			float const advance = result.hit.distance() * speed;
			if (moved_closest.hit.distance() + advance > speed)
			{
				return;
			}
			float const fraction = moved_closest.hit.distance() / speed + result.hit.distance();
			float const early_out = collector->early_out;
			if (fraction > early_out)
			{
				return;
			}
			result.hit.take_point(moved_closest.hit.position);
			result.hit.set_distance(fraction);
			result.hit.set_normal(moved_closest.hit.normal);
			if (moved_closest.hit.distance() <= input->header.config->tolerance)
			{
				break;
			}
		}
	}
	collector->add_hit(&result);
}

// an object that finds the closest points of a pair of shapes itself, in its
// third slot
class c_havok_cast_proximity_query
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void get_closest(s_havok_linear_cast_body const *a, s_havok_linear_cast_body const *b, s_havok_cast_distance_query const *header, c_havok_cast_nearest_collector *collector) {}
};

// Advances one shape using the pair agent to find closest points and reports initial contacts separately.
// @retail 0x2fec10
void c_havok_pair_cast_agent::havok_pair_agent_linear_cast(void const *a_, void const *b_, void const *input_, void *collector_, void *second_collector_)
{
	c_havok_cast_proximity_query *query = (c_havok_cast_proximity_query *)this;
	s_havok_linear_cast_body const *a = (s_havok_linear_cast_body const *)a_;
	s_havok_linear_cast_body const *b = (s_havok_linear_cast_body const *)b_;
	s_havok_linear_cast_input const *input = (s_havok_linear_cast_input const *)input_;
	c_havok_cast_result_collector *collector = (c_havok_cast_result_collector *)collector_;
	c_havok_cast_result_collector *second_collector = (c_havok_cast_result_collector *)second_collector_;
	c_havok_cast_nearest_collector closest;
	s_havok_cast_distance_query header = input->header;
	header.tolerance += input->extra_tolerance;
	query->get_closest(a, b, &header, &closest);
	if (!closest.has_hit)
	{
		return;
	}
	s_havok_pair_cast_result result(*a, *b);
	result.hit.set_normal(closest.hit.normal);
	result.hit.take_point(closest.hit.position);
	result.hit.set_distance(closest.hit.distance());
	if (closest.hit.distance() < input->header.tolerance && second_collector != 0)
	{
		second_collector->add_hit(&result);
	}
	float const approach = havok_pair_cast_dot3(closest.hit.normal, input->direction);
	float const end_distance = closest.hit.distance() + approach;
	if (end_distance > 0.0f)
	{
		return;
	}
	if (approach + input->minimum_approach >= 0.0f)
	{
		return;
	}
	if (closest.hit.distance() <= input->header.config->tolerance)
	{
		if (closest.hit.distance() > 0.0f)
		{
			float const fraction = closest.hit.distance() / (closest.hit.distance() - end_distance);
			if (fraction > collector->early_out)
			{
				return;
			}
			result.hit.set_distance(fraction);
		}
		else
		{
			result.hit.set_distance(0.0f);
		}
		collector->add_hit(&result);
		return;
	}
	result.hit.set_distance(closest.hit.distance() / (closest.hit.distance() - end_distance));
	{
		c_havok_cast_nearest_collector moved_closest;
		s_havok_placement_vectors const &source = *a->placement;
		s_havok_placement_vectors moved(source);
		s_havok_linear_cast_body moved_a(a, &moved);
		moved_a.set_key(moved_a.parent->key, a->shape);
		for (int i = input->header.config->iterations - 1; i >= 0; i--)
		{
			moved_closest.reset();
			__m128 const translation = a->placement->rows[5];
			__m128 const single = _mm_set_ss(result.hit.distance());
			moved.rows[5] = _mm_add_ps(translation, _mm_mul_ps(_mm_shuffle_ps(single, single, 0), input->direction));
			query->get_closest(&moved_a, b, &header, &moved_closest);
			float const moved_approach = havok_pair_cast_dot3(moved_closest.hit.normal, input->direction);
			if (moved_approach >= 0.0f)
			{
				return;
			}
			float const speed = -moved_approach;
			float const advance = result.hit.distance() * speed;
			if (moved_closest.hit.distance() + advance > speed)
			{
				return;
			}
			float const fraction = moved_closest.hit.distance() / speed + result.hit.distance();
			float const early_out = collector->early_out;
			if (fraction > early_out)
			{
				return;
			}
			result.hit.take_point(moved_closest.hit.position);
			result.hit.set_distance(fraction);
			result.hit.set_normal(moved_closest.hit.normal);
			if (moved_closest.hit.distance() <= input->header.config->tolerance)
			{
				break;
			}
		}
	}
	collector->add_hit(&result);
}
