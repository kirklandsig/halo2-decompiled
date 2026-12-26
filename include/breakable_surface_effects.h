/* What is seen and heard when a breakable surface shatters: particles over the whole surface that fly away
   from the damage, and a sound. */

#ifndef BREAKABLE_SURFACE_EFFECTS_H
#define BREAKABLE_SURFACE_EFFECTS_H

#include "base_definitions.h"

struct s_surface_shatter_event;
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
	long index, long breakable_index, s_surface_shatter_event const *input, long surface_index);

extern bool g_breakable_surface_effects_enabled;

#endif
