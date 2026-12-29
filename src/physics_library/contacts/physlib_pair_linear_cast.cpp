// @flags /O2 /GL- /GX
// A linear cast sweeps the first shape past the second to find when they touch.
// Two functions share the stepping calculation. physlib_pair_linear_cast looks up a closest point query by the two
// shape types. physlib_pair_agent_linear_cast asks the pair's own collision agent instead.
// Each closest point query gives the gap and normal used to advance the moving shape
// without crossing the plane that separates the shapes.

#include <xmmintrin.h>
#include "physlib_dispatcher_views.h"
#include "physlib_agent_queries.h"
#include "physlib_closest_hit_collector.h"
#include "physlib_pair_linear_cast.h"
#include "physlib_dot_products.h"
#include "physlib_matrix_compare.h"

// The cast asks only for the shape's type (e_physlib_shape_type).
// Slots 0 through 4 stand for the destructor, copy_name, set_name, get_type_descriptor
// and add_referenced_object in c_physlib_object_base.
class c_physlib_cast_shape
{
public:
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual long type() const { return 0; }
};

// One body of the cast, with the fields of s_physlib_collidable_body in physlib_collidable_body.h.
// The constructor describes a moved copy of a body and makes that body its parent.
struct s_physlib_linear_cast_body
{
	c_physlib_cast_shape const *shape;
	long key;
	s_physlib_placement_vectors const *placement;
	s_physlib_linear_cast_body const *parent;

	s_physlib_linear_cast_body(s_physlib_linear_cast_body const *parent_, s_physlib_placement_vectors const *placement_)
	{
		parent = parent_;
		placement = placement_;
	}

	void set_key(long key_, c_physlib_cast_shape const *shape_)
	{
		key = key_;
		shape = shape_;
	}
};

// One vector of a hit. In a position the fourth component carries a distance or a fraction.
struct s_physlib_cast_hit_vector
{
	__m128 value;

	s_physlib_cast_hit_vector &operator=(s_physlib_cast_hit_vector const &other)
	{
		value = other.value;
		return *this;
	}
};

// A contact point and its normal. The fourth component of the point holds a separation distance
// for a proximity query and a fraction of the full movement for a sweep hit.
// In both casts, result.hit.distance() is that fraction once the starting contact is dealt with.
class c_physlib_linear_cast_hit
{
public:
	s_physlib_cast_hit_vector position;
	s_physlib_cast_hit_vector normal;

	c_physlib_linear_cast_hit() {}

	float distance() const { return position.value.m128_f32[s_physlib_closest_hit::k_physlib_hit_distance_lane]; }
	void take_point(s_physlib_cast_hit_vector const &value) { position = value; }
	void take_point(__m128 const &value) { position.value = value; }
	void set_normal(s_physlib_cast_hit_vector const &value) { normal = value; }
	void set_normal(__m128 const &value) { normal.value = value; }
	void set_distance(float value) { position.value.m128_f32[s_physlib_closest_hit::k_physlib_hit_distance_lane] = value; }
};

// What a collector receives: the hit and the two bodies.
struct s_physlib_pair_cast_result
{
	c_physlib_linear_cast_hit hit;
	s_physlib_linear_cast_body const &moving;
	s_physlib_linear_cast_body const &target;

	s_physlib_pair_cast_result(s_physlib_linear_cast_body const &moving_, s_physlib_linear_cast_body const &target_) :
		moving(moving_),
		target(target_)
	{
	}
};

// Receives the hits of a cast. The collector can shorten the sweep by lowering early_out, the largest fraction
// it accepts.
class c_physlib_cast_result_collector
{
public:
	virtual void destroy(unsigned int flags) {}
	virtual void add_hit(s_physlib_pair_cast_result const *hit) {}

	float early_out;
};

// Keeps the nearest of the points that a closest point query reports. Its cutoff early_out is a distance.
class c_physlib_cast_nearest_collector : public c_physlib_closest_hit_collector
{
public:
	c_physlib_cast_nearest_collector() { reset(); }
	void reset()
	{
		has_hit = false;
		hit.position.m128_f32[s_physlib_closest_hit::k_physlib_hit_distance_lane] = k_real_max;
		early_out = k_real_max;
	}
};

struct s_physlib_cast_distance_query;
struct s_physlib_cast_dispatch_table;

typedef void (__cdecl *s_physlib_cast_proximity_callback)(
	s_physlib_linear_cast_body const *moving, s_physlib_linear_cast_body const *target,
	s_physlib_cast_distance_query const *header, c_physlib_cast_nearest_collector *collector);

// The dispatcher (s_physlib_collision_dispatcher), of which the first cast needs only the closest point queries.
struct s_physlib_cast_dispatch_table
{
	char before_closest[offsetof(s_physlib_agent_reset_view, closest)];
	// The third of the dispatcher's four tables selects a closest-point query by both shape types.
	s_physlib_cast_proximity_callback handlers[s_physlib_collision_dispatcher::k_physlib_shape_type_count]
		[s_physlib_collision_dispatcher::k_physlib_shape_type_count];
};

