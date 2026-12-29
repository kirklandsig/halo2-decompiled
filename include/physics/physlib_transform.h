/* The physics library takes its axes and position from the game matrix when placing a collision shape. */

#ifndef PHYSLIB_TRANSFORM_H
#define PHYSLIB_TRANSFORM_H

struct s_physlib_transform;
struct transform4x3f;

/* Copies forward, left, up and position into four __m128 columns with zero fourth components.
   Ignores scale. Callers cast the address of a transform with this layout to s_physlib_transform *. */
void __fastcall physlib_transform_from_matrix(s_physlib_transform *transform, transform4x3f const *matrix);

#endif
