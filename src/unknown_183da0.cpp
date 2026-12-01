// @flags /O2 /arch:SSE /Gr /GL-
/* UNKNOWN_183DA0.CPP: a small havok.cpp method that retail compiled without
   link-time code generation (this in ecx) */

#include "unknown_11c920.h"

struct s_node
{
	byte unknown00[0xc];
	s_node *next;
	s_node *get_last();
};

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
