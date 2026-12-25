/* A linear cast sweeps the first shape past the second to find when they touch. */

#ifndef HAVOK_PAIR_LINEAR_CAST_H
#define HAVOK_PAIR_LINEAR_CAST_H

/* Both shape types select the closest point routine. */
void __cdecl havok_pair_linear_cast(
	void const *a_, void const *b_, void const *input_, void *collector_, void *second_collector_);

#endif
