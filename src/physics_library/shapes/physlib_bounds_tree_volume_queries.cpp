// @flags /O2 /GL-
// The physics library walks the geometry visibility tree to find parts or subparts that may intersect
// a sphere or a volume bounded by planes. physlib_tree_visibility.cpp prepares both queries.
// The two walks are physlib_tree_collect_within_planes and physlib_tree_collect_touching_sphere. They read the
// same byte commands with fixed-point coordinates and differ in test_box, which rejects a branch, takes it whole
// or lets the walk go on into it. A walk records branches taken whole as pairs of first and last leaf indices and
// lists leaves reached individually in a separate array.
// A leaf identifies a piece of geometry. A split gives two branches to search. A clip narrows one box.
#include <xmmintrin.h>
#include "sphere_box_contact.h"
#include "physlib_tree_visibility.h"
#include "physlib_text_stream.h"
#include "physlib_output_streams.h"
#include "physlib_query_transform.h"
#include "physlib_tree_commands.h"
#include "physlib_matrix_compare.h"

enum e_physlib_tree_box_test
{
	_physlib_tree_box_test_outside = 0,
	_physlib_tree_box_test_inside = 1,
	_physlib_tree_box_test_continue = 2
};

enum
{
	k_physlib_all_four_planes_mask = 0xf
};

// The state of a walk at one place in the tree. The walks call it position. It holds the base leaf offset, the
// values of the set_value commands, and the corner and shift that place coordinate bytes on the tree's grid.
// physlib_tree_visibility.cpp initializes the root. Each branch makes a local copy when it first
// changes the base leaf index or a value. A rescale builds the local state with a new corner and shift.
// It carries over the base leaf index and only the first value slot.
// The first fields match s_physlib_tree_position, the part the leaf collectors read.
// A leaf's index is offset plus the leaf's own offset from its command.
// The walk shifts each byte coordinate left by shift and adds it to the corresponding corner coordinate.
struct s_physlib_tree_walk_state
{
	long offset;
	long values[PHYSLIB_TREE_VALUE_SLOTS];
	long corner[3];
	long shift;
};

// Gives a position that may be changed. The caller's own is left alone: the first change copies it.
__forceinline s_physlib_tree_walk_state *physlib_tree_walk_state_make_copy(s_physlib_tree_walk_state *&position, s_physlib_tree_walk_state &copy)
{
	if (position != &copy)
	{
		copy = *position;
		position = &copy;
	}
	return &copy;
}

// a big-endian number of two, three or four bytes
#define PHYSLIB_VOLUME_TREE_READ_TWO_BYTES(p) (((p)[0] << 8) + (p)[1])
#define PHYSLIB_VOLUME_TREE_READ_THREE_BYTES(p) (((((p)[0] << 8) + (p)[1]) << 8) + (p)[2])
#define PHYSLIB_VOLUME_TREE_READ_FOUR_BYTES(p) (((((((p)[0] << 8) + (p)[1]) << 8) + (p)[2]) << 8) + (p)[3])

// Reads three bytes as an unsigned number in big-endian order, just like PHYSLIB_VOLUME_TREE_READ_THREE_BYTES.
// Written this way to match the original's code.
__forceinline long physlib_tree_read_three_bytes(unsigned char const *p)
{
	long const high = p[0];
	long const middle = p[1];
	long const low = p[2];
	return (high << 16) + (middle << 8) + low;
}

static __declspec(align(16)) const unsigned long g_physlib_vector_absolute_value_mask[4] = {
	k_physlib_float_magnitude_mask, k_physlib_float_magnitude_mask,
	k_physlib_float_magnitude_mask, k_physlib_float_magnitude_mask
};

// The commands a walk reads, named here without the _physlib_tree_command_ prefix of physlib_tree_commands.h. The sizes
// of splits and clips include the command byte.
// stop ends a branch. rescale_1 to rescale_4 move the corner and lower the shift by the command value.
// jump_8, jump_16 and jump_24 skip bytes. add_key_base_8 and add_key_base_16 add to the base leaf index and
// set_key_base_32 replaces it.
// split_x, split_y and split_z split a box along one axis, and so do their _plane and _16 forms. The ten diagonal
// splits, split_y_plus_z to split_x_minus_y_minus_z, visit both branches with the whole box.
// Branch offsets count bytes from the end of the split command. The plain and the diagonal splits take
// four bytes: the command, two limits and the offset to the second branch.
// The _plane splits take three bytes. One byte gives the second branch's lower limit.
// The first branch's upper limit is one step higher at the current shift.
// The last byte gives the distance from the first branch to the second. It is commands[3]
// in a four-byte split and commands[2] in a three-byte split. After the advance it is commands[-1].
// In both formats the first branch follows the command. The _16 splits take seven bytes.
// Two limits precede the two-byte branch offsets at byte positions 3 and 5, counting from zero.
// Both clip formats store the lower bound before the upper. The _8 clips take three bytes: the command and two
// one-byte bounds relative to the current corner and shift. The _24 clips take seven bytes: the command and two
// absolute three-byte bounds in tree units.
// leaf_0 to leaf_31 hold the leaf offset in the command. leaf_byte to leaf_dword read it from the following bytes.
// The set_value commands select one of four value slots and read one, two or four bytes. The console's walk state
// has storage for slot zero only.
// The split and clip commands update coordinates through references to the decoded bytes.
// The steps stay separate to match the original code.

