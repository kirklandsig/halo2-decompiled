/* Scales vectors to unit length with the processor's approximate reciprocal square root, for the particles,
   character physics and unit animation. Zero vectors stay unchanged. */

#ifndef RECIPROCAL_NORMALIZE_H
#define RECIPROCAL_NORMALIZE_H

#include "base_definitions.h"
#include "real_math_types.h"

/* Returns the approximate reciprocal square root of a number. */
PRIVATE __forceinline real vector_inverse_square_root(real squared)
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

PRIVATE __forceinline real particle_vector_length_squared(vector3f const *vector)
{
	real squared = vector->k * vector->k;
	squared += vector->i * vector->i;
	squared += vector->j * vector->j;
	return squared;
}

PRIVATE __forceinline void particle_vector_scale(real scale, vector3f *vector)
{
	vector->i = scale * vector->i;
	vector->j = vector->j * scale;
	vector->k = vector->k * scale;
}

PRIVATE __forceinline void particle_vector_normalize(vector3f *vector)
{
	real squared = particle_vector_length_squared(vector);
	if (squared != 0.0f)
	{
		real inverse = vector_inverse_square_root(squared);
		particle_vector_scale(inverse, vector);
	}
}

/* Returns the squared length of the direction vector.
   The vector and direction functions differ only in the order in which they add the squares,
   to match the original's code. */
PRIVATE __forceinline real particle_direction_length_squared(vector3f const *direction)
{
	real squared = direction->k * direction->k;
	squared += direction->j * direction->j;
	squared += direction->i * direction->i;
	return squared;
}

PRIVATE __forceinline void particle_direction_normalize(vector3f *direction)
{
	real squared = particle_direction_length_squared(direction);
	if (squared != 0.0f)
	{
		real inverse = vector_inverse_square_root(squared);
		particle_vector_scale(inverse, direction);
	}
}

#endif
