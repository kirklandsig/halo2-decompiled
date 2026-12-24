/* VECTOR_SCALE.H: a vector scaled in place (0x10d5f0 and 0xe0ef0 expand it) */

#ifndef VECTOR_SCALE_H
#define VECTOR_SCALE_H

#include "real_math_types.h"

/* v multiplied by the scale, component by component */
static inline void vector3f_scale_in_place(vector3f *v, real scale)
{
	v->i *= scale;
	v->j *= scale;
	v->k *= scale;
}

#endif
