/* Penetration queries test a body against the children of a tree shape. */

#ifndef HAVOK_TREE_OVERLAP_H
#define HAVOK_TREE_OVERLAP_H

/* Tests the first body for penetration of nearby children and reports overlapping pairs to the collector.
   The first shape's bounds in the tree's frame select candidate keys. For each key that passes the filter,
   the dispatcher supplies a penetration test without creating a child agent. The collector can stop the search. */
void __cdecl havok_tree_query_penetrations(
	void const *other_body, void const *tree_body, void const *input, void *collector);

#endif
