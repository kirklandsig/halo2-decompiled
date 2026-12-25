#ifndef HAVOK_TRANSFORM_H
#define HAVOK_TRANSFORM_H

struct s_havok_transform;
struct transform4x3f;

/* Copies the basis and position without applying the game matrix's scale. */
void __fastcall havok_transform_from_matrix(s_havok_transform *transform, transform4x3f const *matrix);

#endif
