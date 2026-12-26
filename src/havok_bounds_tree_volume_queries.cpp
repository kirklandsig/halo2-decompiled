// @flags /O2 /GL-
// Havok walks the geometry visibility tree to find parts or subparts that may intersect
// a sphere or a volume bounded by planes. havok_tree_visibility.cpp prepares both queries.
// The walk reads byte commands with fixed-point coordinates. It records enclosed branches as
// pairs of first and last leaf offsets and lists leaves reached individually in a separate array.
#include <xmmintrin.h>
#include "havok_growable_array.h"
#include "havok_text_stream.h"
#include "havok_output_streams.h"

enum e_havok_tree_box_test
{
	_havok_tree_box_test_outside = 0,
	_havok_tree_box_test_inside = 1,
	_havok_tree_box_test_continue = 2
};

enum
{
	k_havok_maximum_plane_groups = 8,
	k_havok_all_four_planes_mask = 0xf
};

// Subtracting the first opcode of a group gives the axis, inline leaf offset or value slot.
// Macros supply the opcode bases as integer literals to match the original's code.
#define _havok_tree_command_split_x 0x10
#define _havok_tree_command_single_split_x 0x20
#define _havok_tree_command_wide_split_x 0x23
#define _havok_tree_command_bounds_x 0x26
#define _havok_tree_command_wide_bounds_x 0x29
#define k_havok_tree_inline_leaf_base 0x30
#define k_havok_tree_set_value_one_byte_base 0x60
#define k_havok_tree_set_value_two_bytes_base 0x64
#define k_havok_tree_set_value_four_bytes_base 0x68

enum e_havok_tree_command
{
	_havok_tree_command_end = 0x00,
	_havok_tree_command_rescale_1 = 0x01,
	_havok_tree_command_rescale_2 = 0x02,
	_havok_tree_command_rescale_3 = 0x03,
	_havok_tree_command_rescale_4 = 0x04,
	_havok_tree_command_skip_distance_one_byte = 0x05,
	_havok_tree_command_skip_distance_two_bytes = 0x06,
	_havok_tree_command_skip_distance_three_bytes = 0x07,
	_havok_tree_command_add_offset_one_byte = 0x09,
	_havok_tree_command_add_offset_two_bytes = 0x0a,
	_havok_tree_command_set_offset_four_bytes = 0x0b,
	_havok_tree_command_split_y = 0x11,
	_havok_tree_command_split_z = 0x12,
	_havok_tree_command_single_split_y = 0x21,
	_havok_tree_command_single_split_z = 0x22,
	_havok_tree_command_wide_split_y = 0x24,
	_havok_tree_command_wide_split_z = 0x25,
	_havok_tree_command_bounds_y = 0x27,
	_havok_tree_command_bounds_z = 0x28,
	_havok_tree_command_wide_bounds_y = 0x2a,
	_havok_tree_command_wide_bounds_z = 0x2b,
	_havok_tree_command_leaf_one_byte = 0x50,
	_havok_tree_command_leaf_two_bytes = 0x51,
	_havok_tree_command_leaf_three_bytes = 0x52,
	_havok_tree_command_leaf_four_bytes = 0x53
};

// the part of the walk's state that adding a leaf needs
struct s_havok_tree_position
{
	long offset;
	long values[1];
};

HAVOK_GROWABLE_ARRAY(s_havok_tree_leaf_offsets, long);

// adds the first and the last leaf below a node to a list (src/havok_convex_search_initialization.cpp)
class c_havok_tree_node_collector
{
public:
	s_havok_tree_leaf_offsets *offsets;

	void havok_tree_append_last_leaf(s_havok_tree_position const *position, unsigned char const *commands);
	void havok_tree_append_first_leaf(s_havok_tree_position const *position, unsigned char const *commands);
};

// Where the walk stands: the offset added to that of each leaf, a value the commands set, the corner that
// byte coordinates count from, and the shift that brings them to the tree's units (16 at the root).
struct s_havok_tree_walk_state
{
	long offset;
	long values[1];
	long corner[3];
	long shift;
};

// Gives a position that may be changed. The caller's own is left alone: the first change copies it.
__forceinline s_havok_tree_walk_state *havok_tree_walk_state_make_copy(s_havok_tree_walk_state *&position, s_havok_tree_walk_state &copy)
{
	if (position != &copy)
	{
		copy = *position;
		position = &copy;
	}
	return &copy;
}

// a big-endian number of two, three or four bytes
#define HAVOK_VOLUME_TREE_READ_TWO_BYTES(p) (((p)[0] << 8) + (p)[1])
#define HAVOK_VOLUME_TREE_READ_THREE_BYTES(p) (((((p)[0] << 8) + (p)[1]) << 8) + (p)[2])
#define HAVOK_VOLUME_TREE_READ_FOUR_BYTES(p) (((((((p)[0] << 8) + (p)[1]) << 8) + (p)[2]) << 8) + (p)[3])

