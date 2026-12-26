// @flags /O2 /arch:SSE /Gr

#include "query_node.h"

// A hit links to its parent. The tree overlap queries use this same accessor
// on the tree shape to reach the container that supplies its children.
// @retail 0x183d90
s_node *s_node::get_next_event() const
{
	return next;
}
