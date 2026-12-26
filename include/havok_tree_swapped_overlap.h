/* When the tree comes first, the overlap collector reports the tree child first in each pair. */

#ifndef HAVOK_TREE_SWAPPED_OVERLAP_H
#define HAVOK_TREE_SWAPPED_OVERLAP_H

/* Tests every candidate that passes the filter without creating child agents.
   The collector that swaps the pair back does not copy the caller's stop flag. */
void __cdecl havok_tree_query_penetrations_swapped(
	void const *tree_body, void const *other_body, void const *input, void *collector);

#endif
