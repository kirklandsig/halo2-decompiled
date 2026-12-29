/* Supplies the start of a made-up search tree, and the commands that set its first value, for the tree tests.
   A search tree is a stream of commands. A walk through it carries four values, in slots 0 to 3, down each branch.
   first_value writes slot 0 with each of the three command widths. */

#include "../../../include/physics_library/shapes/physlib_tree_commands.h"
#include "../network_limits/limits.h"

enum { TREE_HEADER_SIZE = 48, TREE_KEY_BASE = 10, VALUE_SLOTS = 4 };

static unsigned char const first_value[] = {
	_physlib_tree_command_set_value_8_slot_0, 1,
	_physlib_tree_command_set_value_16_slot_0, 1, 2,
	_physlib_tree_command_set_value_32_slot_0, 1, 2, 3, 4
};

/* Starts a tree at the origin with unit scale and returns the next free command byte.
   Each leaf adds its number to the key base to get the key the walk reports. */
static unsigned char *begin_test_tree(unsigned char *tree, long size)
{
	unsigned char *next = tree + TREE_HEADER_SIZE;

	memset(tree, 0, size);
	((float *)tree)[3] = 1.0f;
	*next++ = _physlib_tree_command_add_key_base_8;
	*next++ = TREE_KEY_BASE;
	return next;
}
