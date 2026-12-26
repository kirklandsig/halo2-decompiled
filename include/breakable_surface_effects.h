/* What is seen and heard when a breakable surface shatters: particles over the whole surface that fly away
   from the damage, and a sound. */

#ifndef BREAKABLE_SURFACE_EFFECTS_H
#define BREAKABLE_SURFACE_EFFECTS_H

#include "base_definitions.h"
#include "object_queries.h"
#include "layout_checks.h"

// The part of s_damage_event used for breaking surfaces. The network also
// sends the origin and direction for the effects on other machines.
struct s_surface_shatter_event
{
	long definition_index;
	dword flags;
	byte unknown08[0x1c - 8];
	s_location location;
	byte unknown24[0x30 - 0x24];
	point3f origin;
	vector3f direction;
	byte unknown48[0x54 - 0x48];
	real scale;
};
CHECK_OFFSET(s_surface_shatter_event, location, 0x1c);
CHECK_OFFSET(s_surface_shatter_event, origin, 0x30);
CHECK_OFFSET(s_surface_shatter_event, direction, 0x3c);
CHECK_OFFSET(s_surface_shatter_event, scale, 0x54);

struct s_breakable_surface_material_view
{
	byte unknown00[0x10];
	long armor_group;
	long armor_group_b;
	byte unknown18[0x34 - 0x18];
	long breakable_surface_tag_index;
};
CHECK_OFFSET(s_breakable_surface_material_view, breakable_surface_tag_index, 0x34);

struct s_effect_particle_system_definition;

/* A breakable surface in a tag. particle_density sets the spacing of the grid of particles. A magnitude below 0.0001
   gives a spacing of 0.25. Each sample moves randomly by up to 0.75 cells along each grid axis. */
struct s_breakable_surface_tag
{
	real maximum_vitality;
	byte unknown04[0x10 - 4];
	long sound_tag_index;
	long particle_effect_count;
	s_effect_particle_system_definition *particle_effects;
	real particle_density;
};

/* Pass the geometry instance or NONE for the structure. */
void __stdcall breakable_surface_play_effects(
	long instance_index, long breakable_index, s_surface_shatter_event const *event, long surface_index);

extern bool g_breakable_surface_effects_enabled;

#endif
