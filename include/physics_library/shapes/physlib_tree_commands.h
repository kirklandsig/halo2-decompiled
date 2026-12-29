/* The physics library's search trees store splits, jumps, key changes and leaves in a byte stream. The surface tree of
   a level and the renderer's geometry tree share the commands. A leaf's key identifies a child shape in the surface
   tree or gives the leaf's index in the geometry tree. The geometry tree walks call the key base offset.
   A diagonal split tests a sum or difference of two or three coordinates against its limits. */

#ifndef PHYSLIB_TREE_COMMANDS_H
#define PHYSLIB_TREE_COMMANDS_H

#include "port_differences.h"

/* A cell spans 255 steps along an axis. Each split limit fits in one byte. To recover the limit,
   multiply the byte by the number of coordinates in the split. Subtract 255 for each coordinate
   that the split subtracts. For example, the limit for y - z is twice the byte minus 255. */
#define k_physlib_grid_cell_span 0xff
#define k_physlib_grid_third_cell_span 0x55
#define k_physlib_grid_two_thirds_cell_span 0xaa

enum
{
	k_physlib_grid_axis_count = 3,
	_physlib_grid_axis_none = 999, /* A diagonal split follows no single axis. */
	k_physlib_leaf_shape_buffer_size = 0x100 /* Bytes for a child shape that a collection builds on request. */
};

/* A command is one byte, followed by its operands. An operand of several bytes starts with its high byte.
   A distance counts bytes from the end of the operands. The number that ends a name means something else
   in each group. */
enum e_physlib_tree_command
{
	_physlib_tree_command_stop = 0x00,

	/* Move to a smaller cell. Three bytes give its corner along x, y and z in steps of the current cell.
	   The number gives the bits of grid precision gained. */
	_physlib_tree_command_rescale_1 = 0x01,
	_physlib_tree_command_rescale_2 = 0x02,
	_physlib_tree_command_rescale_3 = 0x03,
	_physlib_tree_command_rescale_4 = 0x04,

	/* Skip commands. The distance has this many bits. */
	_physlib_tree_command_jump_8 = 0x05,
	_physlib_tree_command_jump_16 = 0x06,
	_physlib_tree_command_jump_24 = 0x07,

	/* Change the key base, to which each leaf below adds its offset. The operand has this many bits. */
	_physlib_tree_command_add_key_base_8 = 0x09,
	_physlib_tree_command_add_key_base_16 = 0x0a,
	_physlib_tree_command_set_key_base_32 = 0x0b,

	/* Split the cell in two. Two byte limits tell where the first child ends and where the second begins.
	   A byte after them gives the distance from the first child to the second. */
	_physlib_tree_command_split_x = 0x10,
	_physlib_tree_command_split_y = 0x11,
	_physlib_tree_command_split_z = 0x12,
	_physlib_tree_command_split_y_plus_z = 0x13,
	_physlib_tree_command_split_y_minus_z = 0x14,
	_physlib_tree_command_split_x_plus_z = 0x15,
	_physlib_tree_command_split_x_minus_z = 0x16,
	_physlib_tree_command_split_x_plus_y = 0x17,
	_physlib_tree_command_split_x_minus_y = 0x18,
	_physlib_tree_command_split_x_plus_y_plus_z = 0x19,
	_physlib_tree_command_split_x_plus_y_minus_z = 0x1a,
	_physlib_tree_command_split_x_minus_y_plus_z = 0x1b,
	_physlib_tree_command_split_x_minus_y_minus_z = 0x1c,

	/* Store one limit for both children. The second child starts at this limit.
	   The first child ends one grid step farther along the axis.
	   A byte after the limit gives the distance from the first child to the second. */
	_physlib_tree_command_split_x_plane = 0x20,
	_physlib_tree_command_split_y_plane = 0x21,
	_physlib_tree_command_split_z_plane = 0x22,

	/* Two limits, then a 16-bit distance to each child. */
	_physlib_tree_command_split_x_16 = 0x23,
	_physlib_tree_command_split_y_16 = 0x24,
	_physlib_tree_command_split_z_16 = 0x25,

