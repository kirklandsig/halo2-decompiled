/* A hit on a breakable surface scatters particles across the connected faces and can play a sound. */

#ifndef BREAKABLE_SURFACE_EFFECTS_H
#define BREAKABLE_SURFACE_EFFECTS_H

#include "base_definitions.h"
#include "object_queries.h"
#include "layout_checks.h"
#include "damage_report.h"

/* The start of s_damage_event in damage_event.h. The host sends the origin and normally the direction.
   A zero or straight-up direction is omitted. The client uses straight up for either. */
struct s_surface_shatter_event
{
	long definition_index; /* Damage effect tag. NONE prevents a shatter. */
	dword flags; /* k_damage_collision replaces the random break test with a resistance limit of 10. */
	s_damage_owner owner;
	long owner_object_index; /* NONE if no object is responsible. */
	long ignored_object_index; /* Skipped in cover tests and when passing damage to riders, or NONE. */
	s_location location;
	point3f position; /* Center of the search for objects in a blast. */
	point3f origin; /* Center of the search for breakable surfaces and of the outward particle motion. */
	vector3f direction; /* Direction of the forward particle motion. */
	vector3f node_direction; /* Direction reported for a blast hit on an object. */
	real scale; /* Scales the part of the damage above its minimum. */
};
CHECK_OFFSET(s_surface_shatter_event, location, 0x1c);
CHECK_OFFSET(s_surface_shatter_event, origin, 0x30);
CHECK_OFFSET(s_surface_shatter_event, direction, 0x3c);
CHECK_OFFSET(s_surface_shatter_event, scale, 0x54);

/* This prefix of s_globals_element ends at the effects tag. s_damage_material stops at the armor pair. */
struct s_breakable_surface_material_view
{
	long key;
	byte unknown04[4];
	short parent_index;
	byte unknown0a[0x10 - 0xa];
	long armor_a;
	long armor_b;
	byte unknown18[0x34 - 0x18];
	long breakable_surface_tag_index; /* NONE for a material without a breakable surface. */
};
CHECK_OFFSET(s_breakable_surface_material_view, parent_index, 8);
CHECK_OFFSET(s_breakable_surface_material_view, armor_a, 0x10);
CHECK_OFFSET(s_breakable_surface_material_view, armor_b, 0x14);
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

/* Starts at collision face surface_index and follows shared edges to faces with the same material
   and breakable_index. Pass instance_index NONE for the structure. The event needs a damage effect tag.
   Does nothing with effects disabled or without a breakable surface tag. */
void __stdcall breakable_surface_play_effects(
	long instance_index, long breakable_index, s_surface_shatter_event const *event, long surface_index);

#endif
