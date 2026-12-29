/* At extreme mass ratios, a contact can make body A act heavier even when it already outweighs B. */

#ifndef PHYSLIB_CONTACT_MASS_SCALING_H
#define PHYSLIB_CONTACT_MASS_SCALING_H

#include "base_definitions.h"

struct s_body_mass_view;

/* Returns true if both masses reach 0.001 and numerator / denominator falls below the configured
   minimum (initially 1/16) or exceeds 16. */
bool __fastcall physlib_mass_ratio_is_extreme(real numerator, real denominator);

/* Computes the factors by which a contact multiplies each body's inverse mass and inverse inertia. B's is always one.
   A's differs from one only if both masses reach 0.001 and the ratio of A's mass to B's exceeds 0.001.
   Below the configured minimum ratio it is the ratio divided by that minimum. Above 16 it is 16 divided
   by the ratio. Zero inverse mass counts as zero mass here. */
void __cdecl physlib_contact_compute_mass_scales(
	s_body_mass_view const *body_a, s_body_mass_view const *body_b, real *scale_a, real *scale_b);

#endif
