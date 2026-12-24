/* VECTOR_SCALE.H: a vector scaled in place (item_update_spin and biped_update_ragdoll expand it) */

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