// Puts the sum of x, y and z in the first lane. Here and in the plane test, k_physlib_splat_x, k_physlib_splat_y and
// k_physlib_splat_z each repeat that component in all four lanes.
inline __m128 physlib_vector_add_components(__m128 const &v)
{
	return _mm_add_ss(_mm_shuffle_ps(v, v, k_physlib_splat_z), _mm_add_ss(_mm_shuffle_ps(v, v, k_physlib_splat_y), v));
}

// four planes, each vector holding one term of all four
struct s_physlib_four_planes
{
	__m128 x;
	__m128 y;
	__m128 z;
	__m128 d;
};

// The test of a box against a set of planes, for the walk below.
// Each group holds four planes with doubled signed distances at the tree origin. The magnitudes
// array holds the absolute value of each normal component. For an enclosed node, held records
// the first and last leaf.
// No code reads the spaces between the fields, here and in the three records below.
struct s_physlib_plane_set_test
{
	c_physlib_tree_node_collector held;
	char space_after_held[0xc];
	long group_count;
	char space_after_group_count[0xc];
	s_physlib_four_planes groups[k_physlib_maximum_plane_groups];
	s_physlib_four_planes magnitudes[k_physlib_maximum_plane_groups];

	// Classifies the box as outside the planes, wholly inside or still needing a closer test.
	// For a box wholly inside, records the first and last leaf of the branch.
	// Negative plane values lie inside. The sum of the corners gives twice the box center.
	// For each plane, distance - reach and distance + reach are twice the minimum and maximum
	// values over the box. A clear sign bit in any minimum rejects the box. All maximum sign
	// bits must be set to accept the whole branch.
	__forceinline int test_box(s_physlib_bounds const *box, s_physlib_tree_walk_state const *position, unsigned char const *commands)
	{
		int inside = k_physlib_all_four_planes_mask;
		s_physlib_four_planes const *group = groups;
		s_physlib_four_planes const *magnitude = magnitudes;
		__m128 const doubled_center = _mm_add_ps(box->lower, box->upper);
		__m128 const extent = _mm_sub_ps(box->upper, box->lower);
		long remaining = group_count - 1;
		if (remaining >= 0)
		{
			__m128 const extent_z = _mm_shuffle_ps(extent, extent, k_physlib_splat_z);
			__m128 const extent_y = _mm_shuffle_ps(extent, extent, k_physlib_splat_y);
			__m128 const extent_x = _mm_shuffle_ps(extent, extent, k_physlib_splat_x);
			__m128 const doubled_center_z = _mm_shuffle_ps(doubled_center, doubled_center, k_physlib_splat_z);
			__m128 const doubled_center_y = _mm_shuffle_ps(doubled_center, doubled_center, k_physlib_splat_y);
			__m128 const doubled_center_x = _mm_shuffle_ps(doubled_center, doubled_center, k_physlib_splat_x);
			for (; remaining >= 0; remaining--)
			{
				__m128 const reach = _mm_add_ps(
					_mm_add_ps(_mm_mul_ps(magnitude->x, extent_x), _mm_mul_ps(magnitude->y, extent_y)),
					_mm_add_ps(_mm_mul_ps(magnitude->z, extent_z), magnitude->d));
				__m128 const distance = _mm_add_ps(
					_mm_add_ps(_mm_mul_ps(group->x, doubled_center_x), _mm_mul_ps(group->y, doubled_center_y)),
					_mm_add_ps(_mm_mul_ps(group->z, doubled_center_z), group->d));
				if (_mm_movemask_ps(_mm_sub_ps(distance, reach)) != k_physlib_all_four_planes_mask)
				{
					return _physlib_tree_box_test_outside;
				}
				inside &= _mm_movemask_ps(_mm_add_ps(distance, reach));
				group++;
				magnitude++;
			}
		}
		if (inside == k_physlib_all_four_planes_mask)
		{
			held.physlib_tree_append_first_leaf((s_physlib_tree_position const *)position, commands);
			held.physlib_tree_append_last_leaf((s_physlib_tree_position const *)position, commands);
			return _physlib_tree_box_test_inside;
		}
		return _physlib_tree_box_test_continue;
	}
};

// The walk that collects what a set of planes encloses or cuts. leaf_indices takes the leaves the walk arrives at,
// which may lie only partly inside. scale is the size of one tree unit.
class c_physlib_tree_plane_query
{
public:
	s_physlib_tree_leaf_indices *leaf_indices;
	char space_after_leaf_indices[0xc];
	float scale;
	char space_after_scale[0xc];
	s_physlib_plane_set_test test;

	void physlib_tree_collect_within_planes(s_physlib_tree_walk_state *position, void const *root, s_physlib_bounds const *root_box);
};

