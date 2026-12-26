/* Reversed MOPP queries put the tree second for the search, then restore the caller's body order and
   contact normals when reporting hits. */

#ifndef HAVOK_MOPP_SWAPPED_QUERIES_H
#define HAVOK_MOPP_SWAPPED_QUERIES_H

/* Reverse the path. Move each sweep hit by the original displacement times its hit fraction.
   The optional start collector uses the same calculation with the signed separation in place of the fraction. */
void __cdecl havok_mopp_query_linear_cast_swapped(
	void const *mopp_body, void const *other_body, void const *input, void *collector, void *start_collector);

#endif