// The same as HAVOK_VOLUME_TREE_READ_THREE_BYTES. Written this way to match the original's code.
__forceinline long havok_tree_read_three_bytes(unsigned char const *p)
{
	long const high = p[0];
	long const middle = p[1];
	long const low = p[2];
	return (high << 16) + (middle << 8) + low;
}

static __declspec(align(16)) const unsigned long g_havok_vector_absolute_value_mask[4] = {0x7fffffff, 0x7fffffff, 0x7fffffff, 0x7fffffff};

// Command 0x00 ends a branch. Commands 0x01 to 0x04 move the corner and lower the shift by the command value.
// Commands 0x05 to 0x07 skip bytes. Commands 0x09 and 0x0a add to the leaf offset and 0x0b replaces it.
// Commands 0x10 to 0x12 and 0x20 to 0x25 split a box along x, y or z in repeating groups of three.
// Commands 0x13 to 0x1c visit both branches with the whole box.
// Commands 0x26 to 0x28 give one-byte bounds relative to the current corner and shift.
// Commands 0x29 to 0x2b give absolute three-byte bounds in tree units.
// Commands 0x30 to 0x4f encode a leaf directly and 0x50 to 0x53 read its offset from the following bytes.
// Commands 0x60 to 0x6b select one of four value slots. The three groups of four commands
// read one, two or four bytes respectively. Only slot zero has storage in the walk state.

// the sum of a vector's first three terms, in the first
inline __m128 havok_vector_add_components(__m128 const &v)
{
	return _mm_add_ss(_mm_shuffle_ps(v, v, 0xaa), _mm_add_ss(_mm_shuffle_ps(v, v, 0x55), v));
}

struct s_havok_tree_node_box
{
	__m128 lower;
	__m128 upper;
};

// four planes, each vector holding one term of all four
struct s_havok_four_planes
{
	__m128 x;
	__m128 y;
	__m128 z;
	__m128 d;
};

// Each group holds four planes with doubled signed distances at the tree origin. The magnitudes
// array holds the absolute value of each normal component. For an enclosed node, held records
// the first and last leaf.
struct s_havok_plane_set_test
{
	c_havok_tree_node_collector held;
	char unknown4[0xc];
	long group_count;
	char unknown14[0xc];
	s_havok_four_planes groups[k_havok_maximum_plane_groups];
	s_havok_four_planes magnitudes[k_havok_maximum_plane_groups];

	// Negative plane values lie inside. For each plane, distance - reach and distance + reach
	// are twice the minimum and maximum values over the box. A clear sign bit in any minimum
	// rejects the box. All maximum sign bits must be set to accept the whole branch.
	__forceinline int test_box(__m128 const *box, s_havok_tree_walk_state const *position, unsigned char const *commands)
	{
		int inside = k_havok_all_four_planes_mask;
		s_havok_four_planes const *group = groups;
		s_havok_four_planes const *magnitude = magnitudes;
		__m128 const centre = _mm_add_ps(box[0], box[1]);
		__m128 const extent = _mm_sub_ps(box[1], box[0]);
		long remaining = group_count - 1;
		if (remaining >= 0)
		{
			__m128 const extent_z = _mm_shuffle_ps(extent, extent, 0xaa);
			__m128 const extent_y = _mm_shuffle_ps(extent, extent, 0x55);
			__m128 const extent_x = _mm_shuffle_ps(extent, extent, 0x00);
			__m128 const centre_z = _mm_shuffle_ps(centre, centre, 0xaa);
			__m128 const centre_y = _mm_shuffle_ps(centre, centre, 0x55);
			__m128 const centre_x = _mm_shuffle_ps(centre, centre, 0x00);
			for (; remaining >= 0; remaining--)
			{
				__m128 const reach = _mm_add_ps(
					_mm_add_ps(_mm_mul_ps(magnitude->x, extent_x), _mm_mul_ps(magnitude->y, extent_y)),
					_mm_add_ps(_mm_mul_ps(magnitude->z, extent_z), magnitude->d));
				__m128 const distance = _mm_add_ps(
					_mm_add_ps(_mm_mul_ps(group->x, centre_x), _mm_mul_ps(group->y, centre_y)),
					_mm_add_ps(_mm_mul_ps(group->z, centre_z), group->d));
				if (_mm_movemask_ps(_mm_sub_ps(distance, reach)) != k_havok_all_four_planes_mask)
				{
					return _havok_tree_box_test_outside;
				}
				inside &= _mm_movemask_ps(_mm_add_ps(distance, reach));
				group++;
				magnitude++;
			}
		}
		if (inside == k_havok_all_four_planes_mask)
		{
			held.havok_tree_append_first_leaf((s_havok_tree_position const *)position, commands);
			held.havok_tree_append_last_leaf((s_havok_tree_position const *)position, commands);
			return _havok_tree_box_test_inside;
		}
		return _havok_tree_box_test_continue;
	}
};

