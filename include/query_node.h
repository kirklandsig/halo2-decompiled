#ifndef QUERY_NODE_H
#define QUERY_NODE_H

#include "base_definitions.h"

struct s_node
{
	byte unknown00[4];
	long instance_index;
	byte unknown08[4];
	s_node *next;
	s_node *get_next_event() const;
	s_node *get_last();
};

#endif
