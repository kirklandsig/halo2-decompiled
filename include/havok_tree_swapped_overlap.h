/* When the tree is the first body, the overlap and distance tests run with the tree second. */

#ifndef HAVOK_TREE_SWAPPED_OVERLAP_H
#define HAVOK_TREE_SWAPPED_OVERLAP_H

/* A direct query tests candidates that pass the filter until the collector stops it or the keys run out.
   It creates no child agents. */
void __cdecl havok_tree_query_penetrations_swapped(
	void const *a, void const *b, void const *input, void *collector);

#endif
