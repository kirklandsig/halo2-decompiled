// @flags /O2 /arch:SSE /Gr /GL-
/* A query hit carries a chain of nodes. The contact query checks the last node for the hit entity. */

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
