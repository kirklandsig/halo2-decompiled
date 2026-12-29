/* When the tree comes first, the overlap collector reports the tree child first in each pair. */

#ifndef HAVOK_TREE_SWAPPED_OVERLAP_H
#define HAVOK_TREE_SWAPPED_OVERLAP_H

/* Tests the other body for penetration of every nearby tree child that passes the filter.
   The query creates no child agents. The wrapper ignores the caller's stop flag, so the caller
   cannot stop the search early. See havok_tree_query_penetrations (havok_tree_overlap.h)
   for the argument types. The bodies come in reverse order here. */
void __cdecl havok_tree_query_penetrations_swapped(
	void const *tree_body, void const *other_body, void const *input, void *collector);

#endif
