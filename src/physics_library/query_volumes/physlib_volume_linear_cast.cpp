// @flags /O2 /GL-
// A linear cast tests a query volume along a straight path and reports what it hits. The volume is a collision
// shape placed in the world that keeps a list of the bodies overlapping it. The broad phase finds bodies whose
// bounds overlap the swept box. The world's dispatcher has a cast function for each pair of shape kinds.
#include "physlib_linear_cast_path.h"
#include "placed_query_shape.h"
#include "physlib_dispatcher_views.h"
#include "layout_checks.h"

// What the caller asks of a cast: where it ends, the least approach that counts and the tolerance.
// The caller supplies the start separately. The destination is a world position.
// The pair test reads minimum_approach as a float and rejects motion that closes the gap by too little.
struct s_physlib_volume_cast_request
{
	__m128 end;
	long minimum_approach;
	float tolerance;
};

// The world supplies the first four words of c_physlib_linear_cast_path.
// contact_margin holds the same float that s_physlib_volume_overlap_world reads as
// tolerance->value to widen the bounds. The cast replaces it in the copy with its own tolerance.
struct s_physlib_world_cast_settings
{
	long dispatcher;
	long collision_filter;
	long contact_margin;
	long step_settings;
};

// The minimum approach starts at single-precision epsilon. The volume replaces it
// with the requested value before testing any pairs.
#define k_physlib_cast_default_minimum_approach (1.0f / 8388608.0f)

struct s_physlib_pair_cast_input : c_physlib_linear_cast_path
{
	s_physlib_pair_cast_input()
	{
		// The path stores this float in a word for copying.
		*(float *)&minimum_approach = k_physlib_cast_default_minimum_approach;
	}
};

// The dispatcher expects the shape pointer first in each body, so the volume passes &body.shape.
struct s_physlib_volume_cast_body
{
	c_physlib_query_volume_shape *shape;
};

typedef void (__cdecl *s_physlib_volume_cast_callback)(void *collidable, s_physlib_volume_cast_body *other,
	s_physlib_pair_cast_input const *input, void *collector, void *start_collector);

struct s_physlib_linear_cast_dispatcher
{
	enum { k_physlib_cast_row_shift = 5 };
	char dispatcher_header_and_first_three_tables[offsetof(s_physlib_agent_reset_view, linear_cast)];
	// The single entry marks the start of the flat table of shape pairs.
	s_physlib_volume_cast_callback functions[1];
};

struct s_physlib_volume_cast_world
{
	char world_through_broadphase[offsetof(s_physlib_volume_overlap_world, collision_dispatcher)];
	s_physlib_linear_cast_dispatcher *dispatcher;
	s_physlib_world_cast_settings *settings;
};

class c_physlib_linear_cast_volume : public c_physlib_placed_query_volume
{
public:
	s_physlib_volume_cast_body **bodies;
	long body_count;

	void physlib_transform_volume_linear_cast(__m128 const *start, s_physlib_volume_cast_request const *cast, void *collector, void *start_collector);
};

// The cast tests the moving shape against bodies whose bounds overlap its path.
// The volume must belong to a world. It stays at the start with its overlaps updated for the
// full displacement. Both the world tolerance and the cast tolerance widen the swept bounds.
// The collector receives hits along the path. The optional start_collector receives initial contacts.
// @retail 0x30b810
void c_physlib_linear_cast_volume::physlib_transform_volume_linear_cast(__m128 const *start, s_physlib_volume_cast_request const *cast, void *collector,
	void *start_collector)
{
	transform.translation = *start;
	s_physlib_query_volume_bounds bounds;
	((c_physlib_query_volume_shape *)body.shape)->get_bounds(transform,
		((s_physlib_volume_overlap_world *)world)->tolerance->value + cast->tolerance, &bounds);
	__m128 path = _mm_sub_ps(cast->end, *start);
	__m128 zero = _mm_setzero_ps();
	bounds.minimum = _mm_add_ps(bounds.minimum, _mm_min_ps(zero, path));
	bounds.maximum = _mm_add_ps(bounds.maximum, _mm_max_ps(zero, path));
	physlib_volume_update_overlaps(&bounds);

	// Start with the world's pair query settings. The cast supplies its own tolerance
	// and minimum approach. The pair's closest point search adds the path length to the tolerance.
	s_physlib_volume_cast_world *volume_world = (s_physlib_volume_cast_world *)world;
	s_physlib_pair_cast_input input;
	s_physlib_world_cast_settings const *from = volume_world->settings;
	c_physlib_linear_cast_path *to = &input;
	to->dispatcher = from->dispatcher;
	to->collision_filter = from->collision_filter;
	to->tolerance = from->contact_margin;
	to->config = from->step_settings;
	// set copies the tolerance as float bits.
	input.set(&path, *(long const *)&cast->tolerance);
	input.minimum_approach = cast->minimum_approach;

	s_physlib_linear_cast_dispatcher *dispatcher = volume_world->dispatcher;
	// The cast visits the updated overlap list in reverse order. Each row of the dispatch table
	// has 32 slots, indexed by the other body's shape kind.
	for (int i = body_count - 1; i >= 0; i--)
	{
		s_physlib_volume_cast_body **other = &bodies[i];
		long other_kind = (long)(*other)->shape->shape_kind();
		dispatcher->functions[((long)shape_kind << s_physlib_linear_cast_dispatcher::k_physlib_cast_row_shift) + other_kind](
			&body.shape, *other, &input, collector, start_collector);
	}
}

// Tests the volume along the path from start. Sends hits along the path to collector and contacts at the
// start to the optional start_collector.
void c_contact_query_transform_volume::cast_bodies(__m128 const *start, s_physlib_volume_cast_request const *cast,
	void *collector, void *start_collector)
{
	// The cast view exposes the body pointers and count in the volume's array.
	((c_physlib_linear_cast_volume *)this)->physlib_transform_volume_linear_cast(start, cast, collector,
		start_collector);
}
