/* Water reflects a second view of the sky across a horizontal plane. */

#ifndef RENDER_SKY_REFLECTION_H
#define RENDER_SKY_REFLECTION_H

#include "base_definitions.h"

/* Draws the sky reflected across z = height in world units and always returns true.
   Clears the reflection texture to the packed color first. Restores the main view, target and shader constants. */
bool __stdcall render_sky_reflection(real height, dword color);

#endif
