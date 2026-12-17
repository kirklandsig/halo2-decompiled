#ifndef QUERY_NODE_H
#define QUERY_NODE_H

#include "unknown_11c920.h"

struct s_node
{
	byte unknown00[4];
	long field_04;
	byte unknown08[4];
	s_node *next;
	s_node *function_965e0() const;
	s_node *get_last();
};

#endif
