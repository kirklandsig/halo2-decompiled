/* Contact mass scales limit the effect of extreme mass ratios. */

#ifndef HAVOK_CONTACT_MASS_SCALING_H
#define HAVOK_CONTACT_MASS_SCALING_H

#include "base_definitions.h"

struct s_mass_owner;
bool __fastcall havok_mass_ratio_is_extreme(real numerator, real denominator);

void __cdecl havok_contact_compute_mass_scales(
	s_mass_owner const *a, s_mass_owner const *b, real *scale_a, real *scale_b);

#endif
