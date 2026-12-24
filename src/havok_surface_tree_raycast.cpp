// @flags /O2 /GL-
// Havok (third-party physics library): casting a ray over a tree stored as a
// command stream in fixed-point coordinates (havok_tree_walk_ray_cells), and starting such a
// cast, either giving back whether it hit or reporting what it hits through a
// callback (havok_tree_cast_ray, havok_tree_collect_ray_hits).
#include <xmmintrin.h>
#include "havok_text_stream.h"

struct s_havok_shape_ray;
struct s_havok_ray_context;
class c_collision_instance_query;

// what reports a stream's errors: its second slot gives the stream to write
// the message to, which also ends the report (src/havok_convex_search_initialization.cpp)
class c_havok_output_stream_source
{
public:
	virtual void slot_0() {}
	virtual c_havok_text_stream *slot_1() { return 0; }
};

extern c_havok_output_stream_source *g_havok_output_streams;

struct c_havok_text_stream_flush_view
{
	long havok_text_stream_flush_target();
};

static __declspec(align(16)) const float g_havok_interpolation_ones[4] = {1.0f, 1.0f, 1.0f, 1.0f};

// the tree's origin, with the size of one unit as the fourth term, and the
// tree itself at 0x30
struct s_havok_raycast_tree
{
	__m128 origin;
	char unknown10[0x20];
	char root[1];
};

struct s_havok_filtered_ray
{
	__m128 from;
	__m128 to;
	long filter_key;
	class c_havok_ray_leaf_filter *filter;

	// takes another ray's ends and filter
	void copy_from(s_havok_filtered_ray const *other)
	{
		from = other->from;
		to = other->to;
		filter_key = other->filter_key;
		filter = other->filter;
	}
};

// whether a cast hit, given back by value
struct s_havok_tree_cast_answer
{
	s_havok_tree_cast_answer() {}

	bool hit;
};

// whether a test passed, given back by value
struct s_havok_ray_test_result
{
	s_havok_ray_test_result() {}

	bool value;
};

// what decides whether a leaf is cast against
class c_havok_ray_leaf_filter
{
public:
	virtual s_havok_ray_test_result slot_0(s_havok_filtered_ray const *ray, void const *shape, long key) = 0;
};

struct s_havok_ray_callback_limit
{
	long field_0;
	long early_out_fraction;
};

// where the closest hit so far is kept
struct s_havok_closest_ray_hit
{
	char unknown0[0x10];
	long key;
	long fraction;
};

// a leaf's shape as the cast sees it
class c_havok_raycast_leaf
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
	virtual s_havok_ray_test_result cast_closest(s_havok_filtered_ray const *ray, s_havok_closest_ray_hit *closest) = 0;
	virtual void cast_reporting(s_havok_filtered_ray const *ray, void const *hit_info, c_collision_instance_query *callback) = 0;
};

// the shape the tree's leaves belong to: its slot 13 gives a leaf's shape
class c_havok_raycast_collection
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
	virtual c_havok_raycast_leaf *leaf_at_key(long key, void *buffer) = 0;
};

// what a reporting cast passes on with a leaf
struct s_havok_ray_leaf_context
{
	c_havok_raycast_leaf *leaf;
	long key;
	long placement;
	s_havok_ray_context *output;
};

