/* Water reflects a second view of the sky across a horizontal plane. */

#ifndef RENDER_SKY_REFLECTION_H
#define RENDER_SKY_REFLECTION_H

#include "base_definitions.h"

/* Clears the reflection texture to the packed color and draws the sky reflected across z = height in world units.
   Restores the main view, target and shader constants. Always returns true. */
bool __stdcall render_sky_reflection(real height, dword color);

#endif
