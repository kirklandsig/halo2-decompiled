/* MOPP overlap queries can search the first body's tree by reversing the pair.
   A MOPP stores a collision tree as a sequence of commands. */

#ifndef HAVOK_MOPP_SWAPPED_OVERLAP_H
#define HAVOK_MOPP_SWAPPED_OVERLAP_H

/* Search the first body's tree and report each overlapping pair in the caller's order.
   The reversing collector does not pass the caller's stop flag back to the search. */
void __cdecl havok_mopp_query_penetrations_swapped(
	void const *mopp_body, void const *other_body, void const *input, void *collector);

#endif
