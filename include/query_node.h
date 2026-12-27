/* A physics hit links the shape struck to its parents. A contact query follows the chain
   to the root to find the rigid body. */

#ifndef QUERY_NODE_H
#define QUERY_NODE_H

#include "base_definitions.h"

/* The query callback receives the child first. A shape key identifies a child within its parent shape.
   A cluster trace uses that key as the instance index. */
struct s_node
{
	void const *shape;
	long instance_index; /* Shape key. The root of a cluster trace has NONE. */
	void const *placement; /* Points to the body's placement, which includes its transform. */
	s_node *next; /* Parent, null at the root. */

	/* Returns next. A tree shape uses the same slot for the collection that supplies its children. */
	s_node *get_link() const;

	/* Returns the root, which can be this node. */
	s_node *get_last();
};

#endif
