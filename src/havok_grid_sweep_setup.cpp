// @flags /O2 /GL-
// A box sweep starts at the root of the collision grid with the full path available.
// Clearing a contact manifold returns its saved contact IDs to their owner.
#include "havok_contact_manifold.h"
#include "single_contact_pair.h"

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
	virtual long count() { return 0; }
};

// The direction field supplies the box half extents along the three grid axes.
struct s_havok_grid_sweep_input
{
	__m128 start;
	__m128 end;
	__m128 direction;
	char unknown30[0x34 - 0x30];
	c_havok_swept_shape_type **swept_body;
	s_havok_sweep_grid_holder **holder;
};

struct s_havok_grid_sweep_segment
{
	__m128 start;
	__m128 end;
};

// The traversal uses direction for splits along one or two axes. For three-axis splits,
// length starts at three times the sum of the unscaled half extents.
struct s_havok_grid_sweep_state
{
	__m128 offset;
	__m128 direction;
	float length;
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

inline float havok_grid_sum_half_extents(__m128 const &v)
{
	float sum;
	_mm_store_ss(&sum, _mm_add_ss(_mm_shuffle_ps(v, v, 0xaa), _mm_add_ss(_mm_shuffle_ps(v, v, 0x55), v)));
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
	long count;
	float fraction;
	float last_fraction;
	long collector;
	long start_collector;
	s_havok_grid_sweep_input const *input;

	void havok_grid_sweep_box(s_havok_grid_sweep_input const *input_, long hit_collector, long initial_contact_collector);
};

// The root uses one coordinate unit per 65536 fixed-point units for both endpoints and half extents.
// The optional second collector receives the closest points at the start of the path.
// @retail 0x3028c0
void c_havok_grid_sweep_walker::havok_grid_sweep_box(s_havok_grid_sweep_input const *input_, long hit_collector, long initial_contact_collector)
{
	input = input_;
	grid = (*input_->holder)->grid;
	collector = hit_collector;
	start_collector = initial_contact_collector;
	count = (*input_->swept_body)->count();
	fraction = 1.0f;
	last_fraction = 1.0f;
	s_havok_grid_sweep_state walk;
	walk.offset = _mm_setzero_ps();
	inverse_cell_size = 1.0f / grid->origin.m128_f32[3];
	float const scale = grid->origin.m128_f32[3] * 1.52587890625e-05f;
	walk.scale = scale;
	walk.direction = _mm_mul_ps(havok_grid_setup_broadcast_scale(scale), input_->direction);
	char const *const &cells = grid->cells;
	walk.length = havok_grid_sum_half_extents(input_->direction) * 3.0f;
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

// Returns saved contact IDs to their owner from last to first and leaves the contact count at zero.
// @retail 0x3029d0
void __cdecl havok_contact_manifold_clear(s_havok_contact_manifold_point *entries, int *count, c_havok_single_contact_owner *owner)
{
	while (*count != 0)
	{
		--*count;
		owner->release_id(entries[*count].id);
	}
}
