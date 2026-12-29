// @flags /O2 /arch:SSE /Gr
/* Steps from a physics hit node to its parent, or from a tree shape to its child collection. */

#include "query_node.h"

// Returns the parent of a physics hit node, or null at the root.
// The only calls are in physlib_tree_overlap.cpp. They pass a tree shape, which has the container of its
// children at the same offset, 0xc.
// @retail 0x183d90
s_node *s_node::get_link() const
{
	return parent;
}
