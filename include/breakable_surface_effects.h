/* A hit on a breakable surface scatters particles across the connected faces and can play a sound. */

#ifndef BREAKABLE_SURFACE_EFFECTS_H
#define BREAKABLE_SURFACE_EFFECTS_H

#include "base_definitions.h"
#include "object_queries.h"
#include "layout_checks.h"
#include "damage_report.h"

/* The beginning of the damage event. The host sends the origin and direction so clients can
   scatter fragments from the same hit. */
struct s_surface_shatter_event
{
	long definition_index; /* Damage effect tag, or NONE. */
	dword flags;
	s_damage_owner owner;
	long owner_object_index; /* NONE if no object is responsible. */
	long ignored_object_index; /* Object excluded from damage, or NONE. */
	s_location location;
	point3f position;
	point3f origin;
	vector3f direction;
	vector3f node_direction;
	real scale; /* Scales the part of the damage above its minimum. */
};
CHECK_OFFSET(s_surface_shatter_event, location, 0x1c);
CHECK_OFFSET(s_surface_shatter_event, origin, 0x30);
CHECK_OFFSET(s_surface_shatter_event, direction, 0x3c);
CHECK_OFFSET(s_surface_shatter_event, scale, 0x54);

/* The global material supplies both armor groups for the damage test and the tag for the effects. */
struct s_breakable_surface_material_view
{
	byte unknown00[0x10];
	long armor_group;
	long armor_group_b;
	byte unknown18[0x34 - 0x18];
	long breakable_surface_tag_index; /* NONE for a material without a breakable surface. */
};
CHECK_OFFSET(s_breakable_surface_material_view, breakable_surface_tag_index, 0x34);

struct s_effect_particle_system_definition;

/* A breakable surface in a tag. particle_density sets the spacing of the grid of particles. A magnitude below 0.0001
   gives a spacing of 0.25. Each sample moves randomly by up to 0.75 cells along each grid axis. */
struct s_breakable_surface_tag
{
	real maximum_vitality; /* Resistance to a hit. A nonpositive value prevents breaking. */
	byte unknown04[0x10 - 4];
	long sound_tag_index; /* NONE for no sound. */
	long particle_effect_count;
	s_effect_particle_system_definition *particle_effects;
	real particle_density; /* Distance between samples in world units. */
};

extern bool g_breakable_surface_effects_enabled;

/* Starts at surface_index and follows neighbors sharing its material and breakable_index.
   Pass NONE for the structure. Does nothing with effects disabled or without a breakable surface tag. */
void __stdcall breakable_surface_play_effects(
	long instance_index, long breakable_index, s_surface_shatter_event const *event, long surface_index);

#endif
