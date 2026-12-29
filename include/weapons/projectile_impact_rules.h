/* What a projectile's tag says about the materials that it hits. Start with s_projectile_material_response, the
   response to one material. The game and the port's startup code share g_projectile_impact_fallback, the response
   when neither the material nor its parents have one. */

#ifndef PROJECTILE_IMPACT_RULES_H
#define PROJECTILE_IMPACT_RULES_H

#include "tag_links.h"

// What a shot does when it hits. The projectile tag gives a response for each material.
enum e_projectile_response
{
	_response_detonate,
	_response_vanish,
	_response_pass_through,
	_response_attach,
	_response_bounce,
	_response_bounce_with_minimum_damage_afterward,
	_response_vanish_with_bounce_effects
};

// Flags that limit a material's alternate response to hits on units (bipeds and vehicles) or to all other hits.
enum
{
	k_response_units_only = 1,
	k_response_exclude_units = 2
};

// What sets scale_a, the first of the two scales of the impact effects (scale_effects_by).
enum
{
	_scale_effects_by_damage = 0,
	_scale_effects_by_angle = 1
};

// A range of angles in radians or of speeds in world units per second.
struct s_projectile_response_bounds
{
	real lower;
	real upper;
};

// Describes how a projectile reacts to a material, as specified in the projectile tag.
// The first response gives the usual action, such as detonating or bouncing. The one under
// potential, the alternate response, can replace it for a range of impact angles and speeds,
// subject to the chance and the kind of object hit. Both are values of e_projectile_response.
// The angle is measured from the surface. The speed is the projectile's full speed,
// including motion along the surface.
// The game does not read the three effect references here. Impact effects and sounds come from the
// material effects tag named in the object part of the projectile tag.
struct s_projectile_material_response
{
	word flags;
	short response;
	s_tag_reference response_effect;  // Never read, nor are the other two effects.
	byte unknown0c[4];
	short material_index;
	byte unknown12[2];
	// A zero upper bound leaves that test out.
	struct
	{
		short response;
		word flags;  // k_response_units_only and k_response_exclude_units.
		real chance_fraction;
		s_projectile_response_bounds angle;
		s_projectile_response_bounds velocity;
	} potential;
	s_tag_reference potential_effect;
	struct
	{
		short scale_effects_by;  // _scale_effects_by_damage or _scale_effects_by_angle.
		byte unknown02[2];
		real angular_noise;  // The greatest random change of the direction, in radians.
		real velocity_noise;  // The greatest random change of the speed, in world units per second.
	} effects;
	s_tag_reference third_effect;
	struct
	{
		real initial_friction;  // The fraction of the speed lost on passing through an object.
		byte unknown04[4];
	} penetration;
	struct
	{
		real parallel_friction;  // The fraction of the speed along the surface lost in a bounce.
		real perpendicular_friction;  // The same for the speed into the surface.
	} reflection;
};

CHECK_SIZE(s_projectile_material_response, 0x58);
CHECK_OFFSET(s_projectile_material_response, response_effect, 0x04);
CHECK_OFFSET(s_projectile_material_response, potential_effect, 0x2c);
CHECK_OFFSET(s_projectile_material_response, third_effect, 0x40);

extern s_projectile_material_response g_projectile_impact_fallback;

#endif
