/* MOPP overlap queries can search the first body's tree by reversing the pair. */

#ifndef HAVOK_MOPP_SWAPPED_OVERLAP_H
#define HAVOK_MOPP_SWAPPED_OVERLAP_H

/* Search the first body's tree and return each overlapping pair in the caller's order. */
void __cdecl havok_mopp_query_penetrations_swapped(
	void const *mopp_body, void const *other_body, void const *input, void *collector);

#endif
