/* Scales vectors to unit length with the processor's approximate reciprocal square root, for the particles,
   the character physics and the animation of units. A vector of length 0 stays as it is. The vector and the
   direction functions differ only in the order in which they add the squares, to match the original's
   code. */

#ifndef RECIPROCAL_NORMALIZE_H
#define RECIPROCAL_NORMALIZE_H

#include "base_definitions.h"

/* Returns the approximate reciprocal square root of a number. */
PRIVATE __forceinline real inverse_sqrt_2b96(real squared)
{
    real inverse;
    __asm
    {
#if GAME_BUILD && defined(PORT_RSQRTSS_XMM0_FROM) /* the PC version's own routine for this instruction */
        PORT_RSQRTSS_XMM0_FROM(squared)
#else
        rsqrtss xmm0, squared
#endif
        movss inverse, xmm0
    }
    return inverse;
}

PRIVATE __forceinline real particle_vector_squared_2b(vector3f const *v)
{
    real squared = v->k * v->k;
    squared += v->i * v->i;
    squared += v->j * v->j;
    return squared;
}

PRIVATE __forceinline void scale_particle_vector_2b(real scale, vector3f *v)
{
    v->i = scale * v->i;
    v->j = v->j * scale;
    v->k = v->k * scale;
}

PRIVATE __forceinline void normalize_particle_vector_2b(vector3f *v)
{
    real squared = particle_vector_squared_2b(v);
    if (squared != 0.0f)
    {
        real inverse = inverse_sqrt_2b96(squared);
        scale_particle_vector_2b(inverse, v);
    }
}

PRIVATE __forceinline real particle_direction_squared_2b(vector3f const *v)
{
    real squared = v->k * v->k;
    squared += v->j * v->j;
    squared += v->i * v->i;
    return squared;
}

PRIVATE __forceinline void normalize_particle_direction_2b(vector3f *v)
{
    real squared = particle_direction_squared_2b(v);
    if (squared != 0.0f)
    {
        real inverse = inverse_sqrt_2b96(squared);
        scale_particle_vector_2b(inverse, v);
    }
}

#endif
