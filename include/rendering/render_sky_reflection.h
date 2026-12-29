/* Draws the reflection of the sky for the water, into the texture _render_target_sky_reflection. */

#ifndef RENDER_SKY_REFLECTION_H
#define RENDER_SKY_REFLECTION_H

#include "base_definitions.h"

/* Draws the sky reflected across z = height in world units and always returns true.
   Clears the reflection texture to the packed color first. Restores the main view, target and shader constants. */
bool __stdcall render_sky_reflection(real height, dword color);

#endif
