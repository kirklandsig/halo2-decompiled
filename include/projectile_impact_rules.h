/* A projectile can respond differently to each material it hits. The game and the port's
   startup code share a fallback when neither the material nor its parents specify a response. */

#ifndef PROJECTILE_IMPACT_RULES_H
#define PROJECTILE_IMPACT_RULES_H

#include "tag_links.h"

struct s_projectile_response_bounds
{
	real lower;
	real upper;
};

// Describes how a projectile reacts to a material, as specified in the projectile tag.
// Both response fields use e_projectile_response in projectiles.cpp. The first gives the usual
// action, such as detonating or bouncing. The second can replace it for a range of impact
// angles and speeds, subject to the chance and the kind of object hit.
// The angle is measured from the surface. The speed is the projectile's full speed,
// including motion along the surface.
struct s_projectile_material_response
{
	word flags;
	short response;
	s_tag_reference response_effect;
	byte unknown0c[4];
	short material_index;
	byte unknown12[2];
	// A zero upper bound leaves that test out.
	struct
	{
		short response;
		word flags;
		real chance_fraction;
		s_projectile_response_bounds angle;
		s_projectile_response_bounds velocity;
	} potential;
	s_tag_reference potential_effect;
	struct
	{
		short scale_effects_by;
		byte unknown02[2];
		real angular_noise;
		real velocity_noise;
	} effects;
	s_tag_reference third_effect;
	struct
	{
		real initial_friction;
		byte unknown04[4];
	} penetration;
	struct
	{
		real parallel_friction;
		real perpendicular_friction;
	} reflection;
};

CHECK_SIZE(s_projectile_material_response, 0x58);
CHECK_OFFSET(s_projectile_material_response, response_effect, 0x04);
CHECK_OFFSET(s_projectile_material_response, potential_effect, 0x2c);
CHECK_OFFSET(s_projectile_material_response, third_effect, 0x40);

extern s_projectile_material_response g_projectile_impact_fallback;

#endif
