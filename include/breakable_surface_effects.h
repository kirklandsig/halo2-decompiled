/* What is seen and heard when a breakable surface shatters: particles over the whole surface that fly away
   from the damage, and a sound. */

#ifndef BREAKABLE_SURFACE_EFFECTS_H
#define BREAKABLE_SURFACE_EFFECTS_H

struct s_surface_shatter_event;

/* Pass the geometry instance or NONE for the structure. */
void __stdcall breakable_surface_play_effects(
	long index, long breakable_index, s_surface_shatter_event const *input, long surface_index);

extern bool g_breakable_surface_effects_enabled;

#endif
