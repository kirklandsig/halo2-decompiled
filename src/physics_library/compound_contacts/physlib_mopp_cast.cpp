// @flags /O2 /GL- /GX
// A MOPP stores a collision tree as a sequence of commands.
// The closest-point query takes the tree first and swaps the bodies for the search.
// The linear cast takes the tree second and sweeps the moving body's bounding box
// through the tree of cells that the sweep calls the grid.
#include "physlib_query_transform.h"
#include "physlib_shuffle_orders.h"
#include "physlib_timer_marks.h"
#include "physlib_grid_sweep.h"
#include "physlib_flip_collectors.h"
#include "physlib_mopp_cast.h"
#include "physlib_tree_distance_and_cast.h"

// Nothing uses these two classes. Both queries report to their caller's collector instead.
// The classes hold an initial distance and a value supplied by the caller.
// The largest finite distance means there is no hit yet. Neither class processes hits here.
class c_physlib_mopp_nearest_base
{
public:
	c_physlib_mopp_nearest_base() : distance(FLT_MAX) {}
	virtual ~c_physlib_mopp_nearest_base() {}

	float distance;
};

class c_physlib_mopp_nearest_collector : public c_physlib_mopp_nearest_base
{
public:
	c_physlib_mopp_nearest_collector(long caller_word) : stored_caller_word(caller_word) {}

	long stored_caller_word;
};

// Find the closest points against the first body's MOPP and report them in the caller's body order.
// Reverse the bodies for the search so the tree comes second.
// @retail 0x2eb610
void __cdecl physlib_mopp_query_closest_points_swapped(s_physlib_child_query_body const *mopp_body, s_physlib_child_query_body const *other_body, s_physlib_distance_query_input const *input, long point_collector)
{
	// The query passes the address of the hit receiver (collector) as a long.
	c_physlib_flip_point_collector collector((c_physlib_collision_point_collector *)point_collector);
	physlib_tree_query_closest_points(other_body, mopp_body, input, &collector);
}

// Four ones, aligned so that the cast can read them as one vector.
// One minus the weight of one corner of the box gives the weight of the other corner.
extern __declspec(align(16)) const float g_physlib_interpolation_ones[k_physlib_matrix_lane_count];

struct s_physlib_mopp_cast_box
{
	__m128 minimum;
	__m128 maximum;
};

class c_physlib_mopp_cast_shape
{
public:
	// The first five entries stand in for the operations of c_physlib_object_base.
	// In order, they are the destructor, copy_name, set_name, get_type_descriptor and add_referenced_object.
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual long shape_kind() { return 0; }
	// Writes the shape's bounding box after the transform. The tolerance expands the box.
	virtual void bounds(c_query_transform const *transform, float tolerance, s_physlib_mopp_cast_box *out) const {}
};

struct s_physlib_mopp_cast_side
{
	c_physlib_mopp_cast_shape const *shape;
	long key;
	s_physlib_query_placement const *placement;
	s_physlib_mopp_cast_side const *parent;
};

struct s_physlib_mopp_cast_input
{
	void *dispatcher;
	void *filter;
	float tolerance;
	long config; // Address of the pair cast's tolerance and iteration settings.
	__m128 path; // Full displacement of the moving body.
};

// Repeats one scalar in all four lanes.
inline __m128 physlib_vector_splat(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_shuffle_splat_x);
}

// Sweeps the moving body's bounding box through the MOPP grid to find hits along the cast.
// The grid walker converts the box and path from the tree body's frame to cell units.
// The tolerance expands the shape bounds and then the half extents again.
// @retail 0x2eb670
void __cdecl physlib_mopp_query_linear_cast(void const *swept_body, void const *mopp_body, void const *input, void *collector, void *start_collector)
{
	physlib_timer_try_append("TtMopp");
	// The dispatch table passes untyped bodies and cast settings.
	s_physlib_mopp_cast_side const *const first = (s_physlib_mopp_cast_side const *)swept_body;
	s_physlib_mopp_cast_side const *const tree_body = (s_physlib_mopp_cast_side const *)mopp_body;
	s_physlib_mopp_cast_input const *const cast = (s_physlib_mopp_cast_input const *)input;
	c_query_transform transform;
	transform.inverse_product(&tree_body->placement->transform, &first->placement->transform);
	s_physlib_mopp_cast_box bounds;
	first->shape->bounds(&transform, cast->tolerance, &bounds);
	s_physlib_turned_direction path;
	path.inverse_rotate(&tree_body->placement->transform, &cast->path);
	s_physlib_grid_sweep_input walk;
	// The sweep follows the middle of the box.
	__m128 const half = physlib_vector_splat(0.5f);
	walk.start = _mm_add_ps(
		_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_physlib_interpolation_ones, half), bounds.minimum),
		_mm_mul_ps(half, bounds.maximum));
	walk.end = _mm_add_ps(walk.start, path.value);
	// Setup reads the shape pointer at the start of each body. The walk later needs the full bodies.
	walk.swept_body = (c_physlib_swept_shape_type **)first;
	walk.tree_body = (s_physlib_sweep_grid_holder **)tree_body;
	walk.half_extents = _mm_add_ps(
		_mm_mul_ps(physlib_vector_splat(0.5f), _mm_sub_ps(bounds.maximum, bounds.minimum)),
		_mm_set1_ps(cast->tolerance));
	walk.cast = cast;
	c_physlib_grid_sweep_walker walker;
	// The walker takes both collector addresses as words.
	walker.physlib_grid_sweep_box(&walk, (long)collector, (long)start_collector);
	physlib_timer_try_append("Et");
}
