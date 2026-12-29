/* Multiplies a vector by a scale in place. */

#ifndef VECTOR_SCALE_H
#define VECTOR_SCALE_H

#include "real_math_types.h"

static inline void vector3f_scale_in_place(vector3f *vector, real scale)
{
	vector->i *= scale;
	vector->j *= scale;
	vector->k *= scale;
}

#endif