// a vector of four copies of a float
__forceinline __m128 havok_tree_ray_walk_splat(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

// a vector of four floats; its operations change it in place
struct s_havok_ray_vector
{
	__m128 value;

	void operator=(s_havok_ray_vector const &other)
	{
		value = other.value;
	}

	// one of its four terms
	float &operator()(int i)
	{
		return value.m128_f32[i];
	}

	float operator()(int i) const
	{
		return value.m128_f32[i];
	}

	// this vector less another
	void subtract(s_havok_ray_vector const &other)
	{
		value = _mm_sub_ps(value, other.value);
	}

	// this vector times a number
	void scale(float factor)
	{
		value = _mm_mul_ps(havok_tree_ray_walk_splat(factor), value);
	}
};

// the nodes still to visit: the offset of the tree's fixed point, the depth,
// the size of one unit, the base of the leaves' keys, and a value the commands
// set
struct s_havok_ray_walk_state
{
	s_havok_ray_vector offset;
	long depth;
	float scale;
	long key_base;
	long values[1];
};

// the ray's two ends in the tree's fixed-point units
struct s_havok_grid_ray
{
	s_havok_ray_vector from;
	s_havok_ray_vector to;
};

struct c_havok_tree_ray_cast
{
	char unknown0[0x10];
	s_havok_raycast_tree const *tree;
	float inverse_scale;
	char unknown18[8];
	s_havok_filtered_ray ray;
	bool hit;
	union
	{
		long cutoff_fraction;
		float fraction;
	};
	s_havok_closest_ray_hit *closest;
	c_collision_instance_query *callback;
	s_havok_ray_context *output;
	c_havok_raycast_collection const *shape;

	s_havok_tree_cast_answer havok_tree_cast_ray(void const *shape, void const *tree, void const *ray, void *output);
	void havok_tree_collect_ray_hits(void const *shape, void const *tree, s_havok_shape_ray const *ray, s_havok_ray_context *output, c_collision_instance_query *callback);
	void havok_tree_walk_ray_cells(s_havok_ray_walk_state *pending, void const *root, s_havok_grid_ray *const ray);
};

// a big-endian number of two, three or four bytes
#define READ_2_3009E0(p) (((p)[0] << 8) + (p)[1])
#define READ_3_3009E0(p) (((((p)[0] << 8) + (p)[1]) << 8) + (p)[2])
#define READ_4_3009E0(p) (((((((p)[0] << 8) + (p)[1]) << 8) + (p)[2]) << 8) + (p)[3])

// a big-endian number of three bytes, each byte named
__forceinline long havok_tree_ray_read_be24(unsigned char const *p)
{
	long const high = p[0];
	long const middle = p[1];
	long const low = p[2];
	return (high << 16) + (middle << 8) + low;
}

// the position as a copy that may be changed: the caller's at first
__forceinline s_havok_ray_walk_state *havok_ray_get_writable_state(s_havok_ray_walk_state *&position, s_havok_ray_walk_state &copy)
{
	if (position != &copy)
	{
		copy = *position;
		position = &copy;
	}
	return &copy;
}

// the point a fraction of the way from one point to another
__forceinline __m128 havok_tree_ray_lerp(__m128 from, __m128 to, float fraction)
{
	__m128 const t = havok_tree_ray_walk_splat(fraction);
	return _mm_add_ps(_mm_mul_ps(_mm_sub_ps(*(__m128 const *)g_havok_interpolation_ones, t), from), _mm_mul_ps(t, to));
}

// The ray's walk down the tree: splits test the ray's two ends against the
// two children's ranges along an axis or a diagonal, visiting the near child
// first (recursively, with the ray cut at the split) and then the far one
// with what is left of the ray; bounds cut the ray to a node's range; each
// leaf reached is cast against.
// @retail 0x3009e0
void c_havok_tree_ray_cast::havok_tree_walk_ray_cells(s_havok_ray_walk_state *position, void const *root, s_havok_grid_ray *const segment)
{
	unsigned char const *commands = (unsigned char const *)root;
	s_havok_ray_walk_state copy;
	s_havok_grid_ray other;
	long first_offset;
	long second_offset;
	long axis;
	long key;
	long value;
	float first_end;
	float second_start;
	float a;
	float b;
	float low;
	float high;
	for (;;)
	{
		unsigned char const code = *commands;
		long const op = code;
		axis = 999;
		switch (op)
		{
		case 0x13:
			first_end = (float)(commands[1] * 2);
			second_start = (float)(commands[2] * 2);
			a = segment->from(2) + segment->from(1);
			b = segment->to(2) + segment->to(1);
			goto split_4;
		case 0x14:
			first_end = (float)(commands[1] * 2 - 0xff);
			second_start = (float)(commands[2] * 2 - 0xff);
			a = segment->from(1) - segment->from(2);
			b = segment->to(1) - segment->to(2);
			goto split_4;
		case 0x15:
			first_end = (float)(commands[1] * 2);
			second_start = (float)(commands[2] * 2);
			a = segment->from(2) + segment->from(0);
			b = segment->to(2) + segment->to(0);
			goto split_4;
		case 0x16:
			first_end = (float)(commands[1] * 2 - 0xff);
			second_start = (float)(commands[2] * 2 - 0xff);
			a = segment->from(0) - segment->from(2);
			b = segment->to(0) - segment->to(2);
			goto split_4;
		case 0x17:
			first_end = (float)(commands[1] * 2);
			second_start = (float)(commands[2] * 2);
			a = segment->from(1) + segment->from(0);
			b = segment->to(1) + segment->to(0);
			goto split_4;
		case 0x18:
			first_end = (float)(commands[1] * 2 - 0xff);
			second_start = (float)(commands[2] * 2 - 0xff);
			a = segment->from(0) - segment->from(1);
			b = segment->to(0) - segment->to(1);
			goto split_4;
		case 0x19:
			first_end = (float)(commands[1] * 3);
			second_start = (float)(commands[2] * 3);
			a = segment->from(2) + segment->from(1) + segment->from(0);
			b = segment->to(2) + segment->to(1) + segment->to(0);
			goto split_4;
		case 0x1a:
			first_end = (float)((commands[1] - 0x55) * 3);
			second_start = (float)((commands[2] - 0x55) * 3);
			a = segment->from(1) + segment->from(0) - segment->from(2);
			b = segment->to(1) + segment->to(0) - segment->to(2);
			goto split_4;
		case 0x1b:
			first_end = (float)((commands[1] - 0x55) * 3);
			second_start = (float)((commands[2] - 0x55) * 3);
			a = segment->from(0) - segment->from(1) + segment->from(2);
			b = segment->to(0) - segment->to(1) + segment->to(2);
			goto split_4;
		case 0x1c:
			first_end = (float)((commands[1] - 0xaa) * 3);
			second_start = (float)((commands[2] - 0xaa) * 3);
			a = segment->from(0) - segment->from(1) - segment->from(2);
			b = segment->to(0) - segment->to(1) - segment->to(2);
			goto split_4;
		case 0x20:
		case 0x21:
		case 0x22:
			axis = op - 0x20;
			second_start = (float)commands[1];
			first_end = second_start + 1.0f;
			commands += 3;
			first_offset = 0;
			second_offset = commands[-1];
			a = segment->from(axis);
			b = segment->to(axis);
			goto split;
		case 0x23:
		case 0x24:
		case 0x25:
			axis = op - 0x23;
			first_end = (float)commands[1];
			second_start = (float)commands[2];
			a = segment->from(axis);
			b = segment->to(axis);
			commands += 7;
			first_offset = READ_2_3009E0(commands - 4);
			second_offset = READ_2_3009E0(commands - 2);
			goto split;
		case 0x10:
		case 0x11:
		case 0x12:
			axis = op - 0x10;
			first_end = (float)commands[1];
			second_start = (float)commands[2];
			a = segment->from(axis);
			b = segment->to(axis);
		split_4:
			second_offset = commands[3];
			commands += 4;
			first_offset = 0;
		split:
			// both ends before the second child: only the first is reached
			if (b < second_start && a < second_start)
			{
				commands += first_offset;
				continue;
			}
			commands += second_offset;
			// both ends past the first child: only the second is reached
			if (a > first_end && b > first_end)
			{
				continue;
			}
			{
				float const high_a = a - first_end;
				__m128 const from = segment->from.value;
				__m128 const to = segment->to.value;
				other.from.value = from;
				other.to.value = to;
				float const low_a = a - second_start;
				float const high_b = b - first_end;
				float const low_b = b - second_start;
				if (high_a < high_b)
				{
					// the first child first, with the ray cut where it leaves it
					if (high_b * high_a < 0.0f)
					{
						other.to.value = havok_tree_ray_lerp(from, to, high_a / (high_a - high_b));
					}
					havok_tree_walk_ray_cells(position, commands - second_offset + first_offset, &other);
					if (low_b * low_a < 0.0f)
					{
						segment->from.value = havok_tree_ray_lerp(segment->from.value, segment->to.value, low_a / (low_a - low_b));
					}
					if (fraction < 1.0f)
					{
						segment->to.value = _mm_sub_ps(havok_tree_ray_lerp(this->ray.from, this->ray.to, fraction), tree->origin);
						segment->to.scale(position->scale);
						segment->to.subtract(position->offset);
						if (axis < 3 && segment->to(axis) < second_start)
						{
							return;
						}
					}
				}
				else
				{
					// the second child first, with the ray cut where it leaves it
					if (low_b * low_a < 0.0f)
					{
						other.to.value = havok_tree_ray_lerp(from, to, low_a / (low_a - low_b));
					}
					havok_tree_walk_ray_cells(position, commands, &other);
					if (high_b * high_a < 0.0f)
					{
						segment->from.value = havok_tree_ray_lerp(segment->from.value, segment->to.value, high_a / (high_a - high_b));
					}
					if (fraction < 1.0f)
					{
						segment->to.value = _mm_sub_ps(havok_tree_ray_lerp(this->ray.from, this->ray.to, fraction), tree->origin);
						segment->to.scale(position->scale);
						segment->to.subtract(position->offset);
						if (axis < 3 && segment->to(axis) > first_end)
						{
							return;
						}
					}
					commands += first_offset - second_offset;
				}
			}
			continue;
		case 0x29:
		case 0x2a:
		case 0x2b:
			axis = op - 0x29;
			low = ((float)READ_3_3009E0(commands + 1) * inverse_scale) * position->scale;
			low -= position->offset(axis);
			high = ((float)havok_tree_ray_read_be24(commands + 4) * inverse_scale) * position->scale - position->offset(axis);
			commands += 7;
			goto bounds;
		case 0x26:
		case 0x27:
		case 0x28:
			axis = op - 0x26;
			low = (float)commands[1];
			high = (float)commands[2];
			commands += 3;
		bounds:
			// the ray cut to the node's range along the axis
			{
				a = segment->from(axis);
				b = segment->to(axis);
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
				__m128 const from = segment->from.value;
				__m128 const to = segment->to.value;
				float const high_a = a - high;
				float const high_b = b - high;
				if (high_a * high_b < 0.0f)
				{
					(&segment->from)[1 - flip].value = havok_tree_ray_lerp(from, to, high_a / (high_a - high_b));
				}
				float const low_a = a - low;
				float const low_b = b - low;
				if (low_a * low_b < 0.0f)
				{
					(&segment->from)[flip].value = havok_tree_ray_lerp(from, to, low_a / (low_a - low_b));
				}
			}
			continue;
		case 0x05:
			commands += commands[1] + 2;
			continue;
		case 0x06:
			commands += READ_2_3009E0(commands + 1) + 3;
			continue;
		case 0x07:
			commands += READ_3_3009E0(commands + 1) + 4;
			continue;
		case 0x01:
		case 0x02:
		case 0x03:
		case 0x04:
		{
			s_havok_ray_vector corner;
			corner(0) = (float)commands[1];
			corner(1) = (float)commands[2];
			corner(2) = (float)commands[3];
			corner(3) = 0.0f;
			segment->from.subtract(corner);
			segment->to.subtract(corner);
			float const factor = (float)(1 << code);
			segment->from.scale(factor);
			segment->to.scale(factor);
			copy.offset.value = _mm_mul_ps(havok_tree_ray_walk_splat(factor), _mm_add_ps(position->offset.value, corner.value));
			copy.depth = position->depth + op;
			copy.scale = factor * position->scale;
			copy.values[0] = position->values[0];
			copy.key_base = position->key_base;
			position = &copy;
			commands += 4;
			continue;
		}
		case 0x09:
		{
			long const delta = commands[1];
			havok_ray_get_writable_state(position, copy)->key_base += delta;
			commands += 2;
			continue;
		}
		case 0x0a:
		{
			long const delta = READ_2_3009E0(commands + 1);
			havok_ray_get_writable_state(position, copy)->key_base += delta;
			commands += 3;
			continue;
		}
		case 0x0b:
		{
			long const start = READ_4_3009E0(commands + 1);
			havok_ray_get_writable_state(position, copy)->key_base = start;
			commands += 5;
			continue;
		}
		// the value in the first of four slots (retail writes the slot the
		// command names, past the end for the other three)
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
			copy.values[op - 0x64] = READ_2_3009E0(commands + 1);
			commands += 3;
			goto record_value;
		case 0x68:
		case 0x69:
		case 0x6a:
		case 0x6b:
			copy.values[op - 0x68] = READ_4_3009E0(commands + 1);
			commands += 5;
		record_value:
			value = copy.values[0];
			havok_ray_get_writable_state(position, copy)->values[0] = value;
			continue;
		case 0x50:
			key = commands[1];
			goto reached;
		case 0x51:
			key = READ_2_3009E0(commands + 1);
			goto reached;
		case 0x52:
			key = READ_3_3009E0(commands + 1);
			goto reached;
		case 0x53:
		{
			long &sum = key;
			sum = READ_2_3009E0(commands + 1) << 16;
			sum += READ_2_3009E0(commands + 3);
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
	key += position->key_base;
	if (ray.filter != 0 && !ray.filter->slot_0(&ray, shape, key).value)
	{
		return;
	}
#if GAME_BUILD // a shape's vectors are built in here and need a 16-byte place, which another compiler gives only when asked
	__declspec(align(16))
#endif
	char buffer[0x100];
	c_havok_raycast_leaf *leaf = ((c_havok_raycast_collection *)shape)->leaf_at_key(key, buffer);
	if (closest != 0)
	{
		if (!leaf->cast_closest(&ray, closest).value)
		{
			return;
		}
		hit = true;
		cutoff_fraction = closest->fraction;
		closest->key = key;
	}
	else
	{
		s_havok_ray_leaf_context info;
		info.output = output;
		info.placement = ((long *)output)[2];
		info.leaf = leaf;
		info.key = key;
		leaf->cast_reporting(&ray, &info, callback);
		cutoff_fraction = ((s_havok_ray_callback_limit const *)callback)->early_out_fraction;
	}
}

// a vector of four copies of a float
inline __m128 havok_tree_ray_splat_scale(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

// the cast run with its closest hit so far at the far end; whether it hit
// @retail 0x301720
s_havok_tree_cast_answer c_havok_tree_ray_cast::havok_tree_cast_ray(void const *shape_, void const *tree_, void const *ray_, void *output_)
{
	shape = (c_havok_raycast_collection const *)shape_;
	s_havok_raycast_tree const *source = (s_havok_raycast_tree const *)tree_;
	tree = source;
	closest = (s_havok_closest_ray_hit *)output_;
	// the tree's commands are always there
	void const *const root = source->root;
	__assume(root != 0);
	fraction = 1.0f;
	s_havok_ray_walk_state pending;
	pending.offset.value = _mm_setzero_ps();
	inverse_scale = 1.0f / tree->origin.m128_f32[3];
	float const scale = tree->origin.m128_f32[3] * (1.0f / 65536.0f);
	pending.scale = scale;
	s_havok_filtered_ray const *input = (s_havok_filtered_ray const *)ray_;
	s_havok_grid_ray fixed;
	fixed.from.value = _mm_sub_ps(input->from, source->origin);
	fixed.to.value = _mm_sub_ps(input->to, source->origin);
	fixed.from.value = _mm_mul_ps(havok_tree_ray_splat_scale(scale), fixed.from.value);
	fixed.to.value = _mm_mul_ps(havok_tree_ray_splat_scale(scale), fixed.to.value);
	ray.copy_from(input);
	hit = false;
	pending.key_base = 0;
	pending.depth = 0;
	pending.values[0] = 0;
	havok_tree_walk_ray_cells(&pending, root, &fixed);
	s_havok_tree_cast_answer result;
	result.hit = hit;
	return result;
}

// Converts the ray to grid coordinates and reports leaf hits through a callback using its current cutoff.
// @retail 0x301800
void c_havok_tree_ray_cast::havok_tree_collect_ray_hits(void const *shape_, void const *tree_, s_havok_shape_ray const *ray_, s_havok_ray_context *output_, c_collision_instance_query *callback_)
{
	shape = (c_havok_raycast_collection const *)shape_;
	closest = 0;
	output = output_;
	callback = callback_;
	cutoff_fraction = ((s_havok_ray_callback_limit const *)callback_)->early_out_fraction;
	s_havok_raycast_tree const *source = (s_havok_raycast_tree const *)tree_;
	tree = source;
	// the tree's commands are always there
	void const *const root = source->root;
	__assume(root != 0);
	s_havok_ray_walk_state pending;
	pending.offset.value = _mm_setzero_ps();
	inverse_scale = 1.0f / tree->origin.m128_f32[3];
	float const scale = tree->origin.m128_f32[3] * (1.0f / 65536.0f);
	pending.scale = scale;
	s_havok_filtered_ray const *input = (s_havok_filtered_ray const *)ray_;
	s_havok_grid_ray fixed;
	fixed.from.value = _mm_sub_ps(input->from, source->origin);
	fixed.to.value = _mm_sub_ps(input->to, source->origin);
	fixed.from.value = _mm_mul_ps(havok_tree_ray_splat_scale(scale), fixed.from.value);
	fixed.to.value = _mm_mul_ps(havok_tree_ray_splat_scale(scale), fixed.to.value);
	ray.copy_from(input);
	hit = false;
	pending.key_base = 0;
	pending.depth = 0;
	pending.values[0] = 0;
	havok_tree_walk_ray_cells(&pending, root, &fixed);
}
