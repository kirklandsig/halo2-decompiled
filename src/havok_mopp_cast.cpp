// @flags /O2 /GL- /GX
// Havok (third-party physics library): a second copy of havok_tree_query_closest_points_swapped's query: the
// two sides swapped for the tree query, into a collector of the nearest
// result; and a cast of a box through a grid.
#include "havok_timer_marks.h"
#include <xmmintrin.h>
#include "havok_flip_collectors.h"

struct s_havok_child_query_body;
struct s_havok_distance_query_input;

void __cdecl havok_tree_query_closest_points(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_distance_query_input const *input, void *collector);

// a collector that starts with no result: the largest float as its distance
class c_havok_mopp_nearest_base
{
public:
	c_havok_mopp_nearest_base() : distance(3.40282347e+38f) {}
	virtual ~c_havok_mopp_nearest_base() {}

	float distance;
};

class c_havok_mopp_nearest_collector : public c_havok_mopp_nearest_base
{
public:
	c_havok_mopp_nearest_collector(long value_) : value(value_) {}

	long value;
};

// Finds closest points to a mopp given as the first shape and turns the results back.
// @retail 0x2eb610
void __cdecl havok_mopp_query_closest_points_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_distance_query_input const *input, long value)
{
	/* the caller's collector, wrapped in the one that turns what the
	   swapped query finds back (retail table 0x412970) */
	c_havok_flip_point_collector collector((c_havok_collision_point_collector *)value);
	havok_tree_query_closest_points(b, a, input, &collector);
}

// three axes and a position (0x2da4d0)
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

// a box given by its two corners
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
	virtual long count() { return 0; }
	// the shape's bounds under a transform, widened by a tolerance
	virtual void bounds(c_query_transform const *transform, float tolerance, s_havok_mopp_cast_box *out) const {}
};

// where a body sits: two vectors, then its transform
struct s_havok_mopp_cast_placement
{
	__m128 field_0;
	__m128 field_10;
	c_query_transform transform;
};

// one side of a query
struct s_havok_mopp_cast_side
{
	c_havok_mopp_cast_shape const *shape;
	long key;
	s_havok_mopp_cast_placement const *placement;
	s_havok_mopp_cast_side const *parent;
};

// a cast's input: the tolerance and the path the first side moves along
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

// a segment and the direction it sweeps (havok_grid_sweep_box)
struct s_havok_grid_sweep_input
{
	__m128 start;
	__m128 end;
	__m128 direction;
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
	long count;
	float field_1c;
	float field_20;
	long field_24;
	long field_28;
	s_havok_grid_sweep_input const *input;

	void havok_grid_sweep_box(s_havok_grid_sweep_input const *input_, long arg_1, long arg_2);
};

// a vector of four copies of a float
inline __m128 havok_vector_splat(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

// the first side's box, taken into the second side's frame, swept along the
// path through the second side's grid
// @retail 0x2eb670
void __cdecl havok_mopp_query_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector)
{
	havok_timer_try_append("TtMopp");
	s_havok_mopp_cast_side const *const first = (s_havok_mopp_cast_side const *)a;
	s_havok_mopp_cast_side const *const second = (s_havok_mopp_cast_side const *)b;
	s_havok_mopp_cast_input const *const cast = (s_havok_mopp_cast_input const *)input;
	c_query_transform transform;
	transform.inverse_product(&second->placement->transform, &first->placement->transform);
	s_havok_mopp_cast_box bounds;
	first->shape->bounds(&transform, cast->tolerance, &bounds);
	s_havok_turned_direction path;
	path.inverse_rotate(&second->placement->transform, &cast->path);
	s_havok_grid_sweep_input walk;
	__m128 const half = havok_vector_splat(0.5f);
	walk.start = _mm_add_ps(_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_havok_interpolation_ones, half), bounds.minimum), _mm_mul_ps(half, bounds.maximum));
	walk.end = _mm_add_ps(walk.start, path.value);
	walk.swept_body = (c_havok_swept_shape_type **)first;
	walk.holder = (s_havok_sweep_grid_holder **)second;
	walk.direction = _mm_add_ps(_mm_mul_ps(havok_vector_splat(0.5f), _mm_sub_ps(bounds.maximum, bounds.minimum)), _mm_set1_ps(cast->tolerance));
	walk.cast = cast;
	c_havok_grid_sweep_walker walker;
	walker.havok_grid_sweep_box(&walk, (long)collector, (long)second_collector);
	havok_timer_try_append("Et");
}
