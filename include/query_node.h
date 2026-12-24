/* A node of the chain that the physics engine gives with each hit of a query. The last node of a chain can
   lead to the body that was hit; havok_contact_queries.cpp uses it for that. */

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