CHECK_LAYOUT(offsetof(s_physlib_cast_dispatch_table, handlers) ==
	offsetof(s_physlib_collision_dispatcher, handler_tables) +
	_physlib_agent_handler_closest_points * sizeof(((s_physlib_cast_dispatch_table *)0)->handlers));

// The world's settings for collision queries, s_physlib_collision_step_settings in physlib_world_construction.cpp.
// The casts read the last two.
struct s_physlib_linear_cast_limits
{
	char contact_and_weld_settings[0x18];
	float cast_tolerance; // A gap this small counts as touching.
	long cast_iteration_count;
};

// The settings of a closest point query, which stand at the start of the input of a cast.
struct s_physlib_cast_distance_query
{
	s_physlib_cast_dispatch_table const *dispatcher;
	long collision_filter;
	float query_tolerance; // The closest point query looks for gaps up to this distance.
	s_physlib_linear_cast_limits const *config;
};

// The input of both casts. displacement is the full movement of the first shape, not a unit vector.
// The main collector gets a hit only if the movement closes the gap along the starting normal
// by more than minimum_approach.
// The volume cast supplies the length of displacement as extra_tolerance
// so the first query can find a gap as large as the sweep plus the requested tolerance.
// The optional starting-contact collector still uses the requested tolerance alone.
// Reversed casts copy these floats as words in s_physlib_swapped_cast_query or s_physlib_linear_cast_query.
struct s_physlib_linear_cast_input
{
	s_physlib_cast_distance_query header;
	__m128 displacement;
	float minimum_approach;
	float extra_tolerance;
};

// Sweeps the moving body toward the target and reports a hit as a fraction of the full movement.
// Both shape types select the closest point routine. Before testing for approach, the cast sends
// the nearest starting contact with its signed gap to the optional start collector if the gap is below
// the original tolerance.
// If the iteration limit runs out, the main collector still receives the last estimate.
// @retail 0x2fe830
void __cdecl physlib_pair_linear_cast(void const *moving_body, void const *target_body, void const *query, void *hit_collector, void *start_collector)
{
	s_physlib_linear_cast_body const *moving = (s_physlib_linear_cast_body const *)moving_body;
	s_physlib_linear_cast_body const *target = (s_physlib_linear_cast_body const *)target_body;
	s_physlib_linear_cast_input const *input = (s_physlib_linear_cast_input const *)query;
	c_physlib_cast_result_collector *collector = (c_physlib_cast_result_collector *)hit_collector;
	c_physlib_cast_result_collector *starting_contact_collector = (c_physlib_cast_result_collector *)start_collector;
	c_physlib_cast_nearest_collector closest;

	// The first search includes gaps that the sweep can close.
	s_physlib_cast_distance_query header = input->header;
	header.query_tolerance += input->extra_tolerance;
	long const first_type = moving->shape->type();
	long const second_type = target->shape->type();
	s_physlib_cast_proximity_callback const handler = input->header.dispatcher->handlers[first_type][second_type];
	handler(moving, target, &header, &closest);
	if (!closest.has_hit)
	{
		return;
	}
	s_physlib_pair_cast_result result(*moving, *target);
	result.hit.set_normal(closest.hit.normal);
	result.hit.take_point(closest.hit.position);
	result.hit.set_distance(closest.hit.distance());
	if (closest.hit.distance() < input->header.query_tolerance && starting_contact_collector != 0)
	{
		starting_contact_collector->add_hit(&result);
	}

	// Project the entire sweep onto the starting normal. A negative projection closes the gap.
	// If the gap is already within cast_tolerance, finish with this plane's fraction (or 0 if overlapping).
	float const approach = physlib_vector_dot3(closest.hit.normal, input->displacement);
	float const end_distance = closest.hit.distance() + approach;
	if (end_distance > 0.0f)
	{
		return;
	}
	if (approach + input->minimum_approach >= 0.0f)
	{
		return;
	}
	if (closest.hit.distance() <= input->header.config->cast_tolerance)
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

	// Each new separating plane refines the estimate of the hit fraction.
	result.hit.set_distance(closest.hit.distance() / (closest.hit.distance() - end_distance));
	{
		c_physlib_cast_nearest_collector moved_closest;
		s_physlib_placement_vectors const &source = *moving->placement;
		s_physlib_placement_vectors moved(source);
		s_physlib_linear_cast_body moved_body(moving, &moved);
		moved_body.set_key(moved_body.parent->key, moving->shape);
		for (int i = input->header.config->cast_iteration_count - 1; i >= 0; i--)
		{
			moved_closest.reset();
			// Each fraction is measured from the original placement. The zero shuffle mask
			// copies the fraction into all four lanes to scale the displacement.
			// The new closest point supplies a fresh separating plane for the rest of the sweep.
			s_physlib_placement_vectors const *placement = moving->placement;
			__m128 const fraction_x = _mm_set_ss(result.hit.distance());
			moved.rows[_physlib_placement_row_translation] =
				_mm_add_ps(placement->rows[_physlib_placement_row_translation],
				_mm_mul_ps(_mm_shuffle_ps(fraction_x, fraction_x, k_physlib_splat_x), input->displacement));
			handler(&moved_body, target, &header, &moved_closest);
			if (!moved_closest.has_hit)
			{
				return;
			}
			float const moved_approach = physlib_vector_dot3(moved_closest.hit.normal, input->displacement);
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
			if (moved_closest.hit.distance() <= input->header.config->cast_tolerance)
			{
				break;
			}
		}
	}
	collector->add_hit(&result);
}

