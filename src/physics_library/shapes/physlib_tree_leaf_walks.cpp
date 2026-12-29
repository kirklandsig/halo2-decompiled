// @flags /O2 /GL-
// Two walks find the first and the last leaf of a branch in a visibility tree. The renderer searches this tree for
// the pieces of a geometry that a view may touch. Each leaf stands for one piece and has an index.
// A query that encloses the whole branch records the two indices as an inclusive range.
// Start with physlib_tree_append_last_leaf. physlib_tree_append_first_leaf follows the other side
// of each split.
// A command can also store a value in one of four slots that a walk carries down the branch. These two walks
// keep the values but take no result from them.
// The console declares only slot zero in s_physlib_tree_position. The PC version has all four slots.
// Both walks write a value into the local copy before asking for a writable position.
// On the first such request, copying the incoming position can overwrite that value.
// The walks save and restore only slot zero. Once the position points to the copy,
// later writes to the other slots also stay in the copy on PC.

#include <xmmintrin.h>
#include "physlib_tree_visibility.h"
#include "physlib_tree_commands.h"
#include "physlib_output_streams.h"

// Returns a writable copy of the walk's position.
// On the first write, it copies the position and redirects the pointer to the copy.
// Later writes reuse that copy, so the caller's original position stays unchanged.
__forceinline s_physlib_tree_position *physlib_tree_get_writable_position(s_physlib_tree_position const *&position, s_physlib_tree_position &copy)
{
	if (position != &copy)
	{
		copy = *position;
		position = &copy;
	}
	return &copy;
}

// Each command starts with a one-byte opcode. A jump counts from the end of its operands.
// A short split stores one or two limits and a jump to the second branch. The first follows
// the command directly. A wide split has two limits and a two-byte jump for each branch.
// A name that ends in bytes gives the length of a whole command. The two names that end in jump
// give the positions of the jumps within a wide split. A final + 2, + 3, + 4 or + 5 in an assignment
// to commands adds the length of the command, including the opcode. In a short split, p[3] holds
// the jump after two limits and p[2] holds the jump after one.
enum
{
	k_physlib_split_bytes = 4,
	k_physlib_plane_split_bytes = 3,
	k_physlib_wide_split_bytes = 7,
	k_physlib_wide_split_first_jump = 3,
	k_physlib_wide_split_last_jump = 5,
	k_physlib_clip_8_bytes = 3,
	k_physlib_clip_24_bytes = 7,
	k_physlib_rescale_bytes = 4
};

// The command stream stores multibyte operands in big-endian order.
#define PHYSLIB_LEAF_READ_TWO_BYTES(p) (((p)[0] << 8) + (p)[1])
#define PHYSLIB_LEAF_READ_THREE_BYTES(p) (((((p)[0] << 8) + (p)[1]) << 8) + (p)[2])
#define PHYSLIB_LEAF_READ_FOUR_BYTES(p) (((((((p)[0] << 8) + (p)[1]) << 8) + (p)[2]) << 8) + (p)[3])

