// @flags /O2 /GL-
// A box sweep follows a fixed-point tree encoded as a stream of commands.
// The box half extents widen each cell along the path. At each eligible leaf,
// the moving shape and the leaf shape select the collision test.
#include <xmmintrin.h>
#include "havok_text_stream.h"
#include "havok_convex_search_initialization.h"

// Slot 1 supplies the stream for reporting and flushing an unknown command error.
class c_havok_output_stream_source
{
public:
	virtual void slot_0() {}
	virtual c_havok_text_stream *slot_1() { return 0; }
};

struct c_havok_text_stream_flush_view
{
	long havok_text_stream_flush_target();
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
	void *collector, long arg);

// Each row of the collision table covers 32 leaf types for one moving shape type.
struct s_havok_sweep_dispatch
{
	char *table;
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

__forceinline long havok_grid_read_be24(unsigned char const *p)
{
	long const high = p[0];
	long const middle = p[1];
	long const low = p[2];
	return (high << 16) + (middle << 8) + low;
}

// Copy the state on the first change so a recursive visit leaves its sibling's state intact.
__forceinline s_havok_grid_sweep_state *havok_sweep_get_writable_state(s_havok_grid_sweep_state *&position, s_havok_grid_sweep_state &copy)
{
	if (position != &copy)
	{
		copy = *position;
		position = &copy;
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
	__m128 const t = havok_grid_traversal_splat(fraction);
	return _mm_add_ps(_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_havok_interpolation_ones, t), from), _mm_mul_ps(t, to));
}

