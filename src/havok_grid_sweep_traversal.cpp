// @flags /O2 /GL-
// A box sweep follows a fixed-point tree encoded as a stream of commands.
// The box half extents widen each cell along the path. At each eligible leaf,
// the moving shape and the leaf shape select the collision test.
#include <xmmintrin.h>
#include "havok_agent_table.h"
#include "havok_text_stream.h"
#include "havok_output_streams.h"

#define k_havok_grid_cell_span 0xff
#define k_havok_grid_third_cell_span 0x55
#define k_havok_grid_two_thirds_cell_span 0xaa
#define k_havok_shape_type_count 32

enum
{
	k_havok_grid_axis_count = 3,
	_havok_grid_axis_none = 999,
	k_havok_leaf_shape_buffer_size = 0x100,
	_havok_handler_table_linear_cast = 3
};

enum e_havok_grid_command
{
	_havok_grid_command_stop = 0x00,
	_havok_grid_command_rescale_1 = 0x01,
	_havok_grid_command_rescale_2 = 0x02,
	_havok_grid_command_rescale_3 = 0x03,
	_havok_grid_command_rescale_4 = 0x04,
	_havok_grid_command_jump_8 = 0x05,
	_havok_grid_command_jump_16 = 0x06,
	_havok_grid_command_jump_24 = 0x07,
	_havok_grid_command_add_key_base_8 = 0x09,
	_havok_grid_command_add_key_base_16 = 0x0a,
	_havok_grid_command_set_key_base_32 = 0x0b,
	_havok_grid_command_split_x = 0x10,
	_havok_grid_command_split_y = 0x11,
	_havok_grid_command_split_z = 0x12,
	_havok_grid_command_split_y_plus_z = 0x13,
	_havok_grid_command_split_y_minus_z = 0x14,
	_havok_grid_command_split_x_plus_z = 0x15,
	_havok_grid_command_split_x_minus_z = 0x16,
	_havok_grid_command_split_x_plus_y = 0x17,
	_havok_grid_command_split_x_minus_y = 0x18,
	_havok_grid_command_split_x_plus_y_plus_z = 0x19,
	_havok_grid_command_split_x_plus_y_minus_z = 0x1a,
	_havok_grid_command_split_x_minus_y_plus_z = 0x1b,
	_havok_grid_command_split_x_minus_y_minus_z = 0x1c,
	_havok_grid_command_split_x_plane = 0x20,
	_havok_grid_command_split_y_plane = 0x21,
	_havok_grid_command_split_z_plane = 0x22,
	_havok_grid_command_split_x_16 = 0x23,
	_havok_grid_command_split_y_16 = 0x24,
	_havok_grid_command_split_z_16 = 0x25,
	_havok_grid_command_clip_x_8 = 0x26,
	_havok_grid_command_clip_y_8 = 0x27,
	_havok_grid_command_clip_z_8 = 0x28,
	_havok_grid_command_clip_x_24 = 0x29,
	_havok_grid_command_clip_y_24 = 0x2a,
	_havok_grid_command_clip_z_24 = 0x2b,
	_havok_grid_command_leaf_0 = 0x30,
	_havok_grid_command_leaf_1 = 0x31,
	_havok_grid_command_leaf_2 = 0x32,
	_havok_grid_command_leaf_3 = 0x33,
	_havok_grid_command_leaf_4 = 0x34,
	_havok_grid_command_leaf_5 = 0x35,
	_havok_grid_command_leaf_6 = 0x36,
	_havok_grid_command_leaf_7 = 0x37,
	_havok_grid_command_leaf_8 = 0x38,
	_havok_grid_command_leaf_9 = 0x39,
	_havok_grid_command_leaf_10 = 0x3a,
	_havok_grid_command_leaf_11 = 0x3b,
	_havok_grid_command_leaf_12 = 0x3c,
	_havok_grid_command_leaf_13 = 0x3d,
	_havok_grid_command_leaf_14 = 0x3e,
	_havok_grid_command_leaf_15 = 0x3f,
	_havok_grid_command_leaf_16 = 0x40,
	_havok_grid_command_leaf_17 = 0x41,
	_havok_grid_command_leaf_18 = 0x42,
	_havok_grid_command_leaf_19 = 0x43,
	_havok_grid_command_leaf_20 = 0x44,
	_havok_grid_command_leaf_21 = 0x45,
	_havok_grid_command_leaf_22 = 0x46,
	_havok_grid_command_leaf_23 = 0x47,
	_havok_grid_command_leaf_24 = 0x48,
	_havok_grid_command_leaf_25 = 0x49,
	_havok_grid_command_leaf_26 = 0x4a,
	_havok_grid_command_leaf_27 = 0x4b,
	_havok_grid_command_leaf_28 = 0x4c,
	_havok_grid_command_leaf_29 = 0x4d,
	_havok_grid_command_leaf_30 = 0x4e,
	_havok_grid_command_leaf_31 = 0x4f,
	_havok_grid_command_leaf_byte = 0x50,
	_havok_grid_command_leaf_word = 0x51,
	_havok_grid_command_leaf_tribyte = 0x52,
	_havok_grid_command_leaf_dword = 0x53,
	_havok_grid_command_set_value_8_slot_0 = 0x60,
	_havok_grid_command_set_value_8_slot_1 = 0x61,
	_havok_grid_command_set_value_8_slot_2 = 0x62,
	_havok_grid_command_set_value_8_slot_3 = 0x63,
	_havok_grid_command_set_value_16_slot_0 = 0x64,
	_havok_grid_command_set_value_16_slot_1 = 0x65,
	_havok_grid_command_set_value_16_slot_2 = 0x66,
	_havok_grid_command_set_value_16_slot_3 = 0x67,
	_havok_grid_command_set_value_32_slot_0 = 0x68,
	_havok_grid_command_set_value_32_slot_1 = 0x69,
	_havok_grid_command_set_value_32_slot_2 = 0x6a,
	_havok_grid_command_set_value_32_slot_3 = 0x6b
};

