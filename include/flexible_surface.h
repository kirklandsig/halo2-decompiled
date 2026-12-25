/* Cloths: grids of up to 128 vertices that hang from markers of an object and move with it, pulled by
   gravity and the wind. */

#ifndef FLEXIBLE_SURFACE_H
#define FLEXIBLE_SURFACE_H

#include "base_definitions.h"

union vector3f;

/* Advances each cloth by one step regardless of elapsed time, then checks whether to delete it. */
void __stdcall cloths_update(real elapsed);

/* Creates a cloth on an object, or returns -1 when the object lacks the markers to hang it from. */
long __stdcall cloth_new(long tag_index, long object_index);

/* Copies a unit vector and keeps it at least the given angle away from straight up or down. */
void __fastcall vector3f_limit_steepness(vector3f const *input, vector3f *output, real angle);

/* Draws both sides of a cloth with one pass of its material, the back with the normals turned around. A
   cloth without a material uses the default one of the globals. The two tag groups tested are those of
   the particles. */
void __stdcall cloth_draw_pass(
	long tag_index, long unused, long group, long variant, long pass, long index, void *context);

void __stdcall cloth_draw_transparent_layers(void *submission);

extern byte *g_render_globals_definition;

#endif
