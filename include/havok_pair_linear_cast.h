/* A linear cast sweeps the first shape past the second to find when they touch. */

#ifndef HAVOK_PAIR_LINEAR_CAST_H
#define HAVOK_PAIR_LINEAR_CAST_H

/* The optional start collector receives the nearest initial point below the query tolerance, with its gap.
   The hit collector receives the fraction of travel for an approach that reaches the target. If the iteration
   limit runs out, it receives the last estimate. */
void __cdecl havok_pair_linear_cast(
	void const *moving_body, void const *target_body, void const *query,
	void *hit_collector, void *start_collector);

#endif
