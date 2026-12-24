/* DOT_PRODUCT_JKI.H: a dot product shared by 0x26f3f0, 0x272740 and 0x1822f0 */

#ifndef DOT_PRODUCT_JKI_H
#define DOT_PRODUCT_JKI_H

#include "real_math_types.h"

/* Dot product of two vectors, with the components summed in the order j, k, i. */
static inline real dot3f_jki(vector3f const *a, vector3f const *b)
{
	real sum = a->j * b->j;
	sum += a->k * b->k;
	sum += a->i * b->i;
	return sum;
}

#endif
