/* When the tree comes first, the overlap collector reports the tree child first in each pair. */

#ifndef HAVOK_TREE_SWAPPED_OVERLAP_H
#define HAVOK_TREE_SWAPPED_OVERLAP_H

/* A direct query tests candidates that pass the filter until the collector stops it or the keys run out.
   It creates no child agents. */
void __cdecl havok_tree_query_penetrations_swapped(
	void const *tree_body, void const *other_body, void const *input, void *collector);

#endif
