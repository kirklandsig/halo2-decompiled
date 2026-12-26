/* The check that a forward and an up vector form an orthonormal pair. */

#ifndef ORTHONORMAL_VECTORS_H
#define ORTHONORMAL_VECTORS_H

union vector3f;

/* Returns true if both vectors have unit length and are perpendicular within the tolerance.
   Each squared length must differ from 1 by less than 0.001, and the absolute dot product
   must be less than 0.001. */
bool __fastcall vectors_are_orthonormal(vector3f const *forward, vector3f const *up);

#endif
