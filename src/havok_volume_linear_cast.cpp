// @flags /O2 /GL-
// Havok (third-party physics library): a cast of an object placed by a
// transform along a path: the object moved to the path's start, its bounds
// stretched along the path to find what it may meet, then the cast handed,
// for each body it overlaps (the last first), to the function the world's
// table gives for the two shapes' kinds.
#include "placed_query_shape.h"

// what the cast is given: where it ends, two values and a tolerance
struct s_havok_volume_cast_request
{
	__m128 end;
	long minimum_approach;
	float tolerance;
};

// the world's settings the cast starts from (16 bytes)
struct s_havok_world_cast_settings
{
	long dispatcher;
	long collision_filter;
	long contact_margin;
	long step_settings;
};

// the cast as the shape functions take it (src/havok_linear_cast_path.cpp)
class c_havok_linear_cast_path
{
public:
	char unknown0[8];
	long field_8;
	char unknownc[4];
	__m128 vector;
	char minimum_approach[4];
	float length;

	void set(__m128 const *vector_, long value);
};

struct s_havok_pair_cast_input : c_havok_linear_cast_path
{
	s_havok_pair_cast_input()
	{
		*(float *)minimum_approach = 1.0f / 8388608.0f;
	}
};

// a collidable the object overlaps: its shape first
struct s_havok_volume_cast_body
{
	c_havok_query_volume_shape *shape;
};

typedef void (__cdecl *s_havok_volume_cast_callback)(void *collidable, s_havok_volume_cast_body *other,
	s_havok_pair_cast_input const *input, void *collector, void *start_collector);

struct s_havok_linear_cast_dispatcher
{
	char unknown0[0x318c];
	s_havok_volume_cast_callback functions[1];
};

struct s_havok_volume_cast_world
{
	char unknown0[0xc8];
	s_havok_linear_cast_dispatcher *dispatcher;
	s_havok_world_cast_settings *settings;
};

class c_havok_linear_cast_volume : public c_havok_placed_query_shape
{
public:
	s_havok_volume_cast_body **bodies;
	long body_count;

	void havok_transform_volume_linear_cast(__m128 const *start, s_havok_volume_cast_request const *cast, void *collector, void *start_collector);
};

// Extends the volume bounds along the path and casts its shape against each overlapping body.
// @retail 0x30b810
void c_havok_linear_cast_volume::havok_transform_volume_linear_cast(__m128 const *start, s_havok_volume_cast_request const *cast, void *collector,
	void *start_collector)
{
	transform.translation = *start;
	s_havok_query_volume_bounds bounds;
	((c_havok_query_volume_shape *)body.shape)->get_bounds(transform, ((s_havok_volume_overlap_world *)owning_simulation)->tolerance->value + cast->tolerance,
		&bounds);
	__m128 path = _mm_sub_ps(cast->end, *start);
	__m128 zero = _mm_setzero_ps();
	bounds.minimum = _mm_add_ps(bounds.minimum, _mm_min_ps(zero, path));
	bounds.maximum = _mm_add_ps(bounds.maximum, _mm_max_ps(zero, path));
	havok_volume_update_overlaps(&bounds);
	s_havok_volume_cast_world *world = (s_havok_volume_cast_world *)owning_simulation;
	s_havok_pair_cast_input input;
	s_havok_world_cast_settings const *from = world->settings;
	s_havok_world_cast_settings *to = (s_havok_world_cast_settings *)&input;
	to->dispatcher = from->dispatcher;
	to->collision_filter = from->collision_filter;
	to->contact_margin = from->contact_margin;
	to->step_settings = from->step_settings;
	input.set(&path, *(long const *)&cast->tolerance);
	*(long *)input.minimum_approach = cast->minimum_approach;
	s_havok_linear_cast_dispatcher *dispatcher = world->dispatcher;
	for (int i = body_count - 1; i >= 0; i--)
	{
		s_havok_volume_cast_body **other = &bodies[i];
		long kind = (long)(*other)->shape->slot_5();
		dispatcher->functions[((long)shape_kind << 5) + kind](&body.shape, *other, &input, collector, start_collector);
	}
}

void c_contact_query_transform_volume::cast_bodies(__m128 const *start, s_havok_volume_cast_request const *cast,
	void *collector, void *start_collector)
{
	((c_havok_linear_cast_volume *)this)->havok_transform_volume_linear_cast(start, cast, collector, start_collector);
}
