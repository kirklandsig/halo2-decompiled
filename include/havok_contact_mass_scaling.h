/* Contact mass scales limit the effect of extreme mass ratios. */

#ifndef HAVOK_CONTACT_MASS_SCALING_H
#define HAVOK_CONTACT_MASS_SCALING_H

#include "base_definitions.h"

struct s_mass_owner;

/* Returns true if both masses reach 0.001 and numerator / denominator falls below the configured
   minimum (initially 1/16) or exceeds 16. */
bool __fastcall havok_mass_ratio_is_extreme(real numerator, real denominator);

/* Both scales multiply inverse mass and inverse inertia. B's stays at one. For an extreme A/B
   mass ratio above 0.001, A's scale is the ratio divided by the minimum, or 16 divided by the
   ratio if A is too heavy. Otherwise it stays at one. Zero inverse mass counts as zero mass here. */
void __cdecl havok_contact_compute_mass_scales(
	s_mass_owner const *body_a, s_mass_owner const *body_b, real *scale_a, real *scale_b);

#endif
