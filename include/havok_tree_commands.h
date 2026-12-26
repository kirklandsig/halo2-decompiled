/* Havok's search trees store splits, jumps, key changes and leaves in a byte stream. The surface tree of a level and
   the renderer's geometry tree share the commands. In the geometry tree a key is the offset of a leaf.
   A diagonal split projects the cell onto two or three axes. */

#ifndef HAVOK_TREE_COMMANDS_H
#define HAVOK_TREE_COMMANDS_H

#define k_havok_grid_cell_span 0xff
#define k_havok_grid_third_cell_span 0x55
#define k_havok_grid_two_thirds_cell_span 0xaa

enum
{
	k_havok_grid_axis_count = 3,
	_havok_grid_axis_none = 999,
	k_havok_leaf_shape_buffer_size = 0x100
};

enum e_havok_tree_command
{
	_havok_tree_command_stop = 0x00,
	_havok_tree_command_rescale_1 = 0x01,
	_havok_tree_command_rescale_2 = 0x02,
	_havok_tree_command_rescale_3 = 0x03,
	_havok_tree_command_rescale_4 = 0x04,
	_havok_tree_command_jump_8 = 0x05,
	_havok_tree_command_jump_16 = 0x06,
	_havok_tree_command_jump_24 = 0x07,
	_havok_tree_command_add_key_base_8 = 0x09,
	_havok_tree_command_add_key_base_16 = 0x0a,
	_havok_tree_command_set_key_base_32 = 0x0b,
	_havok_tree_command_split_x = 0x10,
	_havok_tree_command_split_y = 0x11,
	_havok_tree_command_split_z = 0x12,
	_havok_tree_command_split_y_plus_z = 0x13,
	_havok_tree_command_split_y_minus_z = 0x14,
	_havok_tree_command_split_x_plus_z = 0x15,
	_havok_tree_command_split_x_minus_z = 0x16,
	_havok_tree_command_split_x_plus_y = 0x17,
	_havok_tree_command_split_x_minus_y = 0x18,
	_havok_tree_command_split_x_plus_y_plus_z = 0x19,
	_havok_tree_command_split_x_plus_y_minus_z = 0x1a,
	_havok_tree_command_split_x_minus_y_plus_z = 0x1b,
	_havok_tree_command_split_x_minus_y_minus_z = 0x1c,
	_havok_tree_command_split_x_plane = 0x20,
	_havok_tree_command_split_y_plane = 0x21,
	_havok_tree_command_split_z_plane = 0x22,
	_havok_tree_command_split_x_16 = 0x23,
	_havok_tree_command_split_y_16 = 0x24,
	_havok_tree_command_split_z_16 = 0x25,
	_havok_tree_command_clip_x_8 = 0x26,
	_havok_tree_command_clip_y_8 = 0x27,
	_havok_tree_command_clip_z_8 = 0x28,
	_havok_tree_command_clip_x_24 = 0x29,
	_havok_tree_command_clip_y_24 = 0x2a,
	_havok_tree_command_clip_z_24 = 0x2b,
	_havok_tree_command_leaf_0 = 0x30,
	_havok_tree_command_leaf_1 = 0x31,
	_havok_tree_command_leaf_2 = 0x32,
	_havok_tree_command_leaf_3 = 0x33,
	_havok_tree_command_leaf_4 = 0x34,
	_havok_tree_command_leaf_5 = 0x35,
	_havok_tree_command_leaf_6 = 0x36,
	_havok_tree_command_leaf_7 = 0x37,
	_havok_tree_command_leaf_8 = 0x38,
	_havok_tree_command_leaf_9 = 0x39,
	_havok_tree_command_leaf_10 = 0x3a,
	_havok_tree_command_leaf_11 = 0x3b,
	_havok_tree_command_leaf_12 = 0x3c,
	_havok_tree_command_leaf_13 = 0x3d,
	_havok_tree_command_leaf_14 = 0x3e,
	_havok_tree_command_leaf_15 = 0x3f,
	_havok_tree_command_leaf_16 = 0x40,
	_havok_tree_command_leaf_17 = 0x41,
	_havok_tree_command_leaf_18 = 0x42,
	_havok_tree_command_leaf_19 = 0x43,
	_havok_tree_command_leaf_20 = 0x44,
	_havok_tree_command_leaf_21 = 0x45,
	_havok_tree_command_leaf_22 = 0x46,
	_havok_tree_command_leaf_23 = 0x47,
	_havok_tree_command_leaf_24 = 0x48,
	_havok_tree_command_leaf_25 = 0x49,
	_havok_tree_command_leaf_26 = 0x4a,
	_havok_tree_command_leaf_27 = 0x4b,
	_havok_tree_command_leaf_28 = 0x4c,
	_havok_tree_command_leaf_29 = 0x4d,
	_havok_tree_command_leaf_30 = 0x4e,
	_havok_tree_command_leaf_31 = 0x4f,
	_havok_tree_command_leaf_byte = 0x50,
	_havok_tree_command_leaf_word = 0x51,
	_havok_tree_command_leaf_tribyte = 0x52,
	_havok_tree_command_leaf_dword = 0x53,
	_havok_tree_command_set_value_8_slot_0 = 0x60,
	_havok_tree_command_set_value_8_slot_1 = 0x61,
	_havok_tree_command_set_value_8_slot_2 = 0x62,
	_havok_tree_command_set_value_8_slot_3 = 0x63,
	_havok_tree_command_set_value_16_slot_0 = 0x64,
	_havok_tree_command_set_value_16_slot_1 = 0x65,
	_havok_tree_command_set_value_16_slot_2 = 0x66,
	_havok_tree_command_set_value_16_slot_3 = 0x67,
	_havok_tree_command_set_value_32_slot_0 = 0x68,
	_havok_tree_command_set_value_32_slot_1 = 0x69,
	_havok_tree_command_set_value_32_slot_2 = 0x6a,
	_havok_tree_command_set_value_32_slot_3 = 0x6b
};

#endif
