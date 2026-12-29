// @flags /O2 /arch:SSE /Gr /GL-
/* A query hit carries a chain of nodes. The contact query checks the root for the hit entity. */

#include "base_definitions.h"
#include "query_node.h"

// Follows the parents of a node and returns the root of its chain.
// @retail 0x183da0
s_node *s_node::get_root()
{
	s_node *node = this;

	while (node->parent)
	{
		node = node->parent;
	}

	return node;
}
