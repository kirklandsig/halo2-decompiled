/* A reversed linear cast puts the MOPP second for the search, then restores the caller's body order
   and contact normals when reporting hits. A MOPP stores a collision tree as a sequence of commands. */

#ifndef PHYSLIB_MOPP_SWAPPED_QUERIES_H
#define PHYSLIB_MOPP_SWAPPED_QUERIES_H

/* Casts the first body, which has the tree, against the second. The search needs the tree as the resting
   second body, so the other body moves along the reversed path instead.
   Shifts each sweep hit by the original displacement times its hit fraction before forwarding it.
   For the optional start collector, it uses the same shift with the signed separation in place of the fraction. */
void __cdecl physlib_mopp_query_linear_cast_swapped(
	void const *mopp_body, void const *other_body, void const *input, void *collector, void *start_collector);

#endif
