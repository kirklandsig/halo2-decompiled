// @flags /O2 /arch:SSE /Gr /GL-
/* HAVOK_QUERY_NODE_CHAIN.CPP: a small havok.cpp method that retail compiled without
   link-time code generation (this in ecx) */

#include "base_definitions.h"
#include "query_node.h"

// @retail 0x183da0
s_node *s_node::get_last()
{
	s_node *node = this;

	while (node->next)
	{
		node = node->next;
	}

	return node;
}