// The cast calls only get_closest. Slots 0 and 1 stand for the destructor and
// get_penetrations in the virtual table of c_shape_pair_queries.
class c_physlib_cast_proximity_query
{
public:
	virtual void destructor_slot() {}
	virtual void get_penetrations_slot() {}
	virtual void get_closest(s_physlib_linear_cast_body const *moving, s_physlib_linear_cast_body const *target,
		s_physlib_cast_distance_query const *header, c_physlib_cast_nearest_collector *collector) {}
};

// Sweeps the first body toward the second and reports a hit as a fraction of the full movement.
// This cast asks the pair agent for closest points at each step. It checks for a missing hit
// only at the starting position. As in physlib_pair_linear_cast, the optional start collector
// receives the nearest starting contact with its separation distance if the gap is below the original tolerance.
// @retail 0x2fec10
void c_physlib_pair_cast_agent::physlib_pair_agent_linear_cast(void const *first_body, void const *second_body,
	void const *cast_input, void *hit_collector, void *start_collector)
{
	// This view exposes the closest point method in the agent's virtual table.
	c_physlib_cast_proximity_query *query = (c_physlib_cast_proximity_query *)this;
	s_physlib_linear_cast_body const *moving = (s_physlib_linear_cast_body const *)first_body;
	s_physlib_linear_cast_body const *target = (s_physlib_linear_cast_body const *)second_body;
	s_physlib_linear_cast_input const *input = (s_physlib_linear_cast_input const *)cast_input;
	c_physlib_cast_result_collector *collector = (c_physlib_cast_result_collector *)hit_collector;
	c_physlib_cast_result_collector *starting_contact_collector = (c_physlib_cast_result_collector *)start_collector;
	c_physlib_cast_nearest_collector closest;

	// The first search includes gaps that the sweep can close.
	s_physlib_cast_distance_query header = input->header;
	header.query_tolerance += input->extra_tolerance;
	query->get_closest(moving, target, &header, &closest);
	if (!closest.has_hit)
	{
		return;
	}
	s_physlib_pair_cast_result result(*moving, *target);
	result.hit.set_normal(closest.hit.normal);
	result.hit.take_point(closest.hit.position);
	result.hit.set_distance(closest.hit.distance());
	// Starting contacts still use the original tolerance.
	if (closest.hit.distance() < input->header.query_tolerance && starting_contact_collector != 0)
	{
		starting_contact_collector->add_hit(&result);
	}
	// The sweep must close the gap along the normal.
	float const approach = physlib_vector_dot3(closest.hit.normal, input->displacement);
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
	if (closest.hit.distance() <= input->header.config->cast_tolerance)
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

	// Each new separating plane refines the estimate of the hit fraction.
	result.hit.set_distance(closest.hit.distance() / (closest.hit.distance() - end_distance));
	{
		c_physlib_cast_nearest_collector moved_closest;
		s_physlib_placement_vectors const &source = *moving->placement;
		s_physlib_placement_vectors moved(source);
		s_physlib_linear_cast_body moved_body(moving, &moved);
		moved_body.set_key(moved_body.parent->key, moving->shape);
		// Each estimate places the moving shape relative to its start.
		// The zero shuffle mask copies the travel fraction into all four lanes to scale the displacement.
		for (int i = input->header.config->cast_iteration_count - 1; i >= 0; i--)
		{
			moved_closest.reset();
			__m128 const translation = moving->placement->rows[_physlib_placement_row_translation];
			__m128 const fraction_x = _mm_set_ss(result.hit.distance());
			moved.rows[_physlib_placement_row_translation] = _mm_add_ps(translation,
				_mm_mul_ps(_mm_shuffle_ps(fraction_x, fraction_x, k_physlib_splat_x), input->displacement));
			query->get_closest(&moved_body, target, &header, &moved_closest);
			float const moved_approach = physlib_vector_dot3(moved_closest.hit.normal, input->displacement);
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
			if (moved_closest.hit.distance() <= input->header.config->cast_tolerance)
			{
				break;
			}
		}
	}
	// The last estimate stands even when iterations run out.
	collector->add_hit(&result);
}
