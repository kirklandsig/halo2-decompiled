// @flags /O2 /GL- /GX
// A linear cast sweeps the first shape past the second to find when they touch.
// Each closest point query gives the gap and normal used to advance the moving shape
// without crossing the plane that separates the shapes.

#include <xmmintrin.h>
#include "havok_agent_table.h"
#include "havok_agent_queries.h"
#include "havok_closest_hit_collector.h"
#include "havok_pair_linear_cast.h"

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

struct s_havok_cast_hit_vector
{
	__m128 value;

	s_havok_cast_hit_vector &operator=(s_havok_cast_hit_vector const &other)
	{
		value = other.value;
		return *this;
	}
};

// The fourth component of the point holds a separation distance for a proximity query
// and a fraction of the full movement for a sweep hit.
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

// The collector can shorten the sweep by lowering the largest fraction it accepts.
class c_havok_cast_result_collector
{
public:
	virtual void slot_0() {}
	virtual void add_hit(s_havok_pair_cast_result const *hit) {}

	float early_out;
};

// Point queries measure the cutoff in distance units.
class c_havok_cast_point_collector
{
public:
	float early_out;

	virtual ~c_havok_cast_point_collector() {}
	virtual void add_hit(c_havok_linear_cast_hit const *candidate) {}
};

class c_havok_cast_nearest_collector : public c_havok_closest_hit_collector
{
public:
 c_havok_cast_nearest_collector() { reset(); }
 void reset()
 {
  has_hit = false;
  hit.position.m128_f32[s_havok_closest_hit::k_havok_hit_distance_lane] = k_real_max;
  early_out = k_real_max;
 }
};

struct s_havok_cast_distance_query;
struct s_havok_cast_dispatch_table;

typedef void (__cdecl *s_havok_cast_proximity_callback)(s_havok_linear_cast_body const *a, s_havok_linear_cast_body const *b, s_havok_cast_distance_query const *header, c_havok_cast_nearest_collector *collector);

struct s_havok_cast_dispatch_table
{
	char unknown0[0x218c];
	// The third of the dispatcher's four tables selects a closest-point query by both shape types.
	s_havok_cast_proximity_callback handlers[s_havok_collision_dispatcher::k_havok_shape_type_count]
		[s_havok_collision_dispatcher::k_havok_shape_type_count];
};

CHECK_LAYOUT(offsetof(s_havok_cast_dispatch_table, handlers) ==
	offsetof(s_havok_collision_dispatcher, handler_tables) + 2 * sizeof(((s_havok_cast_dispatch_table *)0)->handlers));

struct s_havok_linear_cast_limits
{
	char unknown0[0x18];
	float tolerance;
	long iterations;
};

struct s_havok_cast_distance_query
{
	s_havok_cast_dispatch_table const *dispatcher;
	long collision_filter;
	float tolerance;
	s_havok_linear_cast_limits const *config;
};

// Reversed casts copy these floats as words in s_havok_swapped_cast_query or s_havok_linear_cast_query.
// The volume cast supplies the length of direction as extra_tolerance
// so the first query can find a gap as large as the sweep plus the requested tolerance.
// The optional starting-contact collector still uses the requested tolerance alone.
struct s_havok_linear_cast_input
{
	s_havok_cast_distance_query header;
	__m128 direction;
	float minimum_approach;
	float extra_tolerance;
};

inline float havok_pair_cast_dot3(__m128 const &a, __m128 const &b)
{
	__m128 const product = _mm_mul_ps(a, b);
	float result;
	_mm_store_ss(&result, _mm_add_ss(_mm_shuffle_ps(product, product, 0xaa),
		_mm_add_ss(_mm_shuffle_ps(product, product, 0x55), product)));
	return result;
}

// Both shape types select the closest point routine. Before testing for approach, the cast sends
// the nearest starting contact to the optional second collector if its gap is below the original tolerance.
// If the iteration limit runs out, the main collector still receives the last estimate.
// @retail 0x2fe830
void __cdecl havok_pair_linear_cast(void const *moving_body, void const *target_body, void const *query, void *hit_collector, void *start_collector)
{
	s_havok_linear_cast_body const *a = (s_havok_linear_cast_body const *)moving_body;
	s_havok_linear_cast_body const *b = (s_havok_linear_cast_body const *)target_body;
	s_havok_linear_cast_input const *input = (s_havok_linear_cast_input const *)query;
	c_havok_cast_result_collector *collector = (c_havok_cast_result_collector *)hit_collector;
	c_havok_cast_result_collector *second_collector = (c_havok_cast_result_collector *)start_collector;
	c_havok_cast_nearest_collector closest;
	s_havok_cast_distance_query header = input->header;
	header.tolerance += input->extra_tolerance;
	long const first_type = a->shape->type();
	long const second_type = b->shape->type();
	s_havok_cast_proximity_callback const handler = input->header.dispatcher->handlers[first_type][second_type];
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

	// Project the entire sweep onto the starting normal. A negative projection closes the gap.
	// If the gap is already within cast_tolerance, finish with this plane's fraction (or 0 if overlapping).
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
			// Each fraction is measured from the original placement. The new closest point
			// supplies a fresh separating plane for the remaining part of the sweep.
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
			float const closing_distance = -moved_approach;
			float const distance_already_closed = result.hit.distance() * closing_distance;
			if (moved_closest.hit.distance() + distance_already_closed > closing_distance)
			{
				return;
			}
			float const fraction = moved_closest.hit.distance() / closing_distance + result.hit.distance();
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

class c_havok_cast_proximity_query
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void get_closest(s_havok_linear_cast_body const *a, s_havok_linear_cast_body const *b, s_havok_cast_distance_query const *header, c_havok_cast_nearest_collector *collector) {}
};

// This cast asks the pair agent for closest points at each step. It checks for a missing hit
// only at the starting position. As in havok_pair_linear_cast, the optional second collector
// receives starting contacts with their separation distances.
// @retail 0x2fec10
void c_havok_pair_cast_agent::havok_pair_agent_linear_cast(void const *first_body, void const *second_body,
	void const *cast_input, void *hit_collector, void *start_collector)
{
	c_havok_cast_proximity_query *query = (c_havok_cast_proximity_query *)this;
	s_havok_linear_cast_body const *a = (s_havok_linear_cast_body const *)first_body;
	s_havok_linear_cast_body const *b = (s_havok_linear_cast_body const *)second_body;
	s_havok_linear_cast_input const *input = (s_havok_linear_cast_input const *)cast_input;
	c_havok_cast_result_collector *collector = (c_havok_cast_result_collector *)hit_collector;
	c_havok_cast_result_collector *second_collector = (c_havok_cast_result_collector *)start_collector;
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
	// Starting contacts still use the original tolerance.
	if (closest.hit.distance() < input->header.tolerance && second_collector != 0)
	{
		second_collector->add_hit(&result);
	}
	// The sweep must close the gap along the normal.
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
	// Within cast tolerance, the first plane gives the hit fraction.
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
		// Each estimate places the moving shape relative to its start.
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
			// The remaining travel must cover the new gap.
			float const closing_distance = -moved_approach;
			float const distance_already_closed = result.hit.distance() * closing_distance;
			if (moved_closest.hit.distance() + distance_already_closed > closing_distance)
			{
				return;
			}
			float const fraction = moved_closest.hit.distance() / closing_distance + result.hit.distance();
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
	// The last estimate stands even when iterations run out.
	collector->add_hit(&result);
}
