// @flags /O2 /GL- /GX
// MOPP queries use the tree as the second body. Closest-point queries can reverse the pair,
// while linear casts sweep the moving body's bounding box through the tree's grid.
#include "havok_timer_marks.h"
#include <xmmintrin.h>
#include "havok_flip_collectors.h"
#include "havok_mopp_cast.h"
#include "havok_tree_distance_and_cast.h"

struct s_havok_child_query_body;
struct s_havok_distance_query_input;

// The largest finite distance means the collector has no hit yet.
class c_havok_mopp_nearest_base
{
public:
	c_havok_mopp_nearest_base() : distance(FLT_MAX) {}
	virtual ~c_havok_mopp_nearest_base() {}

	float distance;
};

class c_havok_mopp_nearest_collector : public c_havok_mopp_nearest_base
{
public:
	c_havok_mopp_nearest_collector(long value_) : value(value_) {}

	long value;
};

// When the MOPP comes first, reverse the query and report points in the caller's body order.
// @retail 0x2eb610
void __cdecl havok_mopp_query_closest_points_swapped(s_havok_child_query_body const *mopp_body, s_havok_child_query_body const *other_body, s_havok_distance_query_input const *input, long point_collector)
{
	c_havok_flip_point_collector collector((c_havok_collision_point_collector *)point_collector);
	havok_tree_query_closest_points(other_body, mopp_body, input, &collector);
}

struct c_query_transform
{
	__m128 axes[3];
	__m128 position;
	void inverse_product(const c_query_transform *a, const c_query_transform *b);
};

struct s_havok_turned_direction
{
	__m128 value;
	void inverse_rotate(const c_query_transform *matrix, const __m128 *direction);
};

extern __declspec(align(16)) const float g_havok_interpolation_ones[4];

struct s_havok_mopp_cast_box
{
	__m128 minimum;
	__m128 maximum;
};

class c_havok_mopp_cast_shape
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual long shape_kind() { return 0; }
	// The tolerance expands the bounds after the transform.
	virtual void bounds(c_query_transform const *transform, float tolerance, s_havok_mopp_cast_box *out) const {}
};

struct s_havok_mopp_cast_placement
{
	__m128 field_0;
	__m128 field_10;
	c_query_transform transform;
};

struct s_havok_mopp_cast_side
{
	c_havok_mopp_cast_shape const *shape;
	long key;
	s_havok_mopp_cast_placement const *placement;
	s_havok_mopp_cast_side const *parent;
};

struct s_havok_mopp_cast_input
{
	void *dispatcher;
	void *filter;
	float tolerance;
	long field_c;
	__m128 path;
};

class c_havok_swept_shape_type;
struct s_havok_sweep_grid_holder;

// The endpoints trace the box centre and the half extents include padding.
struct s_havok_grid_sweep_input
{
	__m128 start;
	__m128 end;
	__m128 half_extents;
	s_havok_mopp_cast_input const *cast;
	c_havok_swept_shape_type **swept_body;
	s_havok_sweep_grid_holder **holder;
};

struct s_havok_sweep_grid;

class c_havok_grid_sweep_walker
{
public:
	char unknown0[0x10];
	s_havok_sweep_grid const *grid;
	float inverse_cell_size;
	long swept_shape_type;
	float field_1c;
	float field_20;
	long field_24;
	long field_28;
	s_havok_grid_sweep_input const *input;

	void havok_grid_sweep_box(s_havok_grid_sweep_input const *input_, long hit_collector, long start_collector);
};

inline __m128 havok_vector_splat(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

// Express the box and its displacement in the tree body's frame. The grid walker converts
// them to cell units. The tolerance expands the shape bounds and then the half extents again.
// @retail 0x2eb670
void __cdecl havok_mopp_query_linear_cast(void const *swept_body, void const *mopp_body, void const *input, void *collector, void *start_collector)
{
	havok_timer_try_append("TtMopp");
	s_havok_mopp_cast_side const *const first = (s_havok_mopp_cast_side const *)swept_body;
	s_havok_mopp_cast_side const *const tree_body = (s_havok_mopp_cast_side const *)mopp_body;
	s_havok_mopp_cast_input const *const cast = (s_havok_mopp_cast_input const *)input;
	c_query_transform transform;
	transform.inverse_product(&tree_body->placement->transform, &first->placement->transform);
	s_havok_mopp_cast_box bounds;
	first->shape->bounds(&transform, cast->tolerance, &bounds);
	s_havok_turned_direction path;
	path.inverse_rotate(&tree_body->placement->transform, &cast->path);
	s_havok_grid_sweep_input walk;
	__m128 const half = havok_vector_splat(0.5f);
	walk.start = _mm_add_ps(
		_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_havok_interpolation_ones, half), bounds.minimum),
		_mm_mul_ps(half, bounds.maximum));
	walk.end = _mm_add_ps(walk.start, path.value);
	walk.swept_body = (c_havok_swept_shape_type **)first;
	walk.holder = (s_havok_sweep_grid_holder **)tree_body;
	walk.half_extents = _mm_add_ps(
		_mm_mul_ps(havok_vector_splat(0.5f), _mm_sub_ps(bounds.maximum, bounds.minimum)),
		_mm_set1_ps(cast->tolerance));
	walk.cast = cast;
	c_havok_grid_sweep_walker walker;
	walker.havok_grid_sweep_box(&walk, (long)collector, (long)start_collector);
	havok_timer_try_append("Et");
}
