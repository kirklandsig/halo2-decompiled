// The search tree of a model's parts: a stream of commands that comes with the level. Some of them set one of four
// values, and a walk down the tree has to have room for all. These walks look for the first and the last leaf below
// a place.

#include "../../../src/havok_convex_search_initialization.cpp"
#include "tree_values.h"

static void walk_to_ends(void)
{
	static s_havok_tree_position const start = { 0, { 0 } };
	s_havok_tree_leaf_offsets list;
	c_havok_tree_node_collector collector = { &list };

	list.data = leaves;
	list.size = 0;
	list.capacity_and_flags = NUMBEROF(leaves) | k_havok_array_unowned_flag;
	collector.havok_tree_append_first_leaf(&start, tree + 0x30);
	collector.havok_tree_append_last_leaf(&start, tree + 0x30);
	leaf_count = list.size;
}

static void port_test(void)
{
	check_walk(walk_to_ends, ROOM_OF(s_havok_tree_position));
}
