// @flags /O2 /arch:SSE /Gr
/* Contact mass scales limit the effect of extreme mass ratios. */

#include "havok_body_mass.h"
#include "base_definitions.h"
#include "globals.h"
#include "havok_contact_mass_scaling.h"

// The minimum ratio takes its value at startup.
real g_havok_minimum_mass_ratio = g_havok_mass_ratio_floor;

// Ignores masses below 0.001 and tests the ratio against the configured minimum and a maximum of 16.
// @retail 0x181e90
bool havok_mass_ratio_is_extreme(real numerator, real denominator)
{
	if (!(numerator < 0.001f) && !(denominator < 0.001f))
	{
		real ratio = numerator / denominator;
		real pinned = ratio < g_havok_minimum_mass_ratio ? g_havok_minimum_mass_ratio : (ratio > 16.0f ? 16.0f : ratio);
		if (pinned != ratio)
		{
			return true;
		}
	}
	return false;
}


struct s_havok_motion_mass_view
{
	byte field_0[0x2c];
	real inverse_mass;
};

// A zero inverse mass also counts as zero for the ratio tests.
PRIVATE __forceinline real havok_body_get_mass(s_mass_owner const *body)
{
	real reciprocal_mass = ((s_havok_motion_mass_view const *)body->definition)->inverse_mass;
	real mass;
	if (reciprocal_mass == 0.0f)
		mass = 0.0f;
	else
		mass = 1.0f / reciprocal_mass;
	return mass;
}

// Only the first scale can decrease, and both stay at one when either mass or the mass ratio is too small.
// @retail 0x181ee0
void __cdecl havok_contact_compute_mass_scales(s_mass_owner const *a, s_mass_owner const *b, real *scale_a, real *scale_b)
{
	real mass_a = havok_body_get_mass(a);
	real mass_b = havok_body_get_mass(b);

	*scale_a = 1.0f;
	*scale_b = 1.0f;
	if (!(mass_a < 0.001f) && !(mass_b < 0.001f))
	{
		real ratio = mass_a / mass_b;
		if (ratio > 0.001f)
		{
			if (ratio < g_havok_minimum_mass_ratio)
			{
				*scale_a = ratio / g_havok_minimum_mass_ratio;
				*scale_b = 1.0f;
			}
			else if (ratio > 16.0f)
			{
				*scale_a = 16.0f / ratio;
				*scale_b = 1.0f;
			}
		}
	}
}
