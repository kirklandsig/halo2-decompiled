// @flags /O2 /arch:SSE /Gr

#include "query_node.h"

// Returns the next node toward the root body in a physics query hit chain.
// @retail 0x183d90
s_node *s_node::get_next_event() const
{
	return next;
}