static __declspec(align(16)) const float g_havok_interpolation_ones[4] = {1.0f, 1.0f, 1.0f, 1.0f};

// The fourth component of the origin gives the number of fixed-point units per world unit.
struct s_havok_sweep_grid_basis
{
	__m128 origin;
};

struct s_havok_sweep_filter_result
{
	s_havok_sweep_filter_result() {}

	bool value;
};

// Slot 5 supplies the leaf type for the collision table.
class c_havok_sweep_leaf
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual long leaf_kind() = 0;
};

// Slot 13 resolves a leaf key to a shape using the caller's temporary buffer.
class c_havok_sweep_collection
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual void slot_8() {}
	virtual void slot_9() {}
	virtual void slot_10() {}
	virtual void slot_11() {}
	virtual void slot_12() {}
	virtual c_havok_sweep_leaf *leaf_at_key(long key, void *buffer) = 0;
};

struct s_havok_sweep_tree_shape
{
	char unknown0[0xc];
	c_havok_sweep_collection *shape;
};

// Each leaf inherits its placement from the target body.
struct s_havok_sweep_target_body
{
	s_havok_sweep_tree_shape *holder;
	long field_4;
	long placement;
};

struct s_havok_sweep_dispatch;

// The filter can reject a key before the traversal fetches the leaf shape.
class c_havok_sweep_leaf_filter
{
public:
	virtual s_havok_sweep_filter_result slot_0(s_havok_sweep_dispatch *dispatcher, void const *swept, s_havok_sweep_target_body const *body,
		c_havok_sweep_collection *shape, long key) = 0;
};

struct s_havok_sweep_leaf_body
{
	c_havok_sweep_leaf *leaf;
	long key;
	long placement;
	s_havok_sweep_target_body const *body;
};

typedef void (__cdecl *s_havok_grid_leaf_cast)(void const *swept, s_havok_sweep_leaf_body const *leaf, s_havok_sweep_dispatch *dispatcher,
	void *collector, long start_collector);

// Each row of the collision table covers 32 leaf types for one moving shape type.
struct s_havok_sweep_dispatch
{
	s_havok_collision_dispatcher *table;
	c_havok_sweep_leaf_filter *filter;
};

struct s_havok_tree_cast_input
{
	__m128 start;
	__m128 end;
	__m128 half_extents;
	s_havok_sweep_dispatch *dispatcher;
	void const *swept;
	s_havok_sweep_target_body const *body;
};

// The collector can shorten the sweep by lowering the fraction of the path still worth testing.
struct s_havok_sweep_hit_limit
{
	long field_0;
	float fraction;
};