	/* Leave the branch if the query misses a slab along this axis. The low limit comes first, then the high limit.
	   Limits of 8 bits count from the corner of the cell, limits of 24 bits from the corner of the tree. */
	_physlib_tree_command_clip_x_8 = 0x26,
	_physlib_tree_command_clip_y_8 = 0x27,
	_physlib_tree_command_clip_z_8 = 0x28,
	_physlib_tree_command_clip_x_24 = 0x29,
	_physlib_tree_command_clip_y_24 = 0x2a,
	_physlib_tree_command_clip_z_24 = 0x2b,

	/* Reach a leaf. The command itself holds an offset up to 31. A larger one follows in one to four bytes. */
	_physlib_tree_command_leaf_0 = 0x30,
	_physlib_tree_command_leaf_1 = 0x31,
	_physlib_tree_command_leaf_2 = 0x32,
	_physlib_tree_command_leaf_3 = 0x33,
	_physlib_tree_command_leaf_4 = 0x34,
	_physlib_tree_command_leaf_5 = 0x35,
	_physlib_tree_command_leaf_6 = 0x36,
	_physlib_tree_command_leaf_7 = 0x37,
	_physlib_tree_command_leaf_8 = 0x38,
	_physlib_tree_command_leaf_9 = 0x39,
	_physlib_tree_command_leaf_10 = 0x3a,
	_physlib_tree_command_leaf_11 = 0x3b,
	_physlib_tree_command_leaf_12 = 0x3c,
	_physlib_tree_command_leaf_13 = 0x3d,
	_physlib_tree_command_leaf_14 = 0x3e,
	_physlib_tree_command_leaf_15 = 0x3f,
	_physlib_tree_command_leaf_16 = 0x40,
	_physlib_tree_command_leaf_17 = 0x41,
	_physlib_tree_command_leaf_18 = 0x42,
	_physlib_tree_command_leaf_19 = 0x43,
	_physlib_tree_command_leaf_20 = 0x44,
	_physlib_tree_command_leaf_21 = 0x45,
	_physlib_tree_command_leaf_22 = 0x46,
	_physlib_tree_command_leaf_23 = 0x47,
	_physlib_tree_command_leaf_24 = 0x48,
	_physlib_tree_command_leaf_25 = 0x49,
	_physlib_tree_command_leaf_26 = 0x4a,
	_physlib_tree_command_leaf_27 = 0x4b,
	_physlib_tree_command_leaf_28 = 0x4c,
	_physlib_tree_command_leaf_29 = 0x4d,
	_physlib_tree_command_leaf_30 = 0x4e,
	_physlib_tree_command_leaf_31 = 0x4f,
	_physlib_tree_command_leaf_byte = 0x50,
	_physlib_tree_command_leaf_word = 0x51,
	_physlib_tree_command_leaf_tribyte = 0x52,
	_physlib_tree_command_leaf_dword = 0x53,

	/* Store a value of 8, 16 or 32 bits in one of four slots that the walk carries down the branch. */
	_physlib_tree_command_set_value_8_slot_0 = 0x60,
	_physlib_tree_command_set_value_8_slot_1 = 0x61,
	_physlib_tree_command_set_value_8_slot_2 = 0x62,
	_physlib_tree_command_set_value_8_slot_3 = 0x63,
	_physlib_tree_command_set_value_16_slot_0 = 0x64,
	_physlib_tree_command_set_value_16_slot_1 = 0x65,
	_physlib_tree_command_set_value_16_slot_2 = 0x66,
	_physlib_tree_command_set_value_16_slot_3 = 0x67,
	_physlib_tree_command_set_value_32_slot_0 = 0x68,
	_physlib_tree_command_set_value_32_slot_1 = 0x69,
	_physlib_tree_command_set_value_32_slot_2 = 0x6a,
	_physlib_tree_command_set_value_32_slot_3 = 0x6b
};

/* The slots for those values in the state of a walk. The console has room for the first alone, so a command that names
   another writes past it. */
#define PHYSLIB_TREE_VALUE_SLOTS PORT_OR_CONSOLE(4, 1)

#endif