// The walk that collects what a set of planes encloses or cuts. leaf_indices takes the leaves the walk arrives at,
// which may lie only partly inside. scale is the size of one tree unit.
class c_havok_tree_plane_query
{
public:
	s_havok_tree_leaf_offsets *leaf_indices;
	char unknown4[0xc];
	float scale;
	char unknown14[0xc];
	s_havok_plane_set_test test;

	void havok_tree_collect_within_planes(s_havok_tree_walk_state *position, void const *root, s_havok_tree_node_box const *root_box);
};

// Walks the tree from the command at root and collects the leaves that are not outside any of the planes.
// root_box is the box of the first node; the walk narrows it in place.
// @retail 0x2dc220
void c_havok_tree_plane_query::havok_tree_collect_within_planes(s_havok_tree_walk_state *position, void const *root, s_havok_tree_node_box const *root_box)
{
	s_havok_tree_walk_state copy;
	__m128 *box = (__m128 *)root_box;
	unsigned char const *commands = (unsigned char const *)root;
	__m128 other[2];
	long first_offset;
	long second_offset;
	long reached_offset;
	long slot_zero_value;
	for (;;)
	{
		long const op = *commands;
		switch (op)
		{
		// Visit both branches with the whole box.
		case 0x13: case 0x14: case 0x15: case 0x16: case 0x17: case 0x18: case 0x19:
		case 0x1a: case 0x1b: case 0x1c:
		{
			long const skip = commands[3];
			other[0] = box[0];
			other[1] = box[1];
			commands += 4;
			havok_tree_collect_within_planes(position, commands, (s_havok_tree_node_box const *)other);
			commands += skip;
			continue;
		}
		// Split along one axis with explicit child bounds and a one-byte second offset.
		case _havok_tree_command_split_x:
		case _havok_tree_command_split_y:
		case _havok_tree_command_split_z:
		{
			other[0] = box[0];
			other[1] = box[1];
			long const low = commands[2];
			box[1].m128_f32[op - _havok_tree_command_split_x] = (float)((commands[1] << position->shift) + position->corner[op - _havok_tree_command_split_x]) * scale;
			other[0].m128_f32[op - _havok_tree_command_split_x] = (float)((low << position->shift) + position->corner[op - _havok_tree_command_split_x]) * scale;
			first_offset = 0;
			commands += 4;
			second_offset = commands[-1];
			goto split;
		}
		// Split along one axis with a one-step overlap at the current shift and a one-byte second offset.
		case _havok_tree_command_single_split_x:
		case _havok_tree_command_single_split_y:
		case _havok_tree_command_single_split_z:
		{
			other[0] = box[0];
			other[1] = box[1];
			long const low = commands[1];
			long high = low + 1;
			long &kept = high;
			kept = (kept << position->shift) + position->corner[op - _havok_tree_command_single_split_x];
			other[0].m128_f32[op - _havok_tree_command_single_split_x] = (float)((low << position->shift) + position->corner[op - _havok_tree_command_single_split_x]) * scale;
			box[1].m128_f32[op - _havok_tree_command_single_split_x] = (float)kept * scale;
			first_offset = 0;
			second_offset = commands[2];
			commands += 3;
			goto split;
		}
		// Split along one axis with explicit child bounds and two-byte branch offsets.
		case _havok_tree_command_wide_split_x:
		case _havok_tree_command_wide_split_y:
		case _havok_tree_command_wide_split_z:
		{
			other[0] = box[0];
			other[1] = box[1];
			long const low = commands[2];
			box[1].m128_f32[op - _havok_tree_command_wide_split_x] = (float)((commands[1] << position->shift) + position->corner[op - _havok_tree_command_wide_split_x]) * scale;
			other[0].m128_f32[op - _havok_tree_command_wide_split_x] = (float)((low << position->shift) + position->corner[op - _havok_tree_command_wide_split_x]) * scale;
			first_offset = HAVOK_VOLUME_TREE_READ_TWO_BYTES(commands + 3);
			second_offset = HAVOK_VOLUME_TREE_READ_TWO_BYTES(commands + 5);
			commands += 7;
		}
		split:
		// Bounds that follow a split narrow the box of a side: first box, then other.
		for (long bound = commands[first_offset]; bound >= _havok_tree_command_bounds_x && bound <= _havok_tree_command_wide_bounds_z; bound = commands[first_offset])
		{
			unsigned char const *bound_command = commands + first_offset;
			if (bound >= _havok_tree_command_wide_bounds_x)
			{
				long high = bound_command[1];
				long &kept = high;
				kept <<= 8;
				long const lower_bound = ((bound_command[2] + kept) << 8) + bound_command[3];
				box[0].m128_f32[bound - _havok_tree_command_wide_bounds_x] = (float)lower_bound * scale;
				box[1].m128_f32[bound - _havok_tree_command_wide_bounds_x] = (float)HAVOK_VOLUME_TREE_READ_THREE_BYTES(bound_command + 4) * scale;
				first_offset += 7;
			}
			else
			{
				box[0].m128_f32[bound - _havok_tree_command_bounds_x] = (float)((bound_command[1] << position->shift) + position->corner[bound - _havok_tree_command_bounds_x]) * scale;
				box[1].m128_f32[bound - _havok_tree_command_bounds_x] = (float)((bound_command[2] << position->shift) + position->corner[bound - _havok_tree_command_bounds_x]) * scale;
				first_offset += 3;
			}
		}
		for (long bound = commands[second_offset]; bound >= _havok_tree_command_bounds_x && bound <= _havok_tree_command_wide_bounds_z; bound = commands[second_offset])
		{
			unsigned char const *bound_command = commands + second_offset;
			if (bound >= _havok_tree_command_wide_bounds_x)
			{
				other[0].m128_f32[bound - _havok_tree_command_wide_bounds_x] = (float)HAVOK_VOLUME_TREE_READ_THREE_BYTES(bound_command + 1) * scale;
				// Written this way to match the original's code.
				long low_byte;
				long &low = low_byte;
				long high_bytes = bound_command[4];
				long &upper = high_bytes;
				upper <<= 8;
				upper += bound_command[5];
				upper <<= 8;
				low = bound_command[6];
				other[1].m128_f32[bound - _havok_tree_command_wide_bounds_x] = (float)(upper + low) * scale;
				second_offset += 7;
			}
			else
			{
				other[0].m128_f32[bound - _havok_tree_command_bounds_x] = (float)((bound_command[1] << position->shift) + position->corner[bound - _havok_tree_command_bounds_x]) * scale;
				other[1].m128_f32[bound - _havok_tree_command_bounds_x] = (float)((bound_command[2] << position->shift) + position->corner[bound - _havok_tree_command_bounds_x]) * scale;
				second_offset += 3;
			}
		}
		// Test both child boxes and recurse only when both need further walking.
		{
			unsigned char const *second = commands + second_offset;
			int const second_state = test.test_box(other, position, second);
			unsigned char const *first = commands + first_offset;
			int const first_state = test.test_box(box, position, first);
			if (second_state != _havok_tree_box_test_continue)
			{
				if (first_state != _havok_tree_box_test_continue)
				{
					return;
				}
				commands = first;
			}
			else if (first_state != _havok_tree_box_test_continue)
			{
				box[0] = other[0];
				box[1] = other[1];
				commands = second;
			}
			else
			{
				havok_tree_collect_within_planes(position, second, (s_havok_tree_node_box const *)other);
				commands = first;
			}
		}
		continue;
		// Narrow one axis directly and test the box once consecutive bound commands finish.
		case _havok_tree_command_wide_bounds_x:
		case _havok_tree_command_wide_bounds_y:
		case _havok_tree_command_wide_bounds_z:
			box[0].m128_f32[op - _havok_tree_command_wide_bounds_x] = (float)HAVOK_VOLUME_TREE_READ_THREE_BYTES(commands + 1) * scale;
			box[1].m128_f32[op - _havok_tree_command_wide_bounds_x] = (float)HAVOK_VOLUME_TREE_READ_THREE_BYTES(commands + 4) * scale;
			commands += 7;
			goto bounds;
		case _havok_tree_command_bounds_x:
		case _havok_tree_command_bounds_y:
		case _havok_tree_command_bounds_z:
			box[0].m128_f32[op - _havok_tree_command_bounds_x] = (float)((commands[1] << position->shift) + position->corner[op - _havok_tree_command_bounds_x]) * scale;
			box[1].m128_f32[op - _havok_tree_command_bounds_x] = (float)((commands[2] << position->shift) + position->corner[op - _havok_tree_command_bounds_x]) * scale;
			commands += 3;
		bounds:
		{
			unsigned char const next = *commands;
			if (next >= _havok_tree_command_bounds_x && next <= _havok_tree_command_wide_bounds_z)
			{
				continue;
			}
			if (test.test_box(box, position, commands) != _havok_tree_box_test_continue)
			{
				return;
			}
			continue;
		}
		// Skip ahead over an encoded byte distance.
		case _havok_tree_command_skip_distance_one_byte:
			commands += commands[1] + 2;
			continue;
		case _havok_tree_command_skip_distance_two_bytes:
			commands += HAVOK_VOLUME_TREE_READ_TWO_BYTES(commands + 1) + 3;
			continue;
		case _havok_tree_command_skip_distance_three_bytes:
			commands += HAVOK_VOLUME_TREE_READ_THREE_BYTES(commands + 1) + 4;
			continue;
		// Move the local origin and lower the coordinate shift.
		case _havok_tree_command_rescale_1:
		case _havok_tree_command_rescale_2:
		case _havok_tree_command_rescale_3:
		case _havok_tree_command_rescale_4:
			copy.corner[0] = (commands[1] << position->shift) + position->corner[0];
			copy.corner[1] = (commands[2] << position->shift) + position->corner[1];
			copy.corner[2] = (commands[3] << position->shift) + position->corner[2];
			copy.shift = position->shift - op;
			copy.values[0] = position->values[0];
			copy.offset = position->offset;
			position = &copy;
			commands += 4;
			continue;
		// Adjust or replace the base leaf offset.
		case _havok_tree_command_add_offset_one_byte:
		{
			long const delta = commands[1];
			havok_tree_walk_state_make_copy(position, copy)->offset += delta;
			commands += 2;
			continue;
		}
		case _havok_tree_command_add_offset_two_bytes:
		{
			long const delta = HAVOK_VOLUME_TREE_READ_TWO_BYTES(commands + 1);
			havok_tree_walk_state_make_copy(position, copy)->offset += delta;
			commands += 3;
			continue;
		}
		case _havok_tree_command_set_offset_four_bytes:
		{
			long const start = HAVOK_VOLUME_TREE_READ_FOUR_BYTES(commands + 1);
			havok_tree_walk_state_make_copy(position, copy)->offset = start;
			commands += 5;
			continue;
		}
		// These commands name one of four slots, but the state has only the first. As in the original, the
		// others are written past it, into the corner of the copy.
		case k_havok_tree_set_value_one_byte_base:
		case 0x61:
		case 0x62:
		case 0x63:
		{
			long const read = commands[1];
			commands += 2;
			copy.values[op - k_havok_tree_set_value_one_byte_base] = read;
			goto record_value;
		}
		case k_havok_tree_set_value_two_bytes_base:
		case 0x65:
		case 0x66:
		case 0x67:
			copy.values[op - k_havok_tree_set_value_two_bytes_base] = HAVOK_VOLUME_TREE_READ_TWO_BYTES(commands + 1);
			commands += 3;
			goto record_value;
		case k_havok_tree_set_value_four_bytes_base:
		case 0x69:
		case 0x6a:
		case 0x6b:
			copy.values[op - k_havok_tree_set_value_four_bytes_base] = HAVOK_VOLUME_TREE_READ_FOUR_BYTES(commands + 1);
			commands += 5;
		record_value:
			// Before the first copy, slots 1 to 3 leave slot zero unset and the copy overwrites the corner, as in the original.
			slot_zero_value = copy.values[0];
			havok_tree_walk_state_make_copy(position, copy)->values[0] = slot_zero_value;
			continue;
		// The game reports an unknown command and then stops by writing to address 0.
		default:
			g_havok_output_streams->slot_1()->havok_text_stream_write_formatted("unknown command %i\n", op);
			((c_havok_text_stream_flush_view *)g_havok_output_streams->slot_1())->havok_text_stream_flush_target();
			*(long *)0 = 0;
			return;
		// Stop at an empty branch, or decode a leaf offset and record it.
		case _havok_tree_command_end:
			return;
		case _havok_tree_command_leaf_one_byte:
			reached_offset = commands[1];
			goto reached;
		case _havok_tree_command_leaf_two_bytes:
			reached_offset = HAVOK_VOLUME_TREE_READ_TWO_BYTES(commands + 1);
			goto reached;
		case _havok_tree_command_leaf_three_bytes:
			reached_offset = HAVOK_VOLUME_TREE_READ_THREE_BYTES(commands + 1);
			goto reached;
		case _havok_tree_command_leaf_four_bytes:
			reached_offset = HAVOK_VOLUME_TREE_READ_FOUR_BYTES(commands + 1);
			goto reached;
		case k_havok_tree_inline_leaf_base: case 0x31: case 0x32: case 0x33: case 0x34: case 0x35: case 0x36: case 0x37:
		case 0x38: case 0x39: case 0x3a: case 0x3b: case 0x3c: case 0x3d: case 0x3e: case 0x3f:
		case 0x40: case 0x41: case 0x42: case 0x43: case 0x44: case 0x45: case 0x46: case 0x47:
		case 0x48: case 0x49: case 0x4a: case 0x4b: case 0x4c: case 0x4d: case 0x4e: case 0x4f:
			reached_offset = op - k_havok_tree_inline_leaf_base;
			goto reached;
		}

	}

reached:
	leaf_indices->append(position->offset + reached_offset);
}