struct s_havok_sweep_vector
{
	__m128 value;

	void operator=(s_havok_sweep_vector const &other)
	{
		value = other.value;
	}
};

// Scale and offset convert positions relative to the grid origin to local coordinates.
// Each branch tracks the box reach along axes and diagonals, the leaf key base and a command value.
struct s_havok_grid_sweep_state
{
	s_havok_sweep_vector offset;
	s_havok_sweep_vector reach;
	float diagonal_reach;
	long depth;
	float scale;
	long key_base;
	long values[1];
};

struct s_havok_grid_sweep_segment
{
	__m128 start;
	__m128 end;
};

class c_havok_grid_sweep_traversal
{
public:
	char unknown0[0x10];
	s_havok_sweep_grid_basis const *grid;
	float inverse_cell_size;
	long swept_type;
	float fraction;
	float last_fraction;
	s_havok_sweep_hit_limit *collector;
	long start_collector;
	s_havok_tree_cast_input const *input;

	float cell_scale() const { return inverse_cell_size; }
	void havok_grid_walk_sweep_cells(s_havok_grid_sweep_state *walk, char const *cells, s_havok_grid_sweep_segment const *segment);
};

// The command stream stores multibyte operands in big-endian order.
#define HAVOK_GRID_SWEEP_READ_TWO_BYTES(p) (((p)[0] << 8) + (p)[1])
#define HAVOK_GRID_SWEEP_READ_THREE_BYTES(p) (((((p)[0] << 8) + (p)[1]) << 8) + (p)[2])
#define HAVOK_GRID_SWEEP_READ_FOUR_BYTES(p) (((((((p)[0] << 8) + (p)[1]) << 8) + (p)[2]) << 8) + (p)[3])

__forceinline long havok_grid_read_be24(unsigned char const *bytes)
{
	long const high = bytes[0];
	long const middle = bytes[1];
	long const low = bytes[2];
	return (high << 16) + (middle << 8) + low;
}

// Copy the state on the first change so a recursive visit leaves its sibling's state intact.
__forceinline s_havok_grid_sweep_state *havok_sweep_get_writable_state(s_havok_grid_sweep_state *&state, s_havok_grid_sweep_state &copy)
{
	if (state != &copy)
	{
		copy = *state;
		state = &copy;
	}
	return &copy;
}

__forceinline __m128 havok_grid_traversal_splat(float const &value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

__forceinline __m128 havok_grid_sweep_lerp(__m128 from, __m128 to, float fraction)
{
	__m128 const weight = havok_grid_traversal_splat(fraction);
	return _mm_add_ps(_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_havok_interpolation_ones, weight), from), _mm_mul_ps(weight, to));
}

__forceinline void havok_grid_subtract_offset(__m128 &value, __m128 const &offset)
{
	value = _mm_sub_ps(value, offset);
}

__forceinline void havok_grid_scale_endpoint(__m128 &value, float factor)
{
	__m128 const single = _mm_set_ss(factor);
	value = _mm_mul_ps(_mm_shuffle_ps(single, single, 0), value);
}

