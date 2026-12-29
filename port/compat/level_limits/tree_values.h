/* check_walk tests that commands which set values leave the two leaf keys unchanged. */

#include "tree_value_commands.h"

enum { MAX_TREE_COORDINATE = (1 << 24) - 1 };

static unsigned char const other_values[] = {
	_physlib_tree_command_set_value_8_slot_1, 0xff,
	_physlib_tree_command_set_value_8_slot_2, 0xff,
	_physlib_tree_command_set_value_8_slot_3, 0xff,
	_physlib_tree_command_set_value_16_slot_1, 0xff, 0xff,
	_physlib_tree_command_set_value_16_slot_2, 0xff, 0xff,
	_physlib_tree_command_set_value_16_slot_3, 0xff, 0xff,
	_physlib_tree_command_set_value_32_slot_1, 0xff, 0xff, 0xff, 0xff,
	_physlib_tree_command_set_value_32_slot_2, 0xff, 0xff, 0xff, 0xff,
	_physlib_tree_command_set_value_32_slot_3, 0xff, 0xff, 0xff, 0xff
};

static __declspec(align(16)) unsigned char tree[TREE_HEADER_SIZE + 96];

/* Builds a tree with two leaves, 2 and 3. The value commands stand at its start and again before leaf 3.
   The tree splits along X, and both branches span the cell. The jump to the second branch skips the one-byte
   command for leaf 2. */
static void tree_make(unsigned char const *values, long size)
{
	static unsigned char const split[] = {
		_physlib_tree_command_split_x, k_physlib_grid_cell_span, 0, 1, _physlib_tree_command_leaf_2
	};
	unsigned char *next = begin_test_tree(tree, sizeof(tree));

	memcpy(next, values, size);
	next += size;
	memcpy(next, split, sizeof(split));
	next += sizeof(split);
	memcpy(next, values, size);
	next[size] = _physlib_tree_command_leaf_3;
}

/* The leaves that a walk finds. */
static long leaves[8], leaf_count;

/* Records keys in visit order until the array fills. */
static void record_leaf(long key)
{
	if (leaf_count < (long)NUMBEROF(leaves))
		leaves[leaf_count++] = key;
}

/* Returns true if the walk visits exactly the two expected leaves, in order. */
static bool finds_leaves(void (*walk)(void), unsigned char const *values, long size)
{
	leaf_count = 0;
	tree_make(values, size);
	walk();
	return leaf_count == 2 && leaves[0] == TREE_KEY_BASE + 2 && leaves[1] == TREE_KEY_BASE + 3;
}

/* Checks that the walk finds the same two leaves with and without commands that set values.
   room is the number of values the walk's record holds. Check it separately because a write past the record
   can leave the results unchanged. It overwrites whatever the compiler puts after the record. */
static void check_walk(void (*walk)(void), long room)
{
	limit_check(finds_leaves(walk, first_value, 0), "the walk finds what is in the tree");
	limit_check(finds_leaves(walk, first_value, sizeof(first_value)),
		"the walk finds both leaves after commands that set the first value");
	limit_check(room == VALUE_SLOTS, "it has room for each value that a command can name");
	limit_check(finds_leaves(walk, other_values, sizeof(other_values)),
		"the walk finds both leaves after commands that set the other values");
}

/* how many values a record has */
#define ROOM_OF(record) ((long)NUMBEROF(((record *)0)->values))
