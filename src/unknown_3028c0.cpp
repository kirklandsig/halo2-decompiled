// @flags /O2 /GL-
// Havok (third-party physics library): starting a walk of a segment through
// a grid, the segment taken into the grid's units; and handing back the ids
// of a list's entries from the last, emptying the list.
#include "contact_points_302a10.h"
#include "single_contact_pair.h"

// a grid: its origin, with its cell size in the fourth lane
struct grid_3028c0
{
	__m128 origin;
	char unknown10[0x30 - 0x10];
	char cells[1];
};

struct grid_holder_3028c0
{
	char unknown0[0x10];
	grid_3028c0 const *grid;
};

class counted_3028c0
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual long count() { return 0; }
};

// a segment and the direction it sweeps
struct input_3028c0
{
	__m128 start;
	__m128 end;
	__m128 direction;
	char unknown30[0x34 - 0x30];
	counted_3028c0 **counted;
	grid_holder_3028c0 **holder;
};

struct segment_3028c0
{
	__m128 start;
	__m128 end;
};

// the walk's state
struct walk_3028c0
{
	__m128 field_0;
	__m128 direction;
	float length;
	long field_24;
	float scale;
	long field_2c;
	long field_30;
};

// a vector of four copies of a float
inline __m128 splat_3028c0(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

// the sum of a vector's first three terms
inline float sum_3028c0(__m128 const &v)
{
	float sum;
	_mm_store_ss(&sum, _mm_add_ss(_mm_shuffle_ps(v, v, 0xaa), _mm_add_ss(_mm_shuffle_ps(v, v, 0x55), v)));
	return sum;
}

class class_301a60
{
public:
	void function_301a60(walk_3028c0 *walk, char const *cells, segment_3028c0 const *segment);
};

class walker_3028c0
{
public:
	char unknown0[0x10];
	grid_3028c0 const *grid;
	float inverse_cell_size;
	long count;
	float field_1c;
	float field_20;
	long field_24;
	long field_28;
	input_3028c0 const *input;

	void function_3028c0(input_3028c0 const *input_, long arg_1, long arg_2);
};

// @retail 0x3028c0
void walker_3028c0::function_3028c0(input_3028c0 const *input_, long arg_1, long arg_2)
{
	input = input_;
	grid = (*input_->holder)->grid;
	field_24 = arg_1;
	field_28 = arg_2;
	count = (*input_->counted)->count();
	field_1c = 1.0f;
	field_20 = 1.0f;
	walk_3028c0 walk;
	walk.field_0 = _mm_setzero_ps();
	inverse_cell_size = 1.0f / grid->origin.m128_f32[3];
	float const scale = grid->origin.m128_f32[3] * 1.52587890625e-05f;
	walk.scale = scale;
	walk.direction = _mm_mul_ps(splat_3028c0(scale), input_->direction);
	char const *const &cells = grid->cells;
	walk.length = sum_3028c0(input_->direction) * 3.0f;
	segment_3028c0 segment;
	__m128 const origin = grid->origin;
	segment.start = _mm_sub_ps(input_->start, origin);
	segment.end = _mm_sub_ps(input_->end, origin);
	segment.start = _mm_mul_ps(splat_3028c0(scale), segment.start);
	segment.end = _mm_mul_ps(splat_3028c0(scale), segment.end);
	walk.field_2c = 0;
	walk.field_24 = 0;
	walk.field_30 = 0;
	((class_301a60 *)this)->function_301a60(&walk, cells, &segment);
}

// @retail 0x3029d0
void __cdecl function_3029d0(point_302a10 *entries, int *count, contact_owner_2f0100 *owner)
{
	while (*count != 0)
	{
		--*count;
		owner->release_id(entries[*count].id);
	}
}