// The sphere a walk tests against: its doubled centre, relative to the tree's origin, with its diameter as
// the fourth term. held takes the first and the last leaf of each node that lies wholly inside.
struct s_havok_sphere_box_test
{
	c_havok_tree_node_collector held;
	char unknown4[0xc];
	__m128 sphere;

	// Returns outside if the nearest point is outside the sphere and inside if the farthest corner is strictly
	// inside. Otherwise the walk continues, including when the box just touches the sphere.
	__forceinline int test_box(__m128 const *box, s_havok_tree_walk_state const *position, unsigned char const *commands)
	{
		__m128 const extent = _mm_sub_ps(box[1], box[0]);
		float const diameter = sphere.m128_f32[3];
		float const diameter_squared = diameter * diameter;
		// Work at twice the usual scale so the box centre needs no division by two.
		__m128 const distance = _mm_and_ps(_mm_sub_ps(_mm_add_ps(box[0], box[1]), sphere),
			*(__m128 const *)g_havok_vector_absolute_value_mask);
		__m128 const outside = _mm_sub_ps(_mm_min_ps(distance, extent), distance);
		float nearest_squared;
		_mm_store_ss(&nearest_squared, havok_vector_add_components(_mm_mul_ps(outside, outside)));
		if (nearest_squared > diameter_squared)
		{
			return _havok_tree_box_test_outside;
		}
		__m128 const far_corner = _mm_add_ps(distance, extent);
		float farthest_squared;
		_mm_store_ss(&farthest_squared, havok_vector_add_components(_mm_mul_ps(far_corner, far_corner)));
		if (farthest_squared < diameter_squared)
		{
			held.havok_tree_append_first_leaf((s_havok_tree_position const *)position, commands);
			held.havok_tree_append_last_leaf((s_havok_tree_position const *)position, commands);
			return _havok_tree_box_test_inside;
		}
		return _havok_tree_box_test_continue;
	}
};