// Walks the tree from the command at root and collects leaves whose branches the planes do not rule out.
// The caller passes a writable root box despite the const parameter. The walk narrows it in place.
// @retail 0x2dc220
void c_physlib_tree_plane_query::physlib_tree_collect_within_planes(s_physlib_tree_walk_state *position, void const *root, s_physlib_bounds const *root_box)
{
	s_physlib_tree_walk_state copy;
	s_physlib_bounds *box = (s_physlib_bounds *)root_box;
	unsigned char const *commands = (unsigned char const *)root;
	s_physlib_bounds other;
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
		case _physlib_tree_command_split_y_plus_z: case _physlib_tree_command_split_y_minus_z: case _physlib_tree_command_split_x_plus_z:
		case _physlib_tree_command_split_x_minus_z: case _physlib_tree_command_split_x_plus_y: case _physlib_tree_command_split_x_minus_y:
		case _physlib_tree_command_split_x_plus_y_plus_z: case _physlib_tree_command_split_x_plus_y_minus_z: case _physlib_tree_command_split_x_minus_y_plus_z:
		case _physlib_tree_command_split_x_minus_y_minus_z:
		{
			long const skip = commands[3];
			other.lower = box->lower;
			other.upper = box->upper;
			commands += 4;
			physlib_tree_collect_within_planes(position, commands, &other);
			commands += skip;
			continue;
		}
		// Split along one axis with explicit child bounds and a one-byte second offset.
		case _physlib_tree_command_split_x:
		case _physlib_tree_command_split_y:
		case _physlib_tree_command_split_z:
		{
			other.lower = box->lower;
			other.upper = box->upper;
			long const low = commands[2];
			box->upper.m128_f32[op - _physlib_tree_command_split_x] = (float)((commands[1] << position->shift) + position->corner[op - _physlib_tree_command_split_x]) * scale;
			other.lower.m128_f32[op - _physlib_tree_command_split_x] = (float)((low << position->shift) + position->corner[op - _physlib_tree_command_split_x]) * scale;
			first_offset = 0;
			commands += 4;
			second_offset = commands[-1];
			goto split;
		}
		// Split along one axis with a one-step overlap at the current shift and a one-byte second offset.
		case _physlib_tree_command_split_x_plane:
		case _physlib_tree_command_split_y_plane:
		case _physlib_tree_command_split_z_plane:
		{
			other.lower = box->lower;
			other.upper = box->upper;
			long const low = commands[1];
			long high = low + 1;
			long &upper_coordinate = high;
			upper_coordinate = (upper_coordinate << position->shift) + position->corner[op - _physlib_tree_command_split_x_plane];
			other.lower.m128_f32[op - _physlib_tree_command_split_x_plane] = (float)((low << position->shift) + position->corner[op - _physlib_tree_command_split_x_plane]) * scale;
			box->upper.m128_f32[op - _physlib_tree_command_split_x_plane] = (float)upper_coordinate * scale;
			first_offset = 0;
			second_offset = commands[2];
			commands += 3;
			goto split;
		}
		// Split along one axis with explicit child bounds and two-byte branch offsets.
		case _physlib_tree_command_split_x_16:
		case _physlib_tree_command_split_y_16:
		case _physlib_tree_command_split_z_16:
		{
			other.lower = box->lower;
			other.upper = box->upper;
			long const low = commands[2];
			box->upper.m128_f32[op - _physlib_tree_command_split_x_16] = (float)((commands[1] << position->shift) + position->corner[op - _physlib_tree_command_split_x_16]) * scale;
			other.lower.m128_f32[op - _physlib_tree_command_split_x_16] = (float)((low << position->shift) + position->corner[op - _physlib_tree_command_split_x_16]) * scale;
			first_offset = PHYSLIB_VOLUME_TREE_READ_TWO_BYTES(commands + 3);
			second_offset = PHYSLIB_VOLUME_TREE_READ_TWO_BYTES(commands + 5);
			commands += 7;
		}
		split:
		// Clip commands at the start of a branch narrow that branch's box before the test. box belongs to the first
		// branch and other to the second.
		for (long bound = commands[first_offset]; bound >= _physlib_tree_command_clip_x_8 && bound <= _physlib_tree_command_clip_z_24; bound = commands[first_offset])
		{
			unsigned char const *bound_command = commands + first_offset;
			if (bound >= _physlib_tree_command_clip_x_24)
			{
				long high = bound_command[1];
				long &high_bytes = high;
				high_bytes <<= 8;
				long const lower_bound = ((bound_command[2] + high_bytes) << 8) + bound_command[3];
				box->lower.m128_f32[bound - _physlib_tree_command_clip_x_24] = (float)lower_bound * scale;
				box->upper.m128_f32[bound - _physlib_tree_command_clip_x_24] = (float)PHYSLIB_VOLUME_TREE_READ_THREE_BYTES(bound_command + 4) * scale;
				first_offset += 7;
			}
			else
			{
				box->lower.m128_f32[bound - _physlib_tree_command_clip_x_8] = (float)((bound_command[1] << position->shift) + position->corner[bound - _physlib_tree_command_clip_x_8]) * scale;
				box->upper.m128_f32[bound - _physlib_tree_command_clip_x_8] = (float)((bound_command[2] << position->shift) + position->corner[bound - _physlib_tree_command_clip_x_8]) * scale;
				first_offset += 3;
			}
		}
		for (long bound = commands[second_offset]; bound >= _physlib_tree_command_clip_x_8 && bound <= _physlib_tree_command_clip_z_24; bound = commands[second_offset])
		{
			unsigned char const *bound_command = commands + second_offset;
			if (bound >= _physlib_tree_command_clip_x_24)
			{
				other.lower.m128_f32[bound - _physlib_tree_command_clip_x_24] = (float)PHYSLIB_VOLUME_TREE_READ_THREE_BYTES(bound_command + 1) * scale;
				// Written this way to match the original's code.
				long low_byte;
				long &low = low_byte;
				long high_bytes = bound_command[4];
				long &upper = high_bytes;
				upper <<= 8;
				upper += bound_command[5];
				upper <<= 8;
				low = bound_command[6];
				other.upper.m128_f32[bound - _physlib_tree_command_clip_x_24] = (float)(upper + low) * scale;
				second_offset += 7;
			}
			else
			{
				other.lower.m128_f32[bound - _physlib_tree_command_clip_x_8] = (float)((bound_command[1] << position->shift) + position->corner[bound - _physlib_tree_command_clip_x_8]) * scale;
				other.upper.m128_f32[bound - _physlib_tree_command_clip_x_8] = (float)((bound_command[2] << position->shift) + position->corner[bound - _physlib_tree_command_clip_x_8]) * scale;
				second_offset += 3;
			}
		}
		// Test both child boxes and recurse only when both need further walking.
		{
			unsigned char const *second = commands + second_offset;
			int const second_state = test.test_box(&other, position, second);
			unsigned char const *first = commands + first_offset;
			int const first_state = test.test_box(box, position, first);
			if (second_state != _physlib_tree_box_test_continue)
			{
				if (first_state != _physlib_tree_box_test_continue)
				{
					return;
				}
				commands = first;
			}
			else if (first_state != _physlib_tree_box_test_continue)
			{
				box->lower = other.lower;
				box->upper = other.upper;
				commands = second;
			}
			else
			{
				physlib_tree_collect_within_planes(position, second, &other);
				commands = first;
			}
		}
		continue;
		// Narrow one axis directly and test the box once consecutive bound commands finish.
		case _physlib_tree_command_clip_x_24:
		case _physlib_tree_command_clip_y_24:
		case _physlib_tree_command_clip_z_24:
			box->lower.m128_f32[op - _physlib_tree_command_clip_x_24] = (float)PHYSLIB_VOLUME_TREE_READ_THREE_BYTES(commands + 1) * scale;
			box->upper.m128_f32[op - _physlib_tree_command_clip_x_24] = (float)PHYSLIB_VOLUME_TREE_READ_THREE_BYTES(commands + 4) * scale;
			commands += 7;
			goto bounds;
		case _physlib_tree_command_clip_x_8:
		case _physlib_tree_command_clip_y_8:
		case _physlib_tree_command_clip_z_8:
			box->lower.m128_f32[op - _physlib_tree_command_clip_x_8] = (float)((commands[1] << position->shift) + position->corner[op - _physlib_tree_command_clip_x_8]) * scale;
			box->upper.m128_f32[op - _physlib_tree_command_clip_x_8] = (float)((commands[2] << position->shift) + position->corner[op - _physlib_tree_command_clip_x_8]) * scale;
			commands += 3;
		bounds:
		{
			unsigned char const next = *commands;
			if (next >= _physlib_tree_command_clip_x_8 && next <= _physlib_tree_command_clip_z_24)
			{
				continue;
			}
			if (test.test_box(box, position, commands) != _physlib_tree_box_test_continue)
			{
				return;
			}
			continue;
		}
		// Skip ahead over an encoded byte distance.
		case _physlib_tree_command_jump_8:
			commands += commands[1] + 2;
			continue;
		case _physlib_tree_command_jump_16:
			commands += PHYSLIB_VOLUME_TREE_READ_TWO_BYTES(commands + 1) + 3;
			continue;
		case _physlib_tree_command_jump_24:
			commands += PHYSLIB_VOLUME_TREE_READ_THREE_BYTES(commands + 1) + 4;
			continue;
		// Move the local origin and lower the coordinate shift.
		case _physlib_tree_command_rescale_1:
		case _physlib_tree_command_rescale_2:
		case _physlib_tree_command_rescale_3:
		case _physlib_tree_command_rescale_4:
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
		case _physlib_tree_command_add_key_base_8:
		{
			long const delta = commands[1];
			physlib_tree_walk_state_make_copy(position, copy)->offset += delta;
			commands += 2;
			continue;
		}
		case _physlib_tree_command_add_key_base_16:
		{
			long const delta = PHYSLIB_VOLUME_TREE_READ_TWO_BYTES(commands + 1);
			physlib_tree_walk_state_make_copy(position, copy)->offset += delta;
			commands += 3;
			continue;
		}
		case _physlib_tree_command_set_key_base_32:
		{
			long const start = PHYSLIB_VOLUME_TREE_READ_FOUR_BYTES(commands + 1);
			physlib_tree_walk_state_make_copy(position, copy)->offset = start;
			commands += 5;
			continue;
		}
		// These commands name one of four slots, but the console's state has only the first. There the others
		// are written past it, into the corner of the copy. In the PC version all four have room.
		case _physlib_tree_command_set_value_8_slot_0:
		case _physlib_tree_command_set_value_8_slot_1:
		case _physlib_tree_command_set_value_8_slot_2:
		case _physlib_tree_command_set_value_8_slot_3:
		{
			long const read = commands[1];
			commands += 2;
			copy.values[op - _physlib_tree_command_set_value_8_slot_0] = read;
			goto record_value;
		}
		case _physlib_tree_command_set_value_16_slot_0:
		case _physlib_tree_command_set_value_16_slot_1:
		case _physlib_tree_command_set_value_16_slot_2:
		case _physlib_tree_command_set_value_16_slot_3:
			copy.values[op - _physlib_tree_command_set_value_16_slot_0] =
				PHYSLIB_VOLUME_TREE_READ_TWO_BYTES(commands + 1);
			commands += 3;
			goto record_value;
		case _physlib_tree_command_set_value_32_slot_0:
		case _physlib_tree_command_set_value_32_slot_1:
		case _physlib_tree_command_set_value_32_slot_2:
		case _physlib_tree_command_set_value_32_slot_3:
			copy.values[op - _physlib_tree_command_set_value_32_slot_0] =
				PHYSLIB_VOLUME_TREE_READ_FOUR_BYTES(commands + 1);
			commands += 5;
		record_value:
			// Before the first copy, slots 1 to 3 leave slot zero unset, as in the original. The copy then
			// overwrites what they wrote.
			slot_zero_value = copy.values[0];
			physlib_tree_walk_state_make_copy(position, copy)->values[0] = slot_zero_value;
			continue;
		// The game reports an unknown command and then stops by writing to address 0.
		default:
			g_physlib_output_streams->first_stream()->physlib_text_stream_write_formatted("unknown command %i\n", op);
			((c_physlib_text_stream_flush_view *)g_physlib_output_streams->first_stream())->physlib_text_stream_flush_target();
			*(long *)0 = 0;
			return;
		// Stop at an empty branch, or decode a leaf offset and record it.
		case _physlib_tree_command_stop:
			return;
		case _physlib_tree_command_leaf_byte:
			reached_offset = commands[1];
			goto reached;
		case _physlib_tree_command_leaf_word:
			reached_offset = PHYSLIB_VOLUME_TREE_READ_TWO_BYTES(commands + 1);
			goto reached;
		case _physlib_tree_command_leaf_tribyte:
			reached_offset = PHYSLIB_VOLUME_TREE_READ_THREE_BYTES(commands + 1);
			goto reached;
		case _physlib_tree_command_leaf_dword:
			reached_offset = PHYSLIB_VOLUME_TREE_READ_FOUR_BYTES(commands + 1);
			goto reached;
		case _physlib_tree_command_leaf_0: case _physlib_tree_command_leaf_1: case _physlib_tree_command_leaf_2:
		case _physlib_tree_command_leaf_3: case _physlib_tree_command_leaf_4: case _physlib_tree_command_leaf_5:
		case _physlib_tree_command_leaf_6: case _physlib_tree_command_leaf_7: case _physlib_tree_command_leaf_8:
		case _physlib_tree_command_leaf_9: case _physlib_tree_command_leaf_10: case _physlib_tree_command_leaf_11:
		case _physlib_tree_command_leaf_12: case _physlib_tree_command_leaf_13: case _physlib_tree_command_leaf_14:
		case _physlib_tree_command_leaf_15: case _physlib_tree_command_leaf_16: case _physlib_tree_command_leaf_17:
		case _physlib_tree_command_leaf_18: case _physlib_tree_command_leaf_19: case _physlib_tree_command_leaf_20:
		case _physlib_tree_command_leaf_21: case _physlib_tree_command_leaf_22: case _physlib_tree_command_leaf_23:
		case _physlib_tree_command_leaf_24: case _physlib_tree_command_leaf_25: case _physlib_tree_command_leaf_26:
		case _physlib_tree_command_leaf_27: case _physlib_tree_command_leaf_28: case _physlib_tree_command_leaf_29:
		case _physlib_tree_command_leaf_30: case _physlib_tree_command_leaf_31:
			reached_offset = op - _physlib_tree_command_leaf_0;
			goto reached;
		}

	}

