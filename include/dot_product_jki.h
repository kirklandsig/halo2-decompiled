/* A dot product that adds its terms in an order of its own, to match the original's code in
   path_build_transition_endpoints, path_attractor_sample_segment and c_query_batch_collector::collect. */

#ifndef DOT_PRODUCT_JKI_H
#define DOT_PRODUCT_JKI_H

#include "real_math_types.h"

/* Adds the products of the components in the order j, k, i. */
static inline real dot3f_jki(vector3f const *a, vector3f const *b)
{
	real sum = a->j * b->j;
	sum += a->k * b->k;
	sum += a->i * b->i;
	return sum;
}

#endif