// When both children need testing, visit one recursively and continue with the other in this loop.
// On an axis split, a closer hit can shorten the segment enough to skip the other child.
// @retail 0x301a60
void c_havok_grid_sweep_traversal::havok_grid_walk_sweep_cells(s_havok_grid_sweep_state *walk, char const *cells, s_havok_grid_sweep_segment const *segment)
{
	unsigned char const *commands = (unsigned char const *)cells;
	s_havok_grid_sweep_state copy;
	s_havok_grid_sweep_segment child_segment;
	long first_offset;
	long second_offset;
	long key;
	long value;
	float first_end;
	float second_start;
	float reach;
	float start_projection;
	float end_projection;
	float low;
	float high;
	for (;;)
	{
		unsigned char const code = *commands;
		long const op = code;
		long axis = _havok_grid_axis_none;
		switch (op)
		{
		// Diagonal splits project both endpoints onto a sum or difference of coordinates.
		// Multiply each limit by the number of axes, then subtract 255 for each negative term.
		case _havok_grid_command_split_y_plus_z:
			reach = walk->reach.value.m128_f32[2] + walk->reach.value.m128_f32[1];
			reach += reach;
			second_start = (float)(commands[2] * 2) - reach;
			first_end = (float)(commands[1] * 2) + reach;
			start_projection = segment->start.m128_f32[2] + segment->start.m128_f32[1];
			end_projection = segment->end.m128_f32[2] + segment->end.m128_f32[1];
			goto split_4;
		case _havok_grid_command_split_y_minus_z:
			reach = walk->reach.value.m128_f32[2] + walk->reach.value.m128_f32[1];
			reach += reach;
			second_start = (float)(commands[2] * 2 - k_havok_grid_cell_span) - reach;
			first_end = (float)(commands[1] * 2 - k_havok_grid_cell_span) + reach;
			start_projection = segment->start.m128_f32[1] - segment->start.m128_f32[2];
			end_projection = segment->end.m128_f32[1] - segment->end.m128_f32[2];
			goto split_4;
		case _havok_grid_command_split_x_plus_z:
			reach = walk->reach.value.m128_f32[2] + walk->reach.value.m128_f32[0];
			reach += reach;
			second_start = (float)(commands[2] * 2) - reach;
			first_end = (float)(commands[1] * 2) + reach;
			start_projection = segment->start.m128_f32[2] + segment->start.m128_f32[0];
			end_projection = segment->end.m128_f32[2] + segment->end.m128_f32[0];
			goto split_4;
		case _havok_grid_command_split_x_minus_z:
			reach = walk->reach.value.m128_f32[2] + walk->reach.value.m128_f32[0];
			reach += reach;
			second_start = (float)(commands[2] * 2 - k_havok_grid_cell_span) - reach;
			first_end = (float)(commands[1] * 2 - k_havok_grid_cell_span) + reach;
			start_projection = segment->start.m128_f32[0] - segment->start.m128_f32[2];
			end_projection = segment->end.m128_f32[0] - segment->end.m128_f32[2];
			goto split_4;
		case _havok_grid_command_split_x_plus_y:
			reach = walk->reach.value.m128_f32[1] + walk->reach.value.m128_f32[0];
			reach += reach;
			second_start = (float)(commands[2] * 2) - reach;
			first_end = (float)(commands[1] * 2) + reach;
			start_projection = segment->start.m128_f32[1] + segment->start.m128_f32[0];
			end_projection = segment->end.m128_f32[1] + segment->end.m128_f32[0];
			goto split_4;
		case _havok_grid_command_split_x_minus_y:
			reach = walk->reach.value.m128_f32[1] + walk->reach.value.m128_f32[0];
			reach += reach;
			second_start = (float)(commands[2] * 2 - k_havok_grid_cell_span) - reach;
			first_end = (float)(commands[1] * 2 - k_havok_grid_cell_span) + reach;
			start_projection = segment->start.m128_f32[0] - segment->start.m128_f32[1];
			end_projection = segment->end.m128_f32[0] - segment->end.m128_f32[1];
			goto split_4;
		case _havok_grid_command_split_x_plus_y_plus_z:
			reach = walk->diagonal_reach;
			second_start = (float)(commands[2] * 3) - reach;
			first_end = (float)(commands[1] * 3) + reach;
			start_projection = segment->start.m128_f32[2] + segment->start.m128_f32[1] + segment->start.m128_f32[0];
			end_projection = segment->end.m128_f32[2] + segment->end.m128_f32[1] + segment->end.m128_f32[0];
			goto split_4;
		case _havok_grid_command_split_x_plus_y_minus_z:
			reach = walk->diagonal_reach;
			second_start = (float)((commands[2] - k_havok_grid_third_cell_span) * 3) - reach;
			first_end = (float)((commands[1] - k_havok_grid_third_cell_span) * 3) + reach;
			start_projection = segment->start.m128_f32[1] + segment->start.m128_f32[0] - segment->start.m128_f32[2];
			end_projection = segment->end.m128_f32[1] + segment->end.m128_f32[0] - segment->end.m128_f32[2];
			goto split_4;
		case _havok_grid_command_split_x_minus_y_plus_z:
			reach = walk->diagonal_reach;
			second_start = (float)((commands[2] - k_havok_grid_third_cell_span) * 3);
			second_start -= reach;
			first_end = (float)((commands[1] - k_havok_grid_third_cell_span) * 3) + reach;
			start_projection = segment->start.m128_f32[0] - segment->start.m128_f32[1] + segment->start.m128_f32[2];
			end_projection = segment->end.m128_f32[0] - segment->end.m128_f32[1] + segment->end.m128_f32[2];
			goto split_4;
		case _havok_grid_command_split_x_minus_y_minus_z:
			reach = walk->diagonal_reach;
			second_start = (float)((commands[2] - k_havok_grid_two_thirds_cell_span) * 3) - reach;
			first_end = (float)((commands[1] - k_havok_grid_two_thirds_cell_span) * 3) + reach;
			start_projection = segment->start.m128_f32[0] - segment->start.m128_f32[1] - segment->start.m128_f32[2];
			end_projection = segment->end.m128_f32[0] - segment->end.m128_f32[1] - segment->end.m128_f32[2];
			goto split_4;
		// Axis splits with a single shared split coordinate, 16-bit child offsets or an 8-bit second-child offset.
		case _havok_grid_command_split_x_plane:
		case _havok_grid_command_split_y_plane:
		case _havok_grid_command_split_z_plane:
		{
			axis = op - _havok_grid_command_split_x_plane;
			second_start = (float)commands[1];
			first_end = second_start + 1.0f;
			commands += 3;
			first_offset = 0;
			second_offset = commands[-1];
			second_start -= walk->reach.value.m128_f32[axis];
			first_end += walk->reach.value.m128_f32[axis];
			start_projection = segment->start.m128_f32[axis];
			end_projection = segment->end.m128_f32[axis];
			goto split;
		}
		case _havok_grid_command_split_x_16:
		case _havok_grid_command_split_y_16:
		case _havok_grid_command_split_z_16:
			axis = op - _havok_grid_command_split_x_16;
			second_start = (float)commands[2];
			second_start -= walk->reach.value.m128_f32[axis];
			first_end = (float)commands[1] + walk->reach.value.m128_f32[axis];
			start_projection = segment->start.m128_f32[axis];
			end_projection = segment->end.m128_f32[axis];
			commands += 7;
			first_offset = HAVOK_GRID_SWEEP_READ_TWO_BYTES(commands - 4);
			second_offset = HAVOK_GRID_SWEEP_READ_TWO_BYTES(commands - 2);
			goto split;
		case _havok_grid_command_split_x:
		case _havok_grid_command_split_y:
		case _havok_grid_command_split_z:
			axis = op - _havok_grid_command_split_x;
			second_start = (float)commands[2] - walk->reach.value.m128_f32[axis];
			first_end = (float)commands[1] + walk->reach.value.m128_f32[axis];
			start_projection = segment->start.m128_f32[axis];
			end_projection = segment->end.m128_f32[axis];
		split_4:
			second_offset = commands[3];
			commands += 4;
			first_offset = 0;
		// first_end is the upper limit of the first child and second_start the lower limit
		// of the second. The widened intervals can overlap. Travel direction decides the visit order.
		split:
			// If both endpoints fall short of the second child, follow only the first.
			if (end_projection < second_start && start_projection < second_start)
			{
				commands += first_offset;
				continue;
			}
			commands += second_offset;
			// If both endpoints lie beyond the first child, stay on the second branch.
			if (start_projection > first_end && end_projection > first_end)
			{
				continue;
			}
			{
				float const start_minus_high = start_projection - first_end;
				__m128 const start = segment->start;
				__m128 const end = segment->end;
				child_segment.start = start;
				child_segment.end = end;
				float const start_minus_low = start_projection - second_start;
				float const end_minus_high = end_projection - first_end;
				float const end_minus_low = end_projection - second_start;
				if (start_minus_high < end_minus_high)
				{
					// Clip the copy at the exit from the first child.
					if (end_minus_high * start_minus_high < 0.0f)
					{
						child_segment.end = havok_grid_sweep_lerp(start, end, start_minus_high / (start_minus_high - end_minus_high));
					}
					havok_grid_walk_sweep_cells(walk, (char const *)(commands - second_offset + first_offset), &child_segment);
					if (end_minus_low * start_minus_low < 0.0f)
					{
						((s_havok_grid_sweep_segment *)segment)->start = havok_grid_sweep_lerp(
							segment->start, segment->end, start_minus_low / (start_minus_low - end_minus_low));
					}
					if (fraction < last_fraction)
					{
						last_fraction = fraction;
						// The hit fraction refers to the full input path. Convert its endpoint back to this cell.
						((s_havok_grid_sweep_segment *)segment)->end = _mm_sub_ps(
							havok_grid_sweep_lerp(input->start, input->end, fraction), grid->origin);
						havok_grid_scale_endpoint(((s_havok_grid_sweep_segment *)segment)->end, walk->scale);
						havok_grid_subtract_offset(((s_havok_grid_sweep_segment *)segment)->end, walk->offset.value);
						if (axis < k_havok_grid_axis_count && segment->end.m128_f32[axis] < second_start)
						{
							return;
						}
					}
				}
				else
				{
					// A decreasing or constant projection puts the second child first.
					if (end_minus_low * start_minus_low < 0.0f)
					{
						child_segment.end = havok_grid_sweep_lerp(start, end, start_minus_low / (start_minus_low - end_minus_low));
					}
					havok_grid_walk_sweep_cells(walk, (char const *)commands, &child_segment);
					if (end_minus_high * start_minus_high < 0.0f)
					{
						((s_havok_grid_sweep_segment *)segment)->start = havok_grid_sweep_lerp(
							segment->start, segment->end, start_minus_high / (start_minus_high - end_minus_high));
					}
					if (fraction < last_fraction)
					{
						last_fraction = fraction;
						((s_havok_grid_sweep_segment *)segment)->end = _mm_sub_ps(
							havok_grid_sweep_lerp(input->start, input->end, fraction), grid->origin);
						havok_grid_scale_endpoint(((s_havok_grid_sweep_segment *)segment)->end, walk->scale);
						havok_grid_subtract_offset(((s_havok_grid_sweep_segment *)segment)->end, walk->offset.value);
						if (axis < k_havok_grid_axis_count && segment->end.m128_f32[axis] > first_end)
						{
							return;
						}
					}
					commands += first_offset - second_offset;
				}
			}
			continue;
		// The 24-bit limits use grid coordinates. The shorter form below uses local coordinates.
		case _havok_grid_command_clip_x_24:
		case _havok_grid_command_clip_y_24:
		case _havok_grid_command_clip_z_24:
		{
			axis = op - _havok_grid_command_clip_x_24;
			unsigned char const *const low_bytes = commands + 1;
			float const from_low = ((float)havok_grid_read_be24(low_bytes) * cell_scale()) * walk->scale
				- walk->offset.value.m128_f32[axis];
			low = from_low - walk->reach.value.m128_f32[axis];
			high = ((float)havok_grid_read_be24(commands + 4) * inverse_cell_size) * walk->scale
				- walk->offset.value.m128_f32[axis] + walk->reach.value.m128_f32[axis];
			commands += 7;
			goto bounds;
		}
		case _havok_grid_command_clip_x_8:
		case _havok_grid_command_clip_y_8:
		case _havok_grid_command_clip_z_8:
			axis = op - _havok_grid_command_clip_x_8;
			low = (float)commands[1];
			low -= walk->reach.value.m128_f32[axis];
			high = (float)commands[2] + walk->reach.value.m128_f32[axis];
			commands += 3;
		bounds:
			// Reject a miss or clip the endpoints in travel order.
			{
				start_projection = segment->start.m128_f32[axis];
				end_projection = segment->end.m128_f32[axis];
				long flip;
				if (start_projection < end_projection)
				{
					if (end_projection < low)
					{
						return;
					}
					if (start_projection > high)
					{
						return;
					}
					flip = 0;
				}
				else
				{
					if (start_projection < low)
					{
						return;
					}
					if (end_projection > high)
					{
						return;
					}
					flip = 1;
				}
				__m128 const start = segment->start;
				__m128 const end = segment->end;
				float const start_minus_high = start_projection - high;
				float const end_minus_high = end_projection - high;
				if (start_minus_high * end_minus_high < 0.0f)
				{
					// The two adjacent vectors are start and end. flip selects the one at the low limit.
					(&((s_havok_grid_sweep_segment *)segment)->start)[1 - flip] =
						havok_grid_sweep_lerp(start, end, start_minus_high / (start_minus_high - end_minus_high));
				}
				float const start_minus_low = start_projection - low;
				float const end_minus_low = end_projection - low;
				if (start_minus_low * end_minus_low < 0.0f)
				{
					(&((s_havok_grid_sweep_segment *)segment)->start)[flip] =
						havok_grid_sweep_lerp(start, end, start_minus_low / (start_minus_low - end_minus_low));
				}
			}
			continue;
		// Jump distances count bytes from the end of the command.
		case _havok_grid_command_jump_8:
			commands += commands[1] + 2;
			continue;
		case _havok_grid_command_jump_16:
			commands += HAVOK_GRID_SWEEP_READ_TWO_BYTES(commands + 1) + 3;
			continue;
		case _havok_grid_command_jump_24:
			commands += HAVOK_GRID_SWEEP_READ_THREE_BYTES(commands + 1) + 4;
			continue;
		// Move the origin to the encoded corner and increase precision by one to four bits.
		case _havok_grid_command_rescale_1:
		case _havok_grid_command_rescale_2:
		case _havok_grid_command_rescale_3:
		case _havok_grid_command_rescale_4:
		{
			__m128 corner;
			corner.m128_f32[0] = (float)commands[1];
			corner.m128_f32[1] = (float)commands[2];
			corner.m128_f32[2] = (float)commands[3];
			corner.m128_f32[3] = 0.0f;
			float const factor = (float)(1 << code);
			__m128 const factor4 = havok_grid_traversal_splat(factor);
			havok_grid_subtract_offset(((s_havok_grid_sweep_segment *)segment)->start, corner);
			havok_grid_subtract_offset(((s_havok_grid_sweep_segment *)segment)->end, corner);
			((s_havok_grid_sweep_segment *)segment)->start = _mm_mul_ps(segment->start, factor4);
			((s_havok_grid_sweep_segment *)segment)->end = _mm_mul_ps(segment->end, factor4);
			copy.offset.value = _mm_mul_ps(_mm_add_ps(walk->offset.value, corner), factor4);
			copy.depth = walk->depth + op;
			copy.scale = factor * walk->scale;
			copy.reach.value = _mm_mul_ps(factor4, walk->reach.value);
			copy.diagonal_reach = factor * walk->diagonal_reach;
			copy.values[0] = walk->values[0];
			copy.key_base = walk->key_base;
			walk = &copy;
			commands += 4;
			continue;
		}
		// Adjust or replace the base added to leaf keys in this branch.
		case _havok_grid_command_add_key_base_8:
		{
			long const delta = commands[1];
			havok_sweep_get_writable_state(walk, copy)->key_base += delta;
			commands += 2;
			continue;
		}
		case _havok_grid_command_add_key_base_16:
		{
			long const delta = HAVOK_GRID_SWEEP_READ_TWO_BYTES(commands + 1);
			havok_sweep_get_writable_state(walk, copy)->key_base += delta;
			commands += 3;
			continue;
		}
		case _havok_grid_command_set_key_base_32:
		{
			long const new_key_base = HAVOK_GRID_SWEEP_READ_FOUR_BYTES(commands + 1);
			havok_sweep_get_writable_state(walk, copy)->key_base = new_key_base;
			commands += 5;
			continue;
		}
		// Commands select one of four slots, but the state holds only slot zero.
		// As in the original code, selecting any other slot writes past the array. record_value
		// saves slot zero before the first writable-state request can overwrite copy with the parent's state.
		case _havok_grid_command_set_value_8_slot_0:
		case _havok_grid_command_set_value_8_slot_1:
		case _havok_grid_command_set_value_8_slot_2:
		case _havok_grid_command_set_value_8_slot_3:
		{
			long const slot_value = commands[1];
			commands += 2;
			copy.values[op - _havok_grid_command_set_value_8_slot_0] = slot_value;
			goto record_value;
		}
		case _havok_grid_command_set_value_16_slot_0:
		case _havok_grid_command_set_value_16_slot_1:
		case _havok_grid_command_set_value_16_slot_2:
		case _havok_grid_command_set_value_16_slot_3:
			copy.values[op - _havok_grid_command_set_value_16_slot_0] = HAVOK_GRID_SWEEP_READ_TWO_BYTES(commands + 1);
			commands += 3;
			goto record_value;
		case _havok_grid_command_set_value_32_slot_0:
		case _havok_grid_command_set_value_32_slot_1:
		case _havok_grid_command_set_value_32_slot_2:
		case _havok_grid_command_set_value_32_slot_3:
			copy.values[op - _havok_grid_command_set_value_32_slot_0] = HAVOK_GRID_SWEEP_READ_FOUR_BYTES(commands + 1);
			commands += 5;
		record_value:
			value = copy.values[0];
			havok_sweep_get_writable_state(walk, copy)->values[0] = value;
			continue;
		// Leaf keys are relative to the branch base. Keys below 32 can fit in the opcode.
		case _havok_grid_command_leaf_byte:
			key = commands[1];
			goto reached;
		case _havok_grid_command_leaf_word:
			key = HAVOK_GRID_SWEEP_READ_TWO_BYTES(commands + 1);
			goto reached;
		case _havok_grid_command_leaf_tribyte:
			key = HAVOK_GRID_SWEEP_READ_THREE_BYTES(commands + 1);
			goto reached;
		case _havok_grid_command_leaf_dword:
		{
			long &sum = key;
			sum = HAVOK_GRID_SWEEP_READ_TWO_BYTES(commands + 1) << 16;
			sum += HAVOK_GRID_SWEEP_READ_TWO_BYTES(commands + 3);
			goto reached;
		}
		case _havok_grid_command_leaf_0:
		case _havok_grid_command_leaf_1:
		case _havok_grid_command_leaf_2:
		case _havok_grid_command_leaf_3:
		case _havok_grid_command_leaf_4:
		case _havok_grid_command_leaf_5:
		case _havok_grid_command_leaf_6:
		case _havok_grid_command_leaf_7:
		case _havok_grid_command_leaf_8:
		case _havok_grid_command_leaf_9:
		case _havok_grid_command_leaf_10:
		case _havok_grid_command_leaf_11:
		case _havok_grid_command_leaf_12:
		case _havok_grid_command_leaf_13:
		case _havok_grid_command_leaf_14:
		case _havok_grid_command_leaf_15:
		case _havok_grid_command_leaf_16:
		case _havok_grid_command_leaf_17:
		case _havok_grid_command_leaf_18:
		case _havok_grid_command_leaf_19:
		case _havok_grid_command_leaf_20:
		case _havok_grid_command_leaf_21:
		case _havok_grid_command_leaf_22:
		case _havok_grid_command_leaf_23:
		case _havok_grid_command_leaf_24:
		case _havok_grid_command_leaf_25:
		case _havok_grid_command_leaf_26:
		case _havok_grid_command_leaf_27:
		case _havok_grid_command_leaf_28:
		case _havok_grid_command_leaf_29:
		case _havok_grid_command_leaf_30:
		case _havok_grid_command_leaf_31:
			key = op - _havok_grid_command_leaf_0;
			goto reached;
		default:
			g_havok_output_streams->slot_1()->havok_text_stream_write_formatted("unknown command %i\n", op);
			((c_havok_text_stream_flush_view *)g_havok_output_streams->slot_1())->havok_text_stream_flush_target();
			*(long *)0 = 0;
			return;
		case _havok_grid_command_stop:
			return;
		}
	}

// Filter the reached leaf key, fetch its shape and dispatch the linear cast.
reached:
	{
		key += walk->key_base;
		c_havok_sweep_collection *shape = input->body->holder->shape;
		if (!input->dispatcher->filter->slot_0(input->dispatcher, input->swept, input->body, shape, key).value)
		{
			return;
		}
		char buffer[k_havok_leaf_shape_buffer_size];
		c_havok_sweep_leaf *leaf = shape->leaf_at_key(key, buffer);
		s_havok_sweep_leaf_body leaf_body;
		s_havok_sweep_target_body const *body = input->body;
		leaf_body.body = body;
		leaf_body.placement = body->placement;
		leaf_body.leaf = leaf;
		leaf_body.key = key;
		long const leaf_type = leaf->leaf_kind();
		s_havok_sweep_dispatch *dispatcher = input->dispatcher;
		((s_havok_grid_leaf_cast *)&dispatcher->table->handler_tables[_havok_handler_table_linear_cast][0][0])
			[swept_type * k_havok_shape_type_count + leaf_type](input->swept, &leaf_body, dispatcher,
			collector, start_collector);
		fraction = collector->fraction;
	}
}
