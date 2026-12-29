// @flags /O2 /arch:SSE /Gr
/* These functions detect extreme mass ratios and compute the inverse mass and inverse inertia
   scales for a contact. Only body A's scale can decrease, even when A is already heavier. */

#include "physlib_body_mass.h"
#include "base_definitions.h"
#include "globals.h"
#include "physlib_contact_mass_scaling.h"

#define k_mass_scaling_minimum_mass 0.001f
#define k_mass_scaling_minimum_scalable_ratio 0.001f
#define k_physlib_maximum_mass_ratio 16.0f

// The lowest mass ratio that counts as normal, 1/16. It takes its value from globals.cpp at startup.
real g_physlib_minimum_mass_ratio = g_physlib_mass_ratio_floor;

// Returns true if both masses reach 0.001 and their ratio lies outside the allowed range.
// The ratio is numerator / denominator. Its lower limit is g_physlib_minimum_mass_ratio and its upper limit is 16.
// Returns false if either mass is below 0.001.
// @retail 0x181e90
bool physlib_mass_ratio_is_extreme(real numerator, real denominator)
{
	if (!(numerator < k_mass_scaling_minimum_mass) && !(denominator < k_mass_scaling_minimum_mass))
	{
		real ratio = numerator / denominator;
		real pinned = ratio < g_physlib_minimum_mass_ratio ? g_physlib_minimum_mass_ratio :
			(ratio > k_physlib_maximum_mass_ratio ? k_physlib_maximum_mass_ratio : ratio);
		if (pinned != ratio)
		{
			return true;
		}
	}
	return false;
}

// Gets the body's mass from its inverse mass. A zero inverse mass counts as zero mass, which the ratio tests ignore.
PRIVATE __forceinline real physlib_body_get_mass(s_body_mass_view const *body)
{
	real reciprocal_mass = body->motion->inverse_mass;
	real mass;
	if (reciprocal_mass == 0.0f)
	{
		mass = 0.0f;
	}
	else
	{
		mass = 1.0f / reciprocal_mass;
	}
	return mass;
}

// Computes the contact's inverse mass and inverse inertia scales from the ratio of the bodies' masses.
// Only A's scale can decrease, even when A is the heavier body. The scale multiplies the inverse mass, so a
// smaller scale makes A act heavier. This raises a light A to the minimum ratio. An A with more than 16 times
// B's mass gets heavier still. Both scales stay at one when either mass or the ratio of A's mass to B's is
// too small.
// @retail 0x181ee0
void __cdecl physlib_contact_compute_mass_scales(s_body_mass_view const *body_a, s_body_mass_view const *body_b, real *scale_a, real *scale_b)
{
	real mass_a = physlib_body_get_mass(body_a);
	real mass_b = physlib_body_get_mass(body_b);

	*scale_a = 1.0f;
	*scale_b = 1.0f;
	if (!(mass_a < k_mass_scaling_minimum_mass) && !(mass_b < k_mass_scaling_minimum_mass))
	{
		real ratio = mass_a / mass_b;
		if (ratio > k_mass_scaling_minimum_scalable_ratio)
		{
			if (ratio < g_physlib_minimum_mass_ratio)
			{
				*scale_a = ratio / g_physlib_minimum_mass_ratio;
				*scale_b = 1.0f;
			}
			else if (ratio > k_physlib_maximum_mass_ratio)
			{
				*scale_a = k_physlib_maximum_mass_ratio / ratio;
				*scale_b = 1.0f;
			}
		}
	}
}