// Appends the index of the branch's last leaf to the list if the walk reaches a leaf.
// The walk follows the last branch at each split. The index is the leaf's own offset plus the base in position,
// which commands on the way can change.
// A stop command ends the walk without adding anything to the list.
// @retail 0x2ff210
void c_physlib_tree_node_collector::physlib_tree_append_last_leaf(s_physlib_tree_position const *position, unsigned char const *commands)
{
	s_physlib_tree_position copy;
	long offset;
	long slot_zero_value;
	for (;;)
	{
		unsigned char const *p = commands;
		long const opcode = *p;
		switch (opcode)
		{
		case _physlib_tree_command_split_x: case _physlib_tree_command_split_y: case _physlib_tree_command_split_z:
		case _physlib_tree_command_split_y_plus_z: case _physlib_tree_command_split_y_minus_z: case _physlib_tree_command_split_x_plus_z:
		case _physlib_tree_command_split_x_minus_z: case _physlib_tree_command_split_x_plus_y: case _physlib_tree_command_split_x_minus_y:
		case _physlib_tree_command_split_x_plus_y_plus_z: case _physlib_tree_command_split_x_plus_y_minus_z: case _physlib_tree_command_split_x_minus_y_plus_z:
		case _physlib_tree_command_split_x_minus_y_minus_z:
			commands = p + p[3] + k_physlib_split_bytes;
			continue;
		case _physlib_tree_command_split_x_plane:
		case _physlib_tree_command_split_y_plane:
		case _physlib_tree_command_split_z_plane:
			commands = p + p[2] + k_physlib_plane_split_bytes;
			continue;
		// The second 16-bit offset leads to the last branch.
		case _physlib_tree_command_split_x_16:
		case _physlib_tree_command_split_y_16:
		case _physlib_tree_command_split_z_16:
			commands = p + PHYSLIB_LEAF_READ_TWO_BYTES(p + k_physlib_wide_split_last_jump) + k_physlib_wide_split_bytes;
			continue;
		// The walk skips bounds because it never tests for overlap.
		case _physlib_tree_command_clip_x_8:
		case _physlib_tree_command_clip_y_8:
		case _physlib_tree_command_clip_z_8:
			commands = p + k_physlib_clip_8_bytes;
			continue;
		case _physlib_tree_command_clip_x_24:
		case _physlib_tree_command_clip_y_24:
		case _physlib_tree_command_clip_z_24:
			commands = p + k_physlib_clip_24_bytes;
			continue;
		case _physlib_tree_command_jump_8:
			commands = p + p[1] + 2;
			continue;
		case _physlib_tree_command_jump_16:
			commands = p + PHYSLIB_LEAF_READ_TWO_BYTES(p + 1) + 3;
			continue;
		case _physlib_tree_command_jump_24:
			commands = p + PHYSLIB_LEAF_READ_THREE_BYTES(p + 1) + 4;
			continue;
		case _physlib_tree_command_rescale_1:
		case _physlib_tree_command_rescale_2:
		case _physlib_tree_command_rescale_3:
		case _physlib_tree_command_rescale_4:
			commands = p + k_physlib_rescale_bytes;
			continue;
		// Each branch carries its own base, to which its leaves add their offsets.
		case _physlib_tree_command_add_key_base_8:
		{
			long const delta = p[1];
			physlib_tree_get_writable_position(position, copy)->offset += delta;
			commands = p + 2;
			continue;
		}
		case _physlib_tree_command_add_key_base_16:
		{
			long const delta = PHYSLIB_LEAF_READ_TWO_BYTES(p + 1);
			physlib_tree_get_writable_position(position, copy)->offset += delta;
			commands = p + 3;
			continue;
		}
		case _physlib_tree_command_set_key_base_32:
		{
			long const start = PHYSLIB_LEAF_READ_FOUR_BYTES(p + 1);
			physlib_tree_get_writable_position(position, copy)->offset = start;
			commands = p + 5;
			continue;
		}
		// The command selects one of four slots. On the console, slots 1 through 3
		// fall beyond the single declared entry, as in the original.
		// The code after the switch saves and restores only slot zero.
		case _physlib_tree_command_set_value_8_slot_0:
		case _physlib_tree_command_set_value_8_slot_1:
		case _physlib_tree_command_set_value_8_slot_2:
		case _physlib_tree_command_set_value_8_slot_3:
			commands = p + 2;
			copy.values[opcode - _physlib_tree_command_set_value_8_slot_0] = commands[-1];
			break;
		case _physlib_tree_command_set_value_16_slot_0:
		case _physlib_tree_command_set_value_16_slot_1:
		case _physlib_tree_command_set_value_16_slot_2:
		case _physlib_tree_command_set_value_16_slot_3:
			copy.values[opcode - _physlib_tree_command_set_value_16_slot_0] = PHYSLIB_LEAF_READ_TWO_BYTES(p + 1);
			commands = p + 3;
			break;
		case _physlib_tree_command_set_value_32_slot_0:
		case _physlib_tree_command_set_value_32_slot_1:
		case _physlib_tree_command_set_value_32_slot_2:
		case _physlib_tree_command_set_value_32_slot_3:
			copy.values[opcode - _physlib_tree_command_set_value_32_slot_0] = PHYSLIB_LEAF_READ_FOUR_BYTES(p + 1);
			commands = p + 5;
			break;
		default:
			// An unknown opcode stops the game with a null write after flushing the error.
			g_physlib_output_streams->first_stream()->physlib_text_stream_write_formatted("unknown command %i\n",
				opcode);
			((c_physlib_text_stream_flush_view *)g_physlib_output_streams->first_stream())->physlib_text_stream_flush_target();
			*(long *)0 = 0;
			return;
		case _physlib_tree_command_stop:
			return;
		case _physlib_tree_command_leaf_byte:
			offset = p[1];
			goto found;
		case _physlib_tree_command_leaf_word:
			offset = PHYSLIB_LEAF_READ_TWO_BYTES(p + 1);
			goto found;
		case _physlib_tree_command_leaf_tribyte:
			offset = PHYSLIB_LEAF_READ_THREE_BYTES(p + 1);
			goto found;
		case _physlib_tree_command_leaf_dword:
		{
			long &sum = offset;
			sum = PHYSLIB_LEAF_READ_TWO_BYTES(p + 1) << 16;
			sum += PHYSLIB_LEAF_READ_TWO_BYTES(p + 3);
			goto found;
		}
		// Leaf offsets below 32 fit in the opcode.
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
			offset = opcode - _physlib_tree_command_leaf_0;
			goto found;
		}
		slot_zero_value = copy.values[0];
		physlib_tree_get_writable_position(position, copy)->values[0] = slot_zero_value;
	}
found:
	indices->append(position->offset + offset);
}