reached:
	leaf_indices->append(position->offset + reached_offset);
}

// The sphere a walk tests against: its doubled center, relative to the tree's origin, with its diameter as
// the fourth term. held takes the first and the last leaf of each node that lies wholly inside.
struct s_physlib_sphere_box_test
{
	c_physlib_tree_node_collector held;
	char space_after_held[0xc];
	__m128 sphere;

	// Returns outside if the nearest point is outside the sphere and inside if the farthest corner is strictly
	// inside. Otherwise the walk continues, including when the box just touches the sphere.
	__forceinline int test_box(s_physlib_bounds const *box, s_physlib_tree_walk_state const *position, unsigned char const *commands)
	{
		__m128 const extent = _mm_sub_ps(box->upper, box->lower);
		float const diameter = sphere.m128_f32[3];
		float const diameter_squared = diameter * diameter;
		// Work at twice the usual scale so the box center needs no division by two.
		__m128 const distance = _mm_and_ps(_mm_sub_ps(_mm_add_ps(box->lower, box->upper), sphere),
			*(__m128 const *)g_physlib_vector_absolute_value_mask);
		__m128 const outside = _mm_sub_ps(_mm_min_ps(distance, extent), distance);
		float nearest_squared;
		_mm_store_ss(&nearest_squared, physlib_vector_add_components(_mm_mul_ps(outside, outside)));
		if (nearest_squared > diameter_squared)
		{
			return _physlib_tree_box_test_outside;
		}
		__m128 const far_corner = _mm_add_ps(distance, extent);
		float farthest_squared;
		_mm_store_ss(&farthest_squared, physlib_vector_add_components(_mm_mul_ps(far_corner, far_corner)));
		if (farthest_squared < diameter_squared)
		{
			held.physlib_tree_append_first_leaf((s_physlib_tree_position const *)position, commands);
			held.physlib_tree_append_last_leaf((s_physlib_tree_position const *)position, commands);
			return _physlib_tree_box_test_inside;
		}
		return _physlib_tree_box_test_continue;
	}
};

