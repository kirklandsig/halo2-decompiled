// @flags /O2 /arch:SSE /Gr

#include "query_node.h"

// @retail 0x183d90
s_node *s_node::get_next_event() const
{
	return next;
}