// Appends the index of the branch's first leaf to the list if the walk reaches a leaf.
// The walk follows the first branch at each split. The index is the leaf's own offset plus the base in position,
// which commands on the way can change.
// A stop command ends the walk without adding anything to the list.
// The code differs from physlib_tree_append_last_leaf only in the split commands, the first three
// groups of cases. Every other command does the same in both walks.
// @retail 0x2ff570
void c_physlib_tree_node_collector::physlib_tree_append_first_leaf(s_physlib_tree_position const *position, unsigned char const *commands)
{
	s_physlib_tree_position copy;
	long offset;
	long slot_zero_value;
	for (;;)
	{
		unsigned char const *p = commands;
		long const opcode = *p;
		switch (opcode)
		{
		case _physlib_tree_command_split_x: case _physlib_tree_command_split_y: case _physlib_tree_command_split_z:
		case _physlib_tree_command_split_y_plus_z: case _physlib_tree_command_split_y_minus_z: case _physlib_tree_command_split_x_plus_z:
		case _physlib_tree_command_split_x_minus_z: case _physlib_tree_command_split_x_plus_y: case _physlib_tree_command_split_x_minus_y:
		case _physlib_tree_command_split_x_plus_y_plus_z: case _physlib_tree_command_split_x_plus_y_minus_z: case _physlib_tree_command_split_x_minus_y_plus_z:
		case _physlib_tree_command_split_x_minus_y_minus_z:
			commands = p + k_physlib_split_bytes;
			continue;
		case _physlib_tree_command_split_x_plane:
		case _physlib_tree_command_split_y_plane:
		case _physlib_tree_command_split_z_plane:
			commands = p + k_physlib_plane_split_bytes;
			continue;
		// The first 16-bit offset leads to the first branch.
		case _physlib_tree_command_split_x_16:
		case _physlib_tree_command_split_y_16:
		case _physlib_tree_command_split_z_16:
			commands = p + PHYSLIB_LEAF_READ_TWO_BYTES(p + k_physlib_wide_split_first_jump) +
				k_physlib_wide_split_bytes;
			continue;
		// The walk skips bounds because it never tests for overlap.
		case _physlib_tree_command_clip_x_8:
		case _physlib_tree_command_clip_y_8:
		case _physlib_tree_command_clip_z_8:
			commands = p + k_physlib_clip_8_bytes;
			continue;
		case _physlib_tree_command_clip_x_24:
		case _physlib_tree_command_clip_y_24:
		case _physlib_tree_command_clip_z_24:
			commands = p + k_physlib_clip_24_bytes;
			continue;
		case _physlib_tree_command_jump_8:
			commands = p + p[1] + 2;
			continue;
		case _physlib_tree_command_jump_16:
			commands = p + PHYSLIB_LEAF_READ_TWO_BYTES(p + 1) + 3;
			continue;
		case _physlib_tree_command_jump_24:
			commands = p + PHYSLIB_LEAF_READ_THREE_BYTES(p + 1) + 4;
			continue;
		case _physlib_tree_command_rescale_1:
		case _physlib_tree_command_rescale_2:
		case _physlib_tree_command_rescale_3:
		case _physlib_tree_command_rescale_4:
			commands = p + k_physlib_rescale_bytes;
			continue;
		// Each branch carries its own base, to which its leaves add their offsets.
		case _physlib_tree_command_add_key_base_8:
		{
			long const delta = p[1];
			physlib_tree_get_writable_position(position, copy)->offset += delta;
			commands = p + 2;
			continue;
		}
		case _physlib_tree_command_add_key_base_16:
		{
			long const delta = PHYSLIB_LEAF_READ_TWO_BYTES(p + 1);
			physlib_tree_get_writable_position(position, copy)->offset += delta;
			commands = p + 3;
			continue;
		}
		case _physlib_tree_command_set_key_base_32:
		{
			long const start = PHYSLIB_LEAF_READ_FOUR_BYTES(p + 1);
			physlib_tree_get_writable_position(position, copy)->offset = start;
			commands = p + 5;
			continue;
		}
		// The command selects one of four slots. On the console, slots 1 through 3
		// fall beyond the single declared entry, as in the original.
		// The code after the switch saves and restores only slot zero.
		case _physlib_tree_command_set_value_8_slot_0:
		case _physlib_tree_command_set_value_8_slot_1:
		case _physlib_tree_command_set_value_8_slot_2:
		case _physlib_tree_command_set_value_8_slot_3:
			commands = p + 2;
			copy.values[opcode - _physlib_tree_command_set_value_8_slot_0] = commands[-1];
			break;
		case _physlib_tree_command_set_value_16_slot_0:
		case _physlib_tree_command_set_value_16_slot_1:
		case _physlib_tree_command_set_value_16_slot_2:
		case _physlib_tree_command_set_value_16_slot_3:
			copy.values[opcode - _physlib_tree_command_set_value_16_slot_0] = PHYSLIB_LEAF_READ_TWO_BYTES(p + 1);
			commands = p + 3;
			break;
		case _physlib_tree_command_set_value_32_slot_0:
		case _physlib_tree_command_set_value_32_slot_1:
		case _physlib_tree_command_set_value_32_slot_2:
		case _physlib_tree_command_set_value_32_slot_3:
			copy.values[opcode - _physlib_tree_command_set_value_32_slot_0] = PHYSLIB_LEAF_READ_FOUR_BYTES(p + 1);
			commands = p + 5;
			break;
		default:
			// An unknown opcode stops the game with a null write after flushing the error.
			g_physlib_output_streams->first_stream()->physlib_text_stream_write_formatted("unknown command %i\n",
				opcode);
			((c_physlib_text_stream_flush_view *)g_physlib_output_streams->first_stream())->physlib_text_stream_flush_target();
			*(long *)0 = 0;
			return;
		case _physlib_tree_command_stop:
			return;
		case _physlib_tree_command_leaf_byte:
			offset = p[1];
			goto found;
		case _physlib_tree_command_leaf_word:
			offset = PHYSLIB_LEAF_READ_TWO_BYTES(p + 1);
			goto found;
		case _physlib_tree_command_leaf_tribyte:
			offset = PHYSLIB_LEAF_READ_THREE_BYTES(p + 1);
			goto found;
		case _physlib_tree_command_leaf_dword:
		{
			long &sum = offset;
			sum = PHYSLIB_LEAF_READ_TWO_BYTES(p + 1) << 16;
			sum += PHYSLIB_LEAF_READ_TWO_BYTES(p + 3);
			goto found;
		}
		// Leaf offsets below 32 fit in the opcode.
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
			offset = opcode - _physlib_tree_command_leaf_0;
			goto found;
		}
		slot_zero_value = copy.values[0];
		physlib_tree_get_writable_position(position, copy)->values[0] = slot_zero_value;
	}
found:
	indices->append(position->offset + offset);
}
