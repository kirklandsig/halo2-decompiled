/* Cloth hangs from object markers. Gravity and wind move its grid of up to 128 vertices. */

#ifndef FLEXIBLE_SURFACE_H
#define FLEXIBLE_SURFACE_H

#include "base_definitions.h"

union vector3f;

/* Takes one step regardless of elapsed time. Deletes cloth on a dead biped after more than
   ten seconds without physics activity. */
void __stdcall cloths_update(real elapsed);

/* Returns the new cloth index, or NONE if either index is NONE, the pool is full or the object
   has no matching attachment marker. */
long __stdcall cloth_new(long tag_index, long object_index);

/* Keeps a unit vector at least angle radians from straight up or down. Uses positive X for the
   heading if both horizontal components have magnitude below 0.01. */
void __fastcall vector3f_limit_steepness(vector3f const *input, vector3f *output, real angle);

/* Draws both sides with opposite normals, unless hidden from the wearer in first person.
   The sort record supplies the material variant. */
void __stdcall cloth_draw_pass(
	long tag_index, long unused, long group, long stage, long pass, long cloth_index, void *sort_record);

/* Runs cloth_draw_pass for each transparent layer with a usable variant. */
void __stdcall cloth_draw_transparent_layers(void *submission);

#endif
