// @flags /O2 /GL-
// A MOPP is a shape whose surfaces are found through a tree of cells, the collision grid.
// A MOPP linear cast uses these routines to start a box sweep through the collision grid.
// The sweep starts at the root with the full path of the box's center and its padded half extents.
#include <xmmintrin.h>
#include "physlib_shuffle_orders.h"
#include "physlib_grid_sweep.h"

// 1 / 65536: converts fixed-point grid units per world unit to root-cell units per world unit.
#define k_physlib_grid_root_unit_scale 1.52587890625e-05f
// A split on a sum or difference of all three coordinates multiplies its byte limits by 3.
// The box reach for these splits gets the same factor.
#define k_physlib_grid_diagonal_factor 3.0f
enum { k_physlib_grid_units_lane = 3 };

// The fourth component of the origin gives the number of fixed-point units per world unit.
struct s_physlib_sweep_grid
{
	__m128 origin;
	char unknown10[0x30 - 0x10];
	char cells[1];
};

struct s_physlib_sweep_grid_holder
{
	char unknown0[0x10];
	s_physlib_sweep_grid const *grid;
};

// This view of c_shape_query_base in shape_query_base.h needs only shape_kind. The empty slots stand for
// the methods of the base class and keep shape_kind in its place in the virtual table.
class c_physlib_swept_shape_type
{
public:
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual long shape_kind() { return 0; }
};

// Copies the scale into all four lanes for componentwise multiplication.
inline __m128 physlib_grid_setup_broadcast_scale(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_shuffle_splat_x);
}

// Adds the x, y and z components.
inline float physlib_grid_sum_half_extents(__m128 const &half_extents)
{
	float sum;
	_mm_store_ss(&sum, _mm_add_ss(
		_mm_shuffle_ps(half_extents, half_extents, k_shuffle_splat_z),
		_mm_add_ss(_mm_shuffle_ps(half_extents, half_extents, k_shuffle_splat_y), half_extents)));
	return sum;
}

// Converts the box's path and half extents to root cell units and starts the sweep through the grid.
// diagonal_reach widens the limits of splits on a sum or difference of all three coordinates.
// It uses the input half extents before conversion.
// The optional second collector receives starting contacts whose separation is below the query tolerance.
// @retail 0x3028c0
void c_physlib_grid_sweep_walker::physlib_grid_sweep_box(s_physlib_grid_sweep_input const *input_, long hit_collector, long initial_contact_collector)
{
	input = input_;
	grid = (*input_->tree_body)->grid;
	collector = hit_collector;
	start_collector = initial_contact_collector;
	swept_shape_type = (*input_->swept_body)->shape_kind();
	hit_fraction = 1.0f;
	last_applied_fraction = 1.0f;
	s_physlib_grid_sweep_state walk;
	walk.offset.value = _mm_setzero_ps();
	world_units_per_grid_unit = 1.0f / grid->origin.m128_f32[k_physlib_grid_units_lane];
	float const scale = grid->origin.m128_f32[k_physlib_grid_units_lane] * k_physlib_grid_root_unit_scale;
	walk.scale = scale;
	walk.half_extents.value = _mm_mul_ps(physlib_grid_setup_broadcast_scale(scale), input_->half_extents);
	char const *const &cells = grid->cells;
	walk.diagonal_reach = physlib_grid_sum_half_extents(input_->half_extents) * k_physlib_grid_diagonal_factor;
	s_physlib_segment segment;
	__m128 const origin = grid->origin;
	segment.start = _mm_sub_ps(input_->start, origin);
	segment.end = _mm_sub_ps(input_->end, origin);
	segment.start = _mm_mul_ps(physlib_grid_setup_broadcast_scale(scale), segment.start);
	segment.end = _mm_mul_ps(physlib_grid_setup_broadcast_scale(scale), segment.end);
	walk.key_base = 0;
	walk.precision_bits = 0;
	walk.values[0] = 0;
	// The traversal views the same walker through a type that exposes the cast filter and hit limit.
	((c_physlib_grid_sweep_traversal *)this)->physlib_grid_walk_sweep_cells(&walk, cells, &segment);
}
