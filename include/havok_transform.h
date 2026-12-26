/* Havok takes its axes and position from the game matrix when placing a collision shape. */

#ifndef HAVOK_TRANSFORM_H
#define HAVOK_TRANSFORM_H

struct s_havok_transform;
struct transform4x3f;

/* Copies forward, left, up and position with a zero fourth component. Ignores scale. */
void __fastcall havok_transform_from_matrix(s_havok_transform *transform, transform4x3f const *matrix);

#endif
