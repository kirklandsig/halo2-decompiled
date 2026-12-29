/* The chain of shapes that a physics query reports with a hit. It starts at the shape struck, and each link leads
   to the shape that holds it. A contact query follows the chain to the root to find the rigid body. */

#ifndef QUERY_NODE_H
#define QUERY_NODE_H

#include "base_definitions.h"

/* One shape in the chain. The query callback (c_query_callback in physlib_contact_queries.h) receives the shape
   struck. In a cluster trace (collision_cluster_trace.cpp) that shape stands for one placed piece of level
   geometry, and its key is the instance index of the piece. */
struct s_node
{
	void const *shape;
	long key; /* Identifies the shape among the children of its parent. The root of a cluster trace has NONE. */
	void const *placement; /* Points to the body's placement, which includes its transform. */
	s_node *parent; /* Null at the root. */

	/* Returns parent. The only callers pass a tree shape instead of a node. It has the collection that supplies its
	   children in the same slot. */
	s_node *get_link() const;

	/* Follows the parents and returns the root, which can be this node. */
	s_node *get_root();
};

#endif