// The walk that collects what a sphere touches. leaf_indices takes the leaves the walk arrives at, and scale is
// the size of one tree unit.
class c_havok_tree_sphere_collector
{
public:
	s_havok_tree_leaf_offsets *leaf_indices;
	char unknown4[0xc];
	float scale;
	char unknown14[0xc];
	s_havok_sphere_box_test test;

	void havok_tree_collect_touching_sphere(s_havok_tree_walk_state *position, void const *root, __m128 const *root_box);
};

// Walks the tree from the command at root and collects the leaves whose boxes the sphere touches. root_box is
// the box of the first node, its lower and then its upper corner; the walk narrows it in place.
// @retail 0x2dce60
void c_havok_tree_sphere_collector::havok_tree_collect_touching_sphere(s_havok_tree_walk_state *position, void const *root, __m128 const *root_box)
{
	s_havok_tree_walk_state copy;
	__m128 *box = (__m128 *)root_box;
	unsigned char const *commands = (unsigned char const *)root;
	__m128 other[2];
	long first_offset;
	long second_offset;
	long reached_offset;
	long value;
	for (;;)
	{
		long const op = *commands;
		switch (op)
		{
		// Visit both branches with the whole box.
		case 0x13: case 0x14: case 0x15: case 0x16: case 0x17: case 0x18: case 0x19:
		case 0x1a: case 0x1b: case 0x1c:
		{
			value = commands[3];
			other[0] = box[0];
			other[1] = box[1];
			commands += 4;
			havok_tree_collect_touching_sphere(position, commands, other);
			commands += value;
			continue;
		}
		// Split along one axis with explicit child bounds and a one-byte second offset.
		case _havok_tree_command_split_x:
		case _havok_tree_command_split_y:
		case _havok_tree_command_split_z:
		{
			other[0] = box[0];
			other[1] = box[1];
			long const low = commands[2];
			box[1].m128_f32[op - _havok_tree_command_split_x] = (float)((commands[1] << position->shift) + position->corner[op - _havok_tree_command_split_x]) * scale;
			other[0].m128_f32[op - _havok_tree_command_split_x] = (float)((low << position->shift) + position->corner[op - _havok_tree_command_split_x]) * scale;
			first_offset = 0;
			commands += 4;
			second_offset = commands[-1];
			goto split;
		}
		// Split along one axis with a one-step overlap at the current shift and a one-byte second offset.
		case _havok_tree_command_single_split_x:
		case _havok_tree_command_single_split_y:
		case _havok_tree_command_single_split_z:
		{
			other[0] = box[0];
			other[1] = box[1];
			long low = commands[1];
			long &below = low;
			long high = below + 1;
			long &kept = high;
			value = (kept << position->shift) + position->corner[op - _havok_tree_command_single_split_x];
			below = (below << position->shift) + position->corner[op - _havok_tree_command_single_split_x];
			other[0].m128_f32[op - _havok_tree_command_single_split_x] = (float)below * scale;
			box[1].m128_f32[op - _havok_tree_command_single_split_x] = (float)value * scale;
			first_offset = 0;
			commands += 3;
			second_offset = commands[-1];
			goto split;
		}
		// Split along one axis with explicit child bounds and two-byte branch offsets.
		case _havok_tree_command_wide_split_x:
		case _havok_tree_command_wide_split_y:
		case _havok_tree_command_wide_split_z:
		{
			other[0] = box[0];
			other[1] = box[1];
			long const low = commands[2];
			box[1].m128_f32[op - _havok_tree_command_wide_split_x] = (float)((commands[1] << position->shift) + position->corner[op - _havok_tree_command_wide_split_x]) * scale;
			other[0].m128_f32[op - _havok_tree_command_wide_split_x] = (float)((low << position->shift) + position->corner[op - _havok_tree_command_wide_split_x]) * scale;
			first_offset = HAVOK_VOLUME_TREE_READ_TWO_BYTES(commands + 3);
			second_offset = HAVOK_VOLUME_TREE_READ_TWO_BYTES(commands + 5);
			commands += 7;
		}
		split:
		// Bounds that follow a split narrow the box of a side: first box, then other.
		for (long bound = commands[first_offset]; bound >= _havok_tree_command_bounds_x && bound <= _havok_tree_command_wide_bounds_z; bound = commands[first_offset])
		{
			unsigned char const *bound_command = commands + first_offset;
			if (bound >= _havok_tree_command_wide_bounds_x)
			{
				long high = bound_command[1];
				long &kept = high;
				kept <<= 8;
				long const lower_bound = ((bound_command[2] + kept) << 8) + bound_command[3];
				box[0].m128_f32[bound - _havok_tree_command_wide_bounds_x] = (float)lower_bound * scale;
				long const top = HAVOK_VOLUME_TREE_READ_THREE_BYTES(bound_command + 4);
				box[1].m128_f32[bound - _havok_tree_command_wide_bounds_x] = (float)top * scale;
				first_offset += 7;
			}
			else
			{
				box[0].m128_f32[bound - _havok_tree_command_bounds_x] = (float)((bound_command[1] << position->shift) + position->corner[bound - _havok_tree_command_bounds_x]) * scale;
				box[1].m128_f32[bound - _havok_tree_command_bounds_x] = (float)((bound_command[2] << position->shift) + position->corner[bound - _havok_tree_command_bounds_x]) * scale;
				first_offset += 3;
			}
		}
		for (long bound = commands[second_offset]; bound >= _havok_tree_command_bounds_x && bound <= _havok_tree_command_wide_bounds_z; bound = commands[second_offset])
		{
			unsigned char const *bound_command = commands + second_offset;
			if (bound >= _havok_tree_command_wide_bounds_x)
			{
				other[0].m128_f32[bound - _havok_tree_command_wide_bounds_x] = (float)HAVOK_VOLUME_TREE_READ_THREE_BYTES(bound_command + 1) * scale;
				other[1].m128_f32[bound - _havok_tree_command_wide_bounds_x] = (float)HAVOK_VOLUME_TREE_READ_THREE_BYTES(bound_command + 4) * scale;
				second_offset += 7;
			}
			else
			{
				other[0].m128_f32[bound - _havok_tree_command_bounds_x] = (float)((bound_command[1] << position->shift) + position->corner[bound - _havok_tree_command_bounds_x]) * scale;
				other[1].m128_f32[bound - _havok_tree_command_bounds_x] = (float)((bound_command[2] << position->shift) + position->corner[bound - _havok_tree_command_bounds_x]) * scale;
				second_offset += 3;
			}
		}
		// Test both child boxes and recurse only when both need further walking.
		{
			unsigned char const *second = commands + second_offset;
			int const second_state = test.test_box(other, position, second);
			commands += first_offset;
			int const first_state = test.test_box(box, position, commands);
			if (second_state != _havok_tree_box_test_continue)
			{
				if (first_state != _havok_tree_box_test_continue)
				{
					return;
				}
			}
			else if (first_state != _havok_tree_box_test_continue)
			{
				box[0] = other[0];
				box[1] = other[1];
				commands = second;
			}
			else
			{
				havok_tree_collect_touching_sphere(position, second, other);
			}
		}
		continue;
		// Narrow one axis directly and test the box once consecutive bound commands finish.
		case _havok_tree_command_wide_bounds_x:
		case _havok_tree_command_wide_bounds_y:
		case _havok_tree_command_wide_bounds_z:
		{
			long high = commands[1];
			long &kept = high;
			kept <<= 8;
			long const lower_bound = ((commands[2] + kept) << 8) + commands[3];
			box[0].m128_f32[op - _havok_tree_command_wide_bounds_x] = (float)lower_bound * scale;
			box[1].m128_f32[op - _havok_tree_command_wide_bounds_x] = (float)havok_tree_read_three_bytes(commands + 4) * scale;
			commands += 7;
			goto bounds;
		}
		case _havok_tree_command_bounds_x:
		case _havok_tree_command_bounds_y:
		case _havok_tree_command_bounds_z:
			box[0].m128_f32[op - _havok_tree_command_bounds_x] = (float)((commands[1] << position->shift) + position->corner[op - _havok_tree_command_bounds_x]) * scale;
			box[1].m128_f32[op - _havok_tree_command_bounds_x] = (float)((commands[2] << position->shift) + position->corner[op - _havok_tree_command_bounds_x]) * scale;
			commands += 3;
		bounds:
		{
			unsigned char const next = *commands;
			if (next >= _havok_tree_command_bounds_x && next <= _havok_tree_command_wide_bounds_z)
			{
				continue;
			}
			if (test.test_box(box, position, commands) != _havok_tree_box_test_continue)
			{
				return;
			}
			continue;
		}
		// Skip ahead over an encoded byte distance.
		case _havok_tree_command_skip_distance_one_byte:
			commands += commands[1] + 2;
			continue;
		case _havok_tree_command_skip_distance_two_bytes:
			commands += HAVOK_VOLUME_TREE_READ_TWO_BYTES(commands + 1) + 3;
			continue;
		case _havok_tree_command_skip_distance_three_bytes:
			commands += HAVOK_VOLUME_TREE_READ_THREE_BYTES(commands + 1) + 4;
			continue;
		// Move the local origin and lower the coordinate shift.
		case _havok_tree_command_rescale_1:
		case _havok_tree_command_rescale_2:
		case _havok_tree_command_rescale_3:
		case _havok_tree_command_rescale_4:
			copy.corner[0] = (commands[1] << position->shift) + position->corner[0];
			copy.corner[1] = (commands[2] << position->shift) + position->corner[1];
			copy.corner[2] = (commands[3] << position->shift) + position->corner[2];
			copy.shift = position->shift - op;
			copy.values[0] = position->values[0];
			copy.offset = position->offset;
			position = &copy;
			commands += 4;
			continue;
		// Adjust or replace the base leaf offset.
		case _havok_tree_command_add_offset_one_byte:
		{
			long const delta = commands[1];
			havok_tree_walk_state_make_copy(position, copy)->offset += delta;
			commands += 2;
			continue;
		}
		case _havok_tree_command_add_offset_two_bytes:
		{
			long const delta = HAVOK_VOLUME_TREE_READ_TWO_BYTES(commands + 1);
			havok_tree_walk_state_make_copy(position, copy)->offset += delta;
			commands += 3;
			continue;
		}
		case _havok_tree_command_set_offset_four_bytes:
		{
			long const start = HAVOK_VOLUME_TREE_READ_FOUR_BYTES(commands + 1);
			havok_tree_walk_state_make_copy(position, copy)->offset = start;
			commands += 5;
			continue;
		}
		// These commands name one of four slots, but the state has only the first. As in the original, the
		// others are written past it, into the corner of the copy.
		case k_havok_tree_set_value_one_byte_base:
		case 0x61:
		case 0x62:
		case 0x63:
		{
			long const read = commands[1];
			commands += 2;
			copy.values[op - k_havok_tree_set_value_one_byte_base] = read;
			goto record_value;
		}
		case k_havok_tree_set_value_two_bytes_base:
		case 0x65:
		case 0x66:
		case 0x67:
			copy.values[op - k_havok_tree_set_value_two_bytes_base] = HAVOK_VOLUME_TREE_READ_TWO_BYTES(commands + 1);
			commands += 3;
			goto record_value;
		case k_havok_tree_set_value_four_bytes_base:
		case 0x69:
		case 0x6a:
		case 0x6b:
			copy.values[op - k_havok_tree_set_value_four_bytes_base] = HAVOK_VOLUME_TREE_READ_FOUR_BYTES(commands + 1);
			commands += 5;
		record_value:
			// Before the first copy, slots 1 to 3 leave slot zero unset and the copy overwrites the corner, as in the original.
			value = copy.values[0];
			havok_tree_walk_state_make_copy(position, copy)->values[0] = value;
			continue;
		// The game reports an unknown command and then stops by writing to address 0.
		default:
			g_havok_output_streams->slot_1()->havok_text_stream_write_formatted("unknown command %i\n", op);
			((c_havok_text_stream_flush_view *)g_havok_output_streams->slot_1())->havok_text_stream_flush_target();
			*(long *)0 = 0;
			return;
		// Stop at an empty branch, or decode a leaf offset and record it.
		case _havok_tree_command_end:
			return;
		case _havok_tree_command_leaf_one_byte:
			reached_offset = commands[1];
			goto reached;
		case _havok_tree_command_leaf_two_bytes:
			reached_offset = HAVOK_VOLUME_TREE_READ_TWO_BYTES(commands + 1);
			goto reached;
		case _havok_tree_command_leaf_three_bytes:
			reached_offset = HAVOK_VOLUME_TREE_READ_THREE_BYTES(commands + 1);
			goto reached;
		case _havok_tree_command_leaf_four_bytes:
			reached_offset = HAVOK_VOLUME_TREE_READ_FOUR_BYTES(commands + 1);
			goto reached;
		case k_havok_tree_inline_leaf_base: case 0x31: case 0x32: case 0x33: case 0x34: case 0x35: case 0x36: case 0x37:
		case 0x38: case 0x39: case 0x3a: case 0x3b: case 0x3c: case 0x3d: case 0x3e: case 0x3f:
		case 0x40: case 0x41: case 0x42: case 0x43: case 0x44: case 0x45: case 0x46: case 0x47:
		case 0x48: case 0x49: case 0x4a: case 0x4b: case 0x4c: case 0x4d: case 0x4e: case 0x4f:
			reached_offset = op - k_havok_tree_inline_leaf_base;
			goto reached;
		}

	}

reached:
	leaf_indices->append(position->offset + reached_offset);
}
