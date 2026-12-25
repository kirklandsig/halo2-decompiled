/* These adapters handle reversed body order for MOPP overlap tests and for collision agents that query a
   transformed child shape. */

#ifndef HAVOK_MOPP_SWAPPED_OVERLAP_H
#define HAVOK_MOPP_SWAPPED_OVERLAP_H

/* Search the first body's tree and return each overlapping pair in the caller's order. */
void __cdecl havok_mopp_query_penetrations_swapped(
	void const *a, void const *b, void const *input, void *collector);

#endif
