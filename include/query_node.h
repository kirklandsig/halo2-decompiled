/* A physics hit links the shape struck to its parents. A contact query follows the chain
   to the root to find the rigid body. */

#ifndef QUERY_NODE_H
#define QUERY_NODE_H

#include "base_definitions.h"

/* The query callback receives the child first. A cluster trace uses its shape key as the instance index. */
struct s_node
{
	void const *shape;
	long instance_index;
	void const *placement; /* Transform shared with the parent for an untransformed child. */
	s_node *next; /* Parent, null at the root. */

	/* On a tree shape the same slot points to the collection that supplies its children. */
	s_node *get_next_event() const;

	/* Returns the root, which can be this node. */
	s_node *get_last();
};

#endif
