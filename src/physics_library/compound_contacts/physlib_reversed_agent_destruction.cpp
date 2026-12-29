// @flags /O2 /GL- /GX
// The deleting destructor frees the collision agent for a tree of child shapes paired with another shape.
// The compiler generates it from the class in bounded_pair_queries.h, so no body stands here.
// The caller supplies the tree first. The agent puts it second for queries and restores the caller's order
// in the results.

#include "bounded_pair_queries.h"

// @retail 0x2fb8e0 deleting c_physlib_reversed_bounded_agent