__forceinline void havok_grid_subtract_offset(__m128 &value, __m128 const &other)
{
	value = _mm_sub_ps(value, other);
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
	s_havok_grid_sweep_segment other;
	long first_offset;
	long second_offset;
	long key;
	long value;
	float first_end;
	float second_start;
	float reach;
	float a;
	float b;
	float low;
	float high;
	for (;;)
	{
		unsigned char const code = *commands;
		long const op = code;
		long axis = 999;
		switch (op)
		{
		// Diagonal splits project both endpoints onto a sum or difference of coordinates.
		// Multiply each limit by the number of axes, then subtract 255 for each negative term.
		case 0x13:
			reach = walk->reach.value.m128_f32[2] + walk->reach.value.m128_f32[1];
			reach += reach;
			second_start = (float)(commands[2] * 2) - reach;
			first_end = (float)(commands[1] * 2) + reach;
			a = segment->start.m128_f32[2] + segment->start.m128_f32[1];
			b = segment->end.m128_f32[2] + segment->end.m128_f32[1];
			goto split_4;
		case 0x14:
			reach = walk->reach.value.m128_f32[2] + walk->reach.value.m128_f32[1];
			reach += reach;
			second_start = (float)(commands[2] * 2 - 0xff) - reach;
			first_end = (float)(commands[1] * 2 - 0xff) + reach;
			a = segment->start.m128_f32[1] - segment->start.m128_f32[2];
			b = segment->end.m128_f32[1] - segment->end.m128_f32[2];
			goto split_4;
		case 0x15:
			reach = walk->reach.value.m128_f32[2] + walk->reach.value.m128_f32[0];
			reach += reach;
			second_start = (float)(commands[2] * 2) - reach;
			first_end = (float)(commands[1] * 2) + reach;
			a = segment->start.m128_f32[2] + segment->start.m128_f32[0];
			b = segment->end.m128_f32[2] + segment->end.m128_f32[0];
			goto split_4;
		case 0x16:
			reach = walk->reach.value.m128_f32[2] + walk->reach.value.m128_f32[0];
			reach += reach;
			second_start = (float)(commands[2] * 2 - 0xff) - reach;
			first_end = (float)(commands[1] * 2 - 0xff) + reach;
			a = segment->start.m128_f32[0] - segment->start.m128_f32[2];
			b = segment->end.m128_f32[0] - segment->end.m128_f32[2];
			goto split_4;
		case 0x17:
			reach = walk->reach.value.m128_f32[1] + walk->reach.value.m128_f32[0];
			reach += reach;
			second_start = (float)(commands[2] * 2) - reach;
			first_end = (float)(commands[1] * 2) + reach;
			a = segment->start.m128_f32[1] + segment->start.m128_f32[0];
			b = segment->end.m128_f32[1] + segment->end.m128_f32[0];
			goto split_4;
		case 0x18:
			reach = walk->reach.value.m128_f32[1] + walk->reach.value.m128_f32[0];
			reach += reach;
			second_start = (float)(commands[2] * 2 - 0xff) - reach;
			first_end = (float)(commands[1] * 2 - 0xff) + reach;
			a = segment->start.m128_f32[0] - segment->start.m128_f32[1];
			b = segment->end.m128_f32[0] - segment->end.m128_f32[1];
			goto split_4;
		case 0x19:
			reach = walk->diagonal_reach;
			second_start = (float)(commands[2] * 3) - reach;
			first_end = (float)(commands[1] * 3) + reach;
			a = segment->start.m128_f32[2] + segment->start.m128_f32[1] + segment->start.m128_f32[0];
			b = segment->end.m128_f32[2] + segment->end.m128_f32[1] + segment->end.m128_f32[0];
			goto split_4;
		case 0x1a:
			reach = walk->diagonal_reach;
			second_start = (float)((commands[2] - 0x55) * 3) - reach;
			first_end = (float)((commands[1] - 0x55) * 3) + reach;
			a = segment->start.m128_f32[1] + segment->start.m128_f32[0] - segment->start.m128_f32[2];
			b = segment->end.m128_f32[1] + segment->end.m128_f32[0] - segment->end.m128_f32[2];
			goto split_4;
		case 0x1b:
			reach = walk->diagonal_reach;
			second_start = (float)((commands[2] - 0x55) * 3);
			second_start -= reach;
			first_end = (float)((commands[1] - 0x55) * 3) + reach;
			a = segment->start.m128_f32[0] - segment->start.m128_f32[1] + segment->start.m128_f32[2];
			b = segment->end.m128_f32[0] - segment->end.m128_f32[1] + segment->end.m128_f32[2];
			goto split_4;
		case 0x1c:
			reach = walk->diagonal_reach;
			second_start = (float)((commands[2] - 0xaa) * 3) - reach;
			first_end = (float)((commands[1] - 0xaa) * 3) + reach;
			a = segment->start.m128_f32[0] - segment->start.m128_f32[1] - segment->start.m128_f32[2];
			b = segment->end.m128_f32[0] - segment->end.m128_f32[1] - segment->end.m128_f32[2];
			goto split_4;
		case 0x20:
		case 0x21:
		case 0x22:
		{
			axis = op - 0x20;
			second_start = (float)commands[1];
			first_end = second_start + 1.0f;
			commands += 3;
			first_offset = 0;
			second_offset = commands[-1];
			second_start -= walk->reach.value.m128_f32[axis];
			first_end += walk->reach.value.m128_f32[axis];
			a = segment->start.m128_f32[axis];
			b = segment->end.m128_f32[axis];
			goto split;
		}
		case 0x23:
		case 0x24:
		case 0x25:
			axis = op - 0x23;
			second_start = (float)commands[2];
			second_start -= walk->reach.value.m128_f32[axis];
			first_end = (float)commands[1] + walk->reach.value.m128_f32[axis];
			a = segment->start.m128_f32[axis];
			b = segment->end.m128_f32[axis];
			commands += 7;
			first_offset = HAVOK_GRID_SWEEP_READ_TWO_BYTES(commands - 4);
			second_offset = HAVOK_GRID_SWEEP_READ_TWO_BYTES(commands - 2);
			goto split;
		case 0x10:
		case 0x11:
		case 0x12:
			axis = op - 0x10;
			second_start = (float)commands[2] - walk->reach.value.m128_f32[axis];
			first_end = (float)commands[1] + walk->reach.value.m128_f32[axis];
			a = segment->start.m128_f32[axis];
			b = segment->end.m128_f32[axis];
		split_4:
			second_offset = commands[3];
			commands += 4;
			first_offset = 0;
		split:
			// If both endpoints fall short of the second child, follow only the first.
			if (b < second_start && a < second_start)
			{
				commands += first_offset;
				continue;
			}
			commands += second_offset;
			// If both endpoints lie beyond the first child, stay on the second branch.
			if (a > first_end && b > first_end)
			{
				continue;
			}
			{
				float const high_a = a - first_end;
				__m128 const start = segment->start;
				__m128 const end = segment->end;
				other.start = start;
				other.end = end;
				float const low_a = a - second_start;
				float const high_b = b - first_end;
				float const low_b = b - second_start;
				if (high_a < high_b)
				{
					// Clip the copy at the exit from the first child.
					if (high_b * high_a < 0.0f)
					{
						other.end = havok_grid_sweep_lerp(start, end, high_a / (high_a - high_b));
					}
					havok_grid_walk_sweep_cells(walk, (char const *)(commands - second_offset + first_offset), &other);
					if (low_b * low_a < 0.0f)
					{
						((s_havok_grid_sweep_segment *)segment)->start = havok_grid_sweep_lerp(segment->start, segment->end, low_a / (low_a - low_b));
					}
					if (fraction < last_fraction)
					{
						last_fraction = fraction;
						((s_havok_grid_sweep_segment *)segment)->end = _mm_sub_ps(havok_grid_sweep_lerp(input->start, input->end, fraction), grid->origin);
						havok_grid_scale_endpoint(((s_havok_grid_sweep_segment *)segment)->end, walk->scale);
						havok_grid_subtract_offset(((s_havok_grid_sweep_segment *)segment)->end, walk->offset.value);
						if (axis < 3 && segment->end.m128_f32[axis] < second_start)
						{
							return;
						}
					}
				}
				else
				{
					// A decreasing or constant projection puts the second child first.
					if (low_b * low_a < 0.0f)
					{
						other.end = havok_grid_sweep_lerp(start, end, low_a / (low_a - low_b));
					}
					havok_grid_walk_sweep_cells(walk, (char const *)commands, &other);
					if (high_b * high_a < 0.0f)
					{
						((s_havok_grid_sweep_segment *)segment)->start = havok_grid_sweep_lerp(segment->start, segment->end, high_a / (high_a - high_b));
					}
					if (fraction < last_fraction)
					{
						last_fraction = fraction;
						((s_havok_grid_sweep_segment *)segment)->end = _mm_sub_ps(havok_grid_sweep_lerp(input->start, input->end, fraction), grid->origin);
						havok_grid_scale_endpoint(((s_havok_grid_sweep_segment *)segment)->end, walk->scale);
						havok_grid_subtract_offset(((s_havok_grid_sweep_segment *)segment)->end, walk->offset.value);
						if (axis < 3 && segment->end.m128_f32[axis] > first_end)
						{
							return;
						}
					}
					commands += first_offset - second_offset;
				}
			}
			continue;
		// The 24-bit limits use grid coordinates. The shorter form below uses local coordinates.
		case 0x29:
		case 0x2a:
		case 0x2b:
		{
			axis = op - 0x29;
			unsigned char const *const first = commands + 1;
			float const from_low = ((float)havok_grid_read_be24(first) * cell_scale()) * walk->scale - walk->offset.value.m128_f32[axis];
			low = from_low - walk->reach.value.m128_f32[axis];
			high = ((float)havok_grid_read_be24(commands + 4) * inverse_cell_size) * walk->scale - walk->offset.value.m128_f32[axis] + walk->reach.value.m128_f32[axis];
			commands += 7;
			goto bounds;
		}
		case 0x26:
		case 0x27:
		case 0x28:
			axis = op - 0x26;
			low = (float)commands[1];
			low -= walk->reach.value.m128_f32[axis];
			high = (float)commands[2] + walk->reach.value.m128_f32[axis];
			commands += 3;
		bounds:
			// Reject a miss or clip the endpoints in travel order.
			{
				a = segment->start.m128_f32[axis];
				b = segment->end.m128_f32[axis];
				long flip;
				if (a < b)
				{
					if (b < low)
					{
						return;
					}
					if (a > high)
					{
						return;
					}
					flip = 0;
				}
				else
				{
					if (a < low)
					{
						return;
					}
					if (b > high)
					{
						return;
					}
					flip = 1;
				}
				__m128 const start = segment->start;
				__m128 const end = segment->end;
				float const high_a = a - high;
				float const high_b = b - high;
				if (high_a * high_b < 0.0f)
				{
					(&((s_havok_grid_sweep_segment *)segment)->start)[1 - flip] = havok_grid_sweep_lerp(start, end, high_a / (high_a - high_b));
				}
				float const low_a = a - low;
				float const low_b = b - low;
				if (low_a * low_b < 0.0f)
				{
					(&((s_havok_grid_sweep_segment *)segment)->start)[flip] = havok_grid_sweep_lerp(start, end, low_a / (low_a - low_b));
				}
			}
			continue;
		// Jump distances count bytes from the end of the command.
		case 0x05:
			commands += commands[1] + 2;
			continue;
		case 0x06:
			commands += HAVOK_GRID_SWEEP_READ_TWO_BYTES(commands + 1) + 3;
			continue;
		case 0x07:
			commands += HAVOK_GRID_SWEEP_READ_THREE_BYTES(commands + 1) + 4;
			continue;
		// Move the origin to the encoded corner and increase precision by one to four bits.
		case 0x01:
		case 0x02:
		case 0x03:
		case 0x04:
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
		case 0x09:
		{
			long const delta = commands[1];
			havok_sweep_get_writable_state(walk, copy)->key_base += delta;
			commands += 2;
			continue;
		}
		case 0x0a:
		{
			long const delta = HAVOK_GRID_SWEEP_READ_TWO_BYTES(commands + 1);
			havok_sweep_get_writable_state(walk, copy)->key_base += delta;
			commands += 3;
			continue;
		}
		case 0x0b:
		{
			long const start = HAVOK_GRID_SWEEP_READ_FOUR_BYTES(commands + 1);
			havok_sweep_get_writable_state(walk, copy)->key_base = start;
			commands += 5;
			continue;
		}
		// Commands select one of four slots, but the state holds only slot zero.
		// As in the original code, selecting any other slot writes past the array.
		case 0x60:
		case 0x61:
		case 0x62:
		case 0x63:
		{
			long const read = commands[1];
			commands += 2;
			copy.values[op - 0x60] = read;
			goto record_value;
		}
		case 0x64:
		case 0x65:
		case 0x66:
		case 0x67:
			copy.values[op - 0x64] = HAVOK_GRID_SWEEP_READ_TWO_BYTES(commands + 1);
			commands += 3;
			goto record_value;
		case 0x68:
		case 0x69:
		case 0x6a:
		case 0x6b:
			copy.values[op - 0x68] = HAVOK_GRID_SWEEP_READ_FOUR_BYTES(commands + 1);
			commands += 5;
		record_value:
			value = copy.values[0];
			havok_sweep_get_writable_state(walk, copy)->values[0] = value;
			continue;
		// Leaf keys are relative to the branch base. Keys below 32 can fit in the opcode.
		case 0x50:
			key = commands[1];
			goto reached;
		case 0x51:
			key = HAVOK_GRID_SWEEP_READ_TWO_BYTES(commands + 1);
			goto reached;
		case 0x52:
			key = HAVOK_GRID_SWEEP_READ_THREE_BYTES(commands + 1);
			goto reached;
		case 0x53:
		{
			long &sum = key;
			sum = HAVOK_GRID_SWEEP_READ_TWO_BYTES(commands + 1) << 16;
			sum += HAVOK_GRID_SWEEP_READ_TWO_BYTES(commands + 3);
			goto reached;
		}
		case 0x30: case 0x31: case 0x32: case 0x33: case 0x34: case 0x35: case 0x36: case 0x37:
		case 0x38: case 0x39: case 0x3a: case 0x3b: case 0x3c: case 0x3d: case 0x3e: case 0x3f:
		case 0x40: case 0x41: case 0x42: case 0x43: case 0x44: case 0x45: case 0x46: case 0x47:
		case 0x48: case 0x49: case 0x4a: case 0x4b: case 0x4c: case 0x4d: case 0x4e: case 0x4f:
			key = op - 0x30;
			goto reached;
		default:
			g_havok_output_streams->slot_1()->havok_text_stream_write_formatted("unknown command %i\n", op);
			((c_havok_text_stream_flush_view *)g_havok_output_streams->slot_1())->havok_text_stream_flush_target();
			*(long *)0 = 0;
			return;
		case 0x00:
			return;
		}
	}

reached:
	{
		key += walk->key_base;
		c_havok_sweep_collection *shape = input->body->holder->shape;
		if (!input->dispatcher->filter->slot_0(input->dispatcher, input->swept, input->body, shape, key).value)
		{
			return;
		}
		char buffer[0x100];
		c_havok_sweep_leaf *leaf = shape->leaf_at_key(key, buffer);
		s_havok_sweep_leaf_body info;
		s_havok_sweep_target_body const *body = input->body;
		info.body = body;
		info.placement = body->placement;
		info.leaf = leaf;
		info.key = key;
		long const type = leaf->leaf_kind();
		s_havok_sweep_dispatch *dispatcher = input->dispatcher;
		((s_havok_grid_leaf_cast *)(dispatcher->table + 0x318c))[swept_type * 32 + type](input->swept, &info, dispatcher,
			collector, start_collector);
		fraction = collector->fraction;
	}
}
