// @flags /O2 /GL-
// A MOPP linear cast supplies the path of the moving box's centre and its padded half extents.
// The sweep starts at the root of the collision grid with the full path available.
#include <xmmintrin.h>

// 1 / 65536: converts fixed-point grid units per world unit to root-cell units per world unit.
#define k_havok_grid_root_unit_scale 1.52587890625e-05f

// The fourth component of the origin gives the number of fixed-point units per world unit.
struct s_havok_sweep_grid
{
	__m128 origin;
	char unknown10[0x30 - 0x10];
	char cells[1];
};

struct s_havok_sweep_grid_holder
{
	char unknown0[0x10];
	s_havok_sweep_grid const *grid;
};

class c_havok_swept_shape_type
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual long shape_kind() { return 0; }
};

struct s_havok_grid_sweep_input
{
	__m128 start;
	__m128 end;
	__m128 half_extents;
	char unknown30[0x34 - 0x30];
	c_havok_swept_shape_type **swept_body;
	s_havok_sweep_grid_holder **holder;
};

struct s_havok_grid_sweep_segment
{
	__m128 start;
	__m128 end;
};

// Three-axis splits start with three times the sum of the unscaled half extents.
struct s_havok_grid_sweep_state
{
	__m128 offset;
	__m128 half_extents;
	float diagonal_reach;
	long depth;
	float scale;
	long key_base;
	long command_value;
};

inline __m128 havok_grid_setup_broadcast_scale(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

inline float havok_grid_sum_half_extents(__m128 const &half_extents)
{
	float sum;
	_mm_store_ss(&sum, _mm_add_ss(
		_mm_shuffle_ps(half_extents, half_extents, 0xaa),
		_mm_add_ss(_mm_shuffle_ps(half_extents, half_extents, 0x55), half_extents)));
	return sum;
}

class c_havok_grid_sweep_traversal
{
public:
	void havok_grid_walk_sweep_cells(s_havok_grid_sweep_state *walk, char const *cells, s_havok_grid_sweep_segment const *segment);
};

class c_havok_grid_sweep_walker
{
public:
	char unknown0[0x10];
	s_havok_sweep_grid const *grid;
	float inverse_cell_size;
	long swept_shape_type;
	float fraction;
	float last_fraction;
	long collector;
	long start_collector;
	s_havok_grid_sweep_input const *input;

	void havok_grid_sweep_box(s_havok_grid_sweep_input const *input_, long hit_collector, long initial_contact_collector);
};

// The root uses one coordinate unit per 65536 fixed-point units for the endpoints and axis-aligned
// half extents. The three-axis reach uses the input half extents before this conversion.
// The optional second collector receives the closest points at the start of the path.
// @retail 0x3028c0
void c_havok_grid_sweep_walker::havok_grid_sweep_box(s_havok_grid_sweep_input const *input_, long hit_collector, long initial_contact_collector)
{
	input = input_;
	grid = (*input_->holder)->grid;
	collector = hit_collector;
	start_collector = initial_contact_collector;
	swept_shape_type = (*input_->swept_body)->shape_kind();
	fraction = 1.0f;
	last_fraction = 1.0f;
	s_havok_grid_sweep_state walk;
	walk.offset = _mm_setzero_ps();
	inverse_cell_size = 1.0f / grid->origin.m128_f32[3];
	float const scale = grid->origin.m128_f32[3] * k_havok_grid_root_unit_scale;
	walk.scale = scale;
	walk.half_extents = _mm_mul_ps(havok_grid_setup_broadcast_scale(scale), input_->half_extents);
	char const *const &cells = grid->cells;
	walk.diagonal_reach = havok_grid_sum_half_extents(input_->half_extents) * 3.0f;
	s_havok_grid_sweep_segment segment;
	__m128 const origin = grid->origin;
	segment.start = _mm_sub_ps(input_->start, origin);
	segment.end = _mm_sub_ps(input_->end, origin);
	segment.start = _mm_mul_ps(havok_grid_setup_broadcast_scale(scale), segment.start);
	segment.end = _mm_mul_ps(havok_grid_setup_broadcast_scale(scale), segment.end);
	walk.key_base = 0;
	walk.depth = 0;
	walk.command_value = 0;
	((c_havok_grid_sweep_traversal *)this)->havok_grid_walk_sweep_cells(&walk, cells, &segment);
}
