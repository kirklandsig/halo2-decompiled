/* Contact mass scales limit the effect of extreme mass ratios. */

#ifndef HAVOK_CONTACT_MASS_SCALING_H
#define HAVOK_CONTACT_MASS_SCALING_H

#include "base_definitions.h"

struct s_scale_owner;
struct s_havok_transform;
struct transform4x3f;
union vector3f;

bool __fastcall havok_mass_ratio_is_extreme(real numerator, real denominator);

/* Despite their names, inverse_a and inverse_b hold masses. */
void __cdecl havok_contact_compute_mass_scales(
	s_scale_owner const *a, s_scale_owner const *b, real *scale_a, real *scale_b);

/* Copies the basis and position without applying the game matrix's scale. */
void __fastcall havok_transform_from_matrix(s_havok_transform *transform, transform4x3f const *matrix);

/* The surface moves opposite the shader scroll along each material basis vector. */
bool __fastcall structure_get_surface_velocity(long index, vector3f *result);

#endif
