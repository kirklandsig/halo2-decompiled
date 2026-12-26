/* Contact mass scales limit the effect of extreme mass ratios. */

#ifndef HAVOK_CONTACT_MASS_SCALING_H
#define HAVOK_CONTACT_MASS_SCALING_H

#include "base_definitions.h"

struct s_mass_owner;

/* Returns true if both masses reach 0.001 and their ratio is below the configured minimum or above 16. */
bool __fastcall havok_mass_ratio_is_extreme(real numerator, real denominator);

/* Both scales start at one. Only A's scale decreases, and only for an extreme A/B mass ratio above
   0.001. A body with zero inverse mass counts as having zero mass for this test. */
void __cdecl havok_contact_compute_mass_scales(
	s_mass_owner const *body_a, s_mass_owner const *body_b, real *scale_a, real *scale_b);

#endif
