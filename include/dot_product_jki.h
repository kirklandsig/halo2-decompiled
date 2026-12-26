/* A dot product that adds its terms in an order of its own, to match the original's code in
   path_build_transition_endpoints, path_attractor_sample_segment and c_query_batch_collector::collect. */

#ifndef DOT_PRODUCT_JKI_H
#define DOT_PRODUCT_JKI_H

#include "base_definitions.h"
#include "real_math_types.h"

/* Adds the products of the components in the order j, k, i. */
static inline real dot3f_jki(vector3f const *first, vector3f const *second)
{
	real sum = first->j * second->j;
	sum += first->k * second->k;
	sum += first->i * second->i;
	return sum;
}

#endif
