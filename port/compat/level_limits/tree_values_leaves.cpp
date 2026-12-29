// Tests that the first and last leaves of a model's search tree stay the same when
// the tree's commands write to any of the four slots the walk carries down a branch.

#include "../../../src/physics_library/shapes/physlib_tree_leaf_walks.cpp"
#include "tree_values.h"

static void walk_to_ends(void)
{
	static s_physlib_tree_position const start = { 0, { 0 } };
	s_physlib_tree_leaf_indices list;
	c_physlib_tree_node_collector collector = { &list };
	unsigned char const *commands = tree + TREE_HEADER_SIZE;

	list.data = leaves;
	list.size = 0;
	list.capacity_and_flags = NUMBEROF(leaves) | k_physlib_array_unowned_flag;
	collector.physlib_tree_append_first_leaf(&start, commands);
	collector.physlib_tree_append_last_leaf(&start, commands);
	leaf_count = list.size;
}

static void port_test(void)
{
	check_walk(walk_to_ends, ROOM_OF(s_physlib_tree_position));
}
