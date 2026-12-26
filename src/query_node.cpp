// @flags /O2 /arch:SSE /Gr

#include "query_node.h"

// The pointer at offset 0xc leads to the parent on a hit node. On a tree shape it leads
// to the container whose part() supplies each child in havok_tree_overlap.cpp.
// @retail 0x183d90
s_node *s_node::get_next_event() const
{
	return next;
}