// The walk collects leaves the sphere may touch. leaf_indices receives leaves reached individually.
// The walk tests branch boxes and does not test the geometry of each leaf. scale is the size of one tree unit.
class c_physlib_tree_sphere_collector
{
public:
	s_physlib_tree_leaf_indices *leaf_indices;
	char space_after_leaf_indices[0xc];
	float scale;
	char space_after_scale[0xc];
	s_physlib_sphere_box_test test;

	void physlib_tree_collect_touching_sphere(s_physlib_tree_walk_state *position, void const *root, __m128 const *root_box);
};

// Walks the tree from the command at root and collects leaves the sphere may touch. root_box is
// the address of the caller's writable root_lower and root_upper vectors. The walk narrows them in place.
// @retail 0x2dce60
void c_physlib_tree_sphere_collector::physlib_tree_collect_touching_sphere(s_physlib_tree_walk_state *position, void const *root, __m128 const *root_box)
{
	s_physlib_tree_walk_state copy;
	s_physlib_bounds *box = (s_physlib_bounds *)root_box;
	unsigned char const *commands = (unsigned char const *)root;
	s_physlib_bounds other;
	long first_offset;
	long second_offset;
	long reached_offset;
	/* The bytes to skip, a split's upper bound and the value of slot 0 in turn. One local for all
	   three matches the original's code. */
	long value;
	for (;;)
	{
		long const op = *commands;
		switch (op)
		{
		// Visit both branches with the whole box.
		case _physlib_tree_command_split_y_plus_z: case _physlib_tree_command_split_y_minus_z: case _physlib_tree_command_split_x_plus_z:
		case _physlib_tree_command_split_x_minus_z: case _physlib_tree_command_split_x_plus_y: case _physlib_tree_command_split_x_minus_y:
		case _physlib_tree_command_split_x_plus_y_plus_z: case _physlib_tree_command_split_x_plus_y_minus_z: case _physlib_tree_command_split_x_minus_y_plus_z:
		case _physlib_tree_command_split_x_minus_y_minus_z:
		{
			value = commands[3];
			other.lower = box->lower;
			other.upper = box->upper;
			commands += 4;
			physlib_tree_collect_touching_sphere(position, commands, &other.lower);
			commands += value;
			continue;
		}
		// Split along one axis with explicit child bounds and a one-byte second offset.
		case _physlib_tree_command_split_x:
		case _physlib_tree_command_split_y:
		case _physlib_tree_command_split_z:
		{
			other.lower = box->lower;
			other.upper = box->upper;
			long const low = commands[2];
			box->upper.m128_f32[op - _physlib_tree_command_split_x] = (float)((commands[1] << position->shift) + position->corner[op - _physlib_tree_command_split_x]) * scale;
			other.lower.m128_f32[op - _physlib_tree_command_split_x] = (float)((low << position->shift) + position->corner[op - _physlib_tree_command_split_x]) * scale;
			first_offset = 0;
			commands += 4;
			second_offset = commands[-1];
			goto split;
		}
		// Split along one axis with a one-step overlap at the current shift and a one-byte second offset.
		case _physlib_tree_command_split_x_plane:
		case _physlib_tree_command_split_y_plane:
		case _physlib_tree_command_split_z_plane:
		{
			other.lower = box->lower;
			other.upper = box->upper;
			long low = commands[1];
			long &below = low;
			long high = below + 1;
			long &upper_coordinate = high;
			value = (upper_coordinate << position->shift) + position->corner[op - _physlib_tree_command_split_x_plane];
			below = (below << position->shift) + position->corner[op - _physlib_tree_command_split_x_plane];
			other.lower.m128_f32[op - _physlib_tree_command_split_x_plane] = (float)below * scale;
			box->upper.m128_f32[op - _physlib_tree_command_split_x_plane] = (float)value * scale;
			first_offset = 0;
			commands += 3;
			second_offset = commands[-1];
			goto split;
		}
		// Split along one axis with explicit child bounds and two-byte branch offsets.
		case _physlib_tree_command_split_x_16:
		case _physlib_tree_command_split_y_16:
		case _physlib_tree_command_split_z_16:
		{
			other.lower = box->lower;
			other.upper = box->upper;
			long const low = commands[2];
			box->upper.m128_f32[op - _physlib_tree_command_split_x_16] = (float)((commands[1] << position->shift) + position->corner[op - _physlib_tree_command_split_x_16]) * scale;
			other.lower.m128_f32[op - _physlib_tree_command_split_x_16] = (float)((low << position->shift) + position->corner[op - _physlib_tree_command_split_x_16]) * scale;
			first_offset = PHYSLIB_VOLUME_TREE_READ_TWO_BYTES(commands + 3);
			second_offset = PHYSLIB_VOLUME_TREE_READ_TWO_BYTES(commands + 5);
			commands += 7;
		}
		split:
		// Clip commands at the start of a branch narrow that branch's box before the test. box belongs to the first
		// branch and other to the second.
		for (long bound = commands[first_offset]; bound >= _physlib_tree_command_clip_x_8 && bound <= _physlib_tree_command_clip_z_24; bound = commands[first_offset])
		{
			unsigned char const *bound_command = commands + first_offset;
			if (bound >= _physlib_tree_command_clip_x_24)
			{
				long high = bound_command[1];
				long &high_bytes = high;
				high_bytes <<= 8;
				long const lower_bound = ((bound_command[2] + high_bytes) << 8) + bound_command[3];
				box->lower.m128_f32[bound - _physlib_tree_command_clip_x_24] = (float)lower_bound * scale;
				long const top = PHYSLIB_VOLUME_TREE_READ_THREE_BYTES(bound_command + 4);
				box->upper.m128_f32[bound - _physlib_tree_command_clip_x_24] = (float)top * scale;
				first_offset += 7;
			}
			else
			{
				box->lower.m128_f32[bound - _physlib_tree_command_clip_x_8] = (float)((bound_command[1] << position->shift) + position->corner[bound - _physlib_tree_command_clip_x_8]) * scale;
				box->upper.m128_f32[bound - _physlib_tree_command_clip_x_8] = (float)((bound_command[2] << position->shift) + position->corner[bound - _physlib_tree_command_clip_x_8]) * scale;
				first_offset += 3;
			}
		}
		for (long bound = commands[second_offset]; bound >= _physlib_tree_command_clip_x_8 && bound <= _physlib_tree_command_clip_z_24; bound = commands[second_offset])
		{
			unsigned char const *bound_command = commands + second_offset;
			if (bound >= _physlib_tree_command_clip_x_24)
			{
				other.lower.m128_f32[bound - _physlib_tree_command_clip_x_24] = (float)PHYSLIB_VOLUME_TREE_READ_THREE_BYTES(bound_command + 1) * scale;
				other.upper.m128_f32[bound - _physlib_tree_command_clip_x_24] = (float)PHYSLIB_VOLUME_TREE_READ_THREE_BYTES(bound_command + 4) * scale;
				second_offset += 7;
			}
			else
			{
				other.lower.m128_f32[bound - _physlib_tree_command_clip_x_8] = (float)((bound_command[1] << position->shift) + position->corner[bound - _physlib_tree_command_clip_x_8]) * scale;
				other.upper.m128_f32[bound - _physlib_tree_command_clip_x_8] = (float)((bound_command[2] << position->shift) + position->corner[bound - _physlib_tree_command_clip_x_8]) * scale;
				second_offset += 3;
			}
		}
		// Test both child boxes and recurse only when both need further walking.
		{
			unsigned char const *second = commands + second_offset;
			int const second_state = test.test_box(&other, position, second);
			commands += first_offset;
			int const first_state = test.test_box(box, position, commands);
			if (second_state != _physlib_tree_box_test_continue)
			{
				if (first_state != _physlib_tree_box_test_continue)
				{
					return;
				}
			}
			else if (first_state != _physlib_tree_box_test_continue)
			{
				box->lower = other.lower;
				box->upper = other.upper;
				commands = second;
			}
			else
			{
				physlib_tree_collect_touching_sphere(position, second, &other.lower);
			}
		}
		continue;
		// Narrow one axis directly and test the box once consecutive bound commands finish.
		case _physlib_tree_command_clip_x_24:
		case _physlib_tree_command_clip_y_24:
		case _physlib_tree_command_clip_z_24:
		{
			long high = commands[1];
			long &high_bytes = high;
			high_bytes <<= 8;
			long const lower_bound = ((commands[2] + high_bytes) << 8) + commands[3];
			box->lower.m128_f32[op - _physlib_tree_command_clip_x_24] = (float)lower_bound * scale;
			box->upper.m128_f32[op - _physlib_tree_command_clip_x_24] = (float)physlib_tree_read_three_bytes(commands + 4) * scale;
			commands += 7;
			goto bounds;
		}
		case _physlib_tree_command_clip_x_8:
		case _physlib_tree_command_clip_y_8:
		case _physlib_tree_command_clip_z_8:
			box->lower.m128_f32[op - _physlib_tree_command_clip_x_8] = (float)((commands[1] << position->shift) + position->corner[op - _physlib_tree_command_clip_x_8]) * scale;
			box->upper.m128_f32[op - _physlib_tree_command_clip_x_8] = (float)((commands[2] << position->shift) + position->corner[op - _physlib_tree_command_clip_x_8]) * scale;
			commands += 3;
		bounds:
		{
			unsigned char const next = *commands;
			if (next >= _physlib_tree_command_clip_x_8 && next <= _physlib_tree_command_clip_z_24)
			{
				continue;
			}
			if (test.test_box(box, position, commands) != _physlib_tree_box_test_continue)
			{
				return;
			}
			continue;
		}
		// Skip ahead over an encoded byte distance.
		case _physlib_tree_command_jump_8:
			commands += commands[1] + 2;
			continue;
		case _physlib_tree_command_jump_16:
			commands += PHYSLIB_VOLUME_TREE_READ_TWO_BYTES(commands + 1) + 3;
			continue;
		case _physlib_tree_command_jump_24:
			commands += PHYSLIB_VOLUME_TREE_READ_THREE_BYTES(commands + 1) + 4;
			continue;
		// Move the local origin and lower the coordinate shift.
		case _physlib_tree_command_rescale_1:
		case _physlib_tree_command_rescale_2:
		case _physlib_tree_command_rescale_3:
		case _physlib_tree_command_rescale_4:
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
		case _physlib_tree_command_add_key_base_8:
		{
			long const delta = commands[1];
			physlib_tree_walk_state_make_copy(position, copy)->offset += delta;
			commands += 2;
			continue;
		}
		case _physlib_tree_command_add_key_base_16:
		{
			long const delta = PHYSLIB_VOLUME_TREE_READ_TWO_BYTES(commands + 1);
			physlib_tree_walk_state_make_copy(position, copy)->offset += delta;
			commands += 3;
			continue;
		}
		case _physlib_tree_command_set_key_base_32:
		{
			long const start = PHYSLIB_VOLUME_TREE_READ_FOUR_BYTES(commands + 1);
			physlib_tree_walk_state_make_copy(position, copy)->offset = start;
			commands += 5;
			continue;
		}
		// These commands name one of four slots, but the console's state has only the first. There the others
		// are written past it, into the corner of the copy. In the PC version all four have room.
		case _physlib_tree_command_set_value_8_slot_0:
		case _physlib_tree_command_set_value_8_slot_1:
		case _physlib_tree_command_set_value_8_slot_2:
		case _physlib_tree_command_set_value_8_slot_3:
		{
			long const read = commands[1];
			commands += 2;
			copy.values[op - _physlib_tree_command_set_value_8_slot_0] = read;
			goto record_value;
		}
		case _physlib_tree_command_set_value_16_slot_0:
		case _physlib_tree_command_set_value_16_slot_1:
		case _physlib_tree_command_set_value_16_slot_2:
		case _physlib_tree_command_set_value_16_slot_3:
			copy.values[op - _physlib_tree_command_set_value_16_slot_0] =
				PHYSLIB_VOLUME_TREE_READ_TWO_BYTES(commands + 1);
			commands += 3;
			goto record_value;
		case _physlib_tree_command_set_value_32_slot_0:
		case _physlib_tree_command_set_value_32_slot_1:
		case _physlib_tree_command_set_value_32_slot_2:
		case _physlib_tree_command_set_value_32_slot_3:
			copy.values[op - _physlib_tree_command_set_value_32_slot_0] =
				PHYSLIB_VOLUME_TREE_READ_FOUR_BYTES(commands + 1);
			commands += 5;
		record_value:
			// Before the first copy, slots 1 to 3 leave slot zero unset, as in the original. The copy then
			// overwrites what they wrote.
			value = copy.values[0];
			physlib_tree_walk_state_make_copy(position, copy)->values[0] = value;
			continue;
		// The game reports an unknown command and then stops by writing to address 0.
		default:
			g_physlib_output_streams->first_stream()->physlib_text_stream_write_formatted("unknown command %i\n", op);
			((c_physlib_text_stream_flush_view *)g_physlib_output_streams->first_stream())->physlib_text_stream_flush_target();
			*(long *)0 = 0;
			return;
		// Stop at an empty branch, or decode a leaf offset and record it.
		case _physlib_tree_command_stop:
			return;
		case _physlib_tree_command_leaf_byte:
			reached_offset = commands[1];
			goto reached;
		case _physlib_tree_command_leaf_word:
			reached_offset = PHYSLIB_VOLUME_TREE_READ_TWO_BYTES(commands + 1);
			goto reached;
		case _physlib_tree_command_leaf_tribyte:
			reached_offset = PHYSLIB_VOLUME_TREE_READ_THREE_BYTES(commands + 1);
			goto reached;
		case _physlib_tree_command_leaf_dword:
			reached_offset = PHYSLIB_VOLUME_TREE_READ_FOUR_BYTES(commands + 1);
			goto reached;
		case _physlib_tree_command_leaf_0: case _physlib_tree_command_leaf_1: case _physlib_tree_command_leaf_2:
		case _physlib_tree_command_leaf_3: case _physlib_tree_command_leaf_4: case _physlib_tree_command_leaf_5:
		case _physlib_tree_command_leaf_6: case _physlib_tree_command_leaf_7: case _physlib_tree_command_leaf_8:
		case _physlib_tree_command_leaf_9: case _physlib_tree_command_leaf_10: case _physlib_tree_command_leaf_11:
		case _physlib_tree_command_leaf_12: case _physlib_tree_command_leaf_13: case _physlib_tree_command_leaf_14:
		case _physlib_tree_command_leaf_15: case _physlib_tree_command_leaf_16: case _physlib_tree_command_leaf_17:
		case _physlib_tree_command_leaf_18: case _physlib_tree_command_leaf_19: case _physlib_tree_command_leaf_20:
		case _physlib_tree_command_leaf_21: case _physlib_tree_command_leaf_22: case _physlib_tree_command_leaf_23:
		case _physlib_tree_command_leaf_24: case _physlib_tree_command_leaf_25: case _physlib_tree_command_leaf_26:
		case _physlib_tree_command_leaf_27: case _physlib_tree_command_leaf_28: case _physlib_tree_command_leaf_29:
		case _physlib_tree_command_leaf_30: case _physlib_tree_command_leaf_31:
			reached_offset = op - _physlib_tree_command_leaf_0;
			goto reached;
		}

	}

reached:
	leaf_indices->append(position->offset + reached_offset);
}
